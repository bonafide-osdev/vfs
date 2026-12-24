//              ---- mount.c ----
// this source code (making up part of the VFS engine)
// is copyright 2008 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// Mount points, which every path has. Each file system gets one by itself, as soon as there is one:
// see vfs/file.h for what they're called
// TODO: each user should have their own, from auth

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

const storage_device *mount_find(const char *path, const char **file){
	const char *name, *end;
	if(path[0] == ':'){
		name = path + 1;
		end = strchr(name, ':');
		if(end == NULL || (end[1] != '/' && end[1] != '\0')){
			return NULL;
		}
		*file = end + 1;
	}else if(path[0] == '/'){
		name = path + strspn(path, "/");
		end = name + strcspn(name, "/");
		*file = end;
	}else{
		return NULL;
	}
	return find_name(name, end - name);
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

static void fill_mount(const storage_device *sd, void *to){
	vfs_mount m = {
		.size = sd->block_count * sd->block_size,
		.disk = sd->id,
		.whole = sd->whole,
		.writable = sd->writable && sd->fs->write,
	};
	get_name(sd, m.name);
	memcpy(m.type, sd->fs->type, sizeof(m.type));
	memcpy(to, &m, sizeof(m));
}

static void fill_entry(const storage_device *sd, void *to){
	vfs_file_entry e = { .directory = true };
	get_name(sd, e.name);
	memcpy(to, &e, sizeof(e));
}

// Answer with an array of something about each of them
static void answer(cap_id from, const vfs_file_ask *vfa, size_t each, void (*fill)(const storage_device *sd, void *to)){
	static union {
		vfs_file_answer answer;
		char data[sizeof(vfs_file_answer) + VFS_FILE_READ_MAX];
	} r;
	const u32 max = ((vfa->count < VFS_FILE_READ_MAX) ? vfa->count : VFS_FILE_READ_MAX) / each;
	u64 skip = vfa->offset;
	size_t length = 0;
	for(const storage_device *sd = next_mount(NULL); sd != NULL && length < max * each; sd = next_mount(sd)){
		if(skip > 0){
			skip--;
			continue;
		}
		fill(sd, &r.answer.data[length]);
		length += each;
	}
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

void mounts_ask(cap_id from, const vfs_file_ask *vfa){
	answer(from, vfa, sizeof(vfs_mount), fill_mount);
}

void mounts_list(cap_id from, const vfs_file_ask *vfa){
	answer(from, vfa, sizeof(vfs_file_entry), fill_entry);
}
