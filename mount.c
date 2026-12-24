//              ---- mount.c ----
// this source code (making up part of the VFS engine)
// is copyright 2008 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// Mount points, which every path has. Each user has their own, and each file system gets a name by
// itself, as soon as there is one: see vfs/file.h

#include "ctype.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "sys/os.h"

#include "vfs.h"

// Is this name (which is this long) the same as what's in there ?
static bool is_same(const char *ours, const char *name, size_t length){
	return length > 0 && strlen(ours) == length && memcmp(ours, name, length) == 0;
}

static const storage_device *find_name(const char *name, size_t length){
	const storage_device *found = NULL;
	for(const storage_device *sd = disk_first(); sd != NULL; sd = sd->next){
		if(sd->fs == NULL){
			continue;
		}
		if(!sd->fs->disk && is_same(sd->fs->name, name, length)){
			return sd; // (a disk can't have this name)
		}
		if(is_same(sd->label, name, length) && (found == NULL || sd->id < found->id)){
			found = sd;
		}
	}
	if(found != NULL){
		return found;
	}
	char *end;
	const u32 id = strtoul(name, &end, 10);
	const storage_device *sd = (isdigit((unsigned char)name[0]) && end == name + length) ? disk_find(id) : NULL;
	return (sd != NULL && sd->fs != NULL && sd->fs->disk) ? sd : NULL;
}

static void get_name(const storage_device *sd, char name[16]){
	if(!sd->fs->disk){
		memcpy(name, sd->fs->name, 16);
	}else if(find_name(sd->label, strlen(sd->label)) == sd){
		memcpy(name, sd->label, 16);
	}else{
		snprintf(name, 16, "%u", (unsigned)sd->id);
	}
}

bool mount_is_root(const char *path){
	return path[0] == '/' && path[strspn(path, "/")] == '\0';
}

// The one of a user's own mount points that's called this
static const auth_get_mount_t *find_users(const vfs_user *user, const char *name, size_t length){
	for(size_t i = 0; i < user->mount_count; i++){
		if(is_same(user->mounts[i].name, name, length)){
			return &user->mounts[i];
		}
	}
	return NULL;
}

// Put a path after the directory that it's in, without any "." or "..". false: it's too long,
// or it would get out of there
static bool join(char to[VFS_PATH_MAX], const char *directory, const char *path, bool *top){
	size_t base = strlen(directory);
	while(base > 0 && directory[base - 1] == '/'){
		base--;
	}
	memcpy(to, directory, base); // (auth's are smaller than ours)
	size_t length = base;
	bool slash = false; // (a file's path can't end with one)
	while(*path != '\0'){
		const size_t part = strcspn(path, "/");
		slash = (part == 0);
		if(part == 2 && memcmp(path, "..", 2) == 0){
			if(length == base){
				return false;
			}
			while(to[--length] != '/'){}
			slash = true;
		}else if(part == 1 && path[0] == '.'){
			slash = true;
		}else if(part > 0){
			if(length + part + 3 > VFS_PATH_MAX){
				return false;
			}
			to[length++] = '/';
			memcpy(&to[length], path, part);
			length += part;
		}
		path += part;
		if(*path == '/'){
			slash = true;
			path++;
		}
	}
	*top = (length == base);
	if(length == 0 || (slash && !*top)){
		to[length++] = '/';
	}
	to[length] = '\0';
	return true;
}

bool mount_find(const vfs_user *user, const char *path, mount_place *place){
	const char *name, *end;
	if(path[0] == ':'){
		name = path + 1;
		end = strchr(name, ':');
		if(end == NULL || (end[1] != '/' && end[1] != '\0')){
			return false;
		}
		path = end + 1;
	}else if(path[0] == '/'){
		name = path + strspn(path, "/");
		end = name + strcspn(name, "/");
		path = end;
	}else{
		return false;
	}
	const auth_get_mount_t *mount = find_users(user, name, end - name);
	if(mount != NULL){
		place->sd = find_name(mount->disk, strlen(mount->disk));
		place->writable = (mount->permissions & AUTH_MOUNT_WRITE) != 0;
	}else{
		place->sd = user->everything ? find_name(name, end - name) : NULL;
		place->writable = true;
	}
	return place->sd != NULL && join(place->path, (mount != NULL) ? mount->path : "/", path, &place->top);
}

// (Only letters, numbers, "-" and "_", so that it's easy to type. It can't look like a disk's id)
void mount_label(storage_device *sd, const char *label){
	size_t length = strnlen(label, sizeof(sd->label) - 1);
	while(length > 0 && label[length - 1] == ' '){
		length--;
	}
	bool number = true;
	for(size_t i = 0; i < length; i++){
		const unsigned char c = label[i];
		number = number && isdigit(c);
		sd->label[i] = (c < 128 && (isalnum(c) || c == '-')) ? tolower(c) : '_';
	}
	sd->label[number ? 0 : length] = '\0';
}

// The first after this one (NULL: the first of them all), or NULL. They're in the order of their
// ids, with those that aren't on a disk last
static u64 order(const storage_device *sd){
	return sd->id + (sd->fs->disk ? 0 : (u64)1 << 32);
}

static const storage_device *next_mount(const storage_device *last){
	const storage_device *next = NULL;
	for(const storage_device *sd = disk_first(); sd != NULL; sd = sd->next){
		if(sd->fs != NULL && (last == NULL || order(sd) > order(last)) && (next == NULL || order(sd) < order(next))){
			next = sd;
		}
	}
	return next;
}

// One of a user's mount points
struct found {
	const storage_device *sd;
	bool writable;
	char name[16];
};

// Get one of them, counting from 0. (Those that are on a disk that isn't here aren't there either)
static bool get_mount(const vfs_user *user, u64 index, struct found *f){
	for(size_t i = 0; i < user->mount_count; i++){
		const auth_get_mount_t *m = &user->mounts[i];
		f->sd = find_name(m->disk, strlen(m->disk));
		if(f->sd != NULL && index-- == 0){
			f->writable = (m->permissions & AUTH_MOUNT_WRITE) != 0;
			memcpy(f->name, m->name, sizeof(f->name));
			return true;
		}
	}
	if(!user->everything){
		return false;
	}
	for(f->sd = next_mount(NULL); f->sd != NULL; f->sd = next_mount(f->sd)){
		get_name(f->sd, f->name);
		if(find_users(user, f->name, strlen(f->name)) == NULL && index-- == 0){
			f->writable = true;
			return true;
		}
	}
	return false;
}

static void fill_mount(const struct found *f, void *to){
	const storage_device *sd = f->sd;
	vfs_mount m = {
		.size = sd->block_count * sd->block_size,
		.disk = sd->id,
		.whole = sd->whole,
		.writable = f->writable && sd->writable && sd->fs->write,
	};
	memcpy(m.name, f->name, sizeof(m.name));
	memcpy(m.type, sd->fs->type, sizeof(m.type));
	memcpy(to, &m, sizeof(m));
}

static void fill_entry(const struct found *f, void *to){
	vfs_file_entry e = { .directory = true };
	memcpy(e.name, f->name, sizeof(f->name));
	memcpy(to, &e, sizeof(e));
}

// Answer with an array of something about each of them
static void answer(cap_id from, const vfs_user *user, const vfs_file_ask *vfa, size_t each, void (*fill)(const struct found *f, void *to)){
	static union {
		vfs_file_answer answer;
		char data[sizeof(vfs_file_answer) + VFS_FILE_READ_MAX];
	} r;
	const u32 max = ((vfa->count < VFS_FILE_READ_MAX) ? vfa->count : VFS_FILE_READ_MAX) / each;
	u32 count = 0;
	struct found f;
	while(count < max && get_mount(user, vfa->offset + count, &f)){
		fill(&f, &r.answer.data[count++ * each]);
	}
	const size_t length = count * each;
	r.answer = (vfs_file_answer){
		.header = { vfa->header.type, sizeof(vfs_file_answer) - sizeof(vfs_packet) + length },
		.uid = vfa->uid,
		.status = vfs_file_ok,
		.count = length,
	};
	if(!ipc_reply(from, &r, sizeof(vfs_file_answer) + length, NULL, 0)){
		debug_print("couldn't answer a program\n");
	}
}

void mounts_ask(cap_id from, const vfs_user *user, const vfs_file_ask *vfa){
	answer(from, user, vfa, sizeof(vfs_mount), fill_mount);
}

void mounts_list(cap_id from, const vfs_user *user, const vfs_file_ask *vfa){
	answer(from, user, vfa, sizeof(vfs_file_entry), fill_entry);
}
