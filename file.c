//              ---- file.c ----
// this source code (making up part of the VFS engine)
// is copyright 2008 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// Programs' files. Each request goes to the driver of the disk that it's on. If it doesn't
// say which that is, it goes to each of them until one has the file

#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "sys/os.h"

#include "vfs.h"

struct file_request {
	struct file_request *next;
	cap_id program; // who asked
	u32 uid; // and what they call it
	bool any; // is it for whichever disk has it ?
	bool create; // (then) if none of them do, make it
	bool making; // that's what we're doing now
	file_system *sent; // who's been asked (NULL: it's still waiting)
	size_t size; // how big ask is, with its data
	vfs_file_ask ask;
};

static struct file_request *files = NULL; // (the oldest is first)

static void answer(const struct file_request *f, u32 status){
	vfs_file_answer r = {
		.header = { f->ask.header.type, sizeof(r) - sizeof(vfs_packet) },
		.uid = f->uid,
		.status = status,
	};
	if(!ipc_reply(f->program, &r, sizeof(r), NULL, 0)){
		debug_print("couldn't answer a program\n");
	}
}

static void forget(struct file_request *f){
	struct file_request **p = &files;
	while(*p != f){
		p = &(*p)->next;
	}
	*p = f->next;
	free(f);
}

// Which order disks are asked in, for a file that could be on any: by their ids, but real ones
// are first
static u64 order(const storage_device *sd){
	return sd->id + (sd->fs->disk ? 0 : (u64)1 << 32);
}

// The first disk after this one (NULL: the first of them all) that has a file system, or NULL
static storage_device *next_disk(const storage_device *last){
	storage_device *next = NULL;
	for(storage_device *sd = disk_first(); sd != NULL; sd = sd->next){
		if(sd->fs != NULL && (last == NULL || order(sd) > order(last)) && (next == NULL || order(sd) < order(next))){
			next = sd;
		}
	}
	return next;
}

static bool is_writable(const storage_device *sd){
	return sd->writable && sd->fs->write;
}

// The same, for those that can be written to
static storage_device *next_writable(const storage_device *last){
	storage_device *sd = next_disk(last);
	while(sd != NULL && !is_writable(sd)){
		sd = next_disk(sd);
	}
	return sd;
}

static bool is_busy(const file_system *fs){
	for(const struct file_request *f = files; f != NULL; f = f->next){
		if(f->sent == fs){
			return true;
		}
	}
	return false;
}

// Ask the drivers that aren't doing anything. (They only have one each, as the answers to
// two might not fit in what can wait for us)
static void send_requests(void){
	for(struct file_request *f = files, *next; f != NULL; f = next){
		next = f->next;
		if(f->sent != NULL){
			continue;
		}
		const storage_device *sd = disk_find(f->ask.disk);
		if(sd == NULL || sd->fs == NULL){
			answer(f, vfs_file_not_found);
			forget(f);
		}else if(!is_busy(sd->fs)){
			if(ipc_reply(sd->fs->driver, &f->ask, f->size, NULL, 0)){
				f->sent = sd->fs;
			}else{
				answer(f, vfs_file_error);
				forget(f);
			}
		}
	}
}

// The file system that isn't on a disk, and has this name. (length: how long that is)
static const storage_device *find_named(const char *name, size_t length){
	for(const storage_device *sd = disk_first(); sd != NULL; sd = sd->next){
		if(sd->fs != NULL && !sd->fs->disk && length > 0 && strlen(sd->fs->name) == length && memcmp(sd->fs->name, name, length) == 0){
			return sd;
		}
	}
	return NULL;
}

// Which disk is it on, and what's it called there ? NULL: that isn't a path, or there isn't
// one. any: it's 0
static const char *split_path(const char *path, u32 *disk){
	*disk = 0;
	if(path[0] != ':'){
		return path;
	}
	const char *name = path + 1, *end = strchr(name, ':');
	if(end == NULL){
		return NULL;
	}
	char *number_end;
	*disk = strtoul(name, &number_end, 10);
	if(number_end != end || end == name){
		const storage_device *sd = find_named(name, end - name);
		*disk = (sd != NULL) ? sd->id : 0;
	}
	return (*disk != 0) ? end + 1 : NULL;
}

void file_ask(cap_id from, const vfs_file_ask *vfa, size_t size){
	static u32 last_uid = 0;
	struct file_request *f = malloc(sizeof(struct file_request) + size - sizeof(vfs_file_ask));
	if(f == NULL){
		debug_print("no memory for a file\n");
		return;
	}
	*f = (struct file_request){ .program = from, .uid = vfa->uid, .size = size };
	memcpy(&f->ask, vfa, size);
	f->ask.uid = ++last_uid;
	f->ask.path[VFS_PATH_MAX - 1] = '\0';
	const char *path = split_path(f->ask.path, &f->ask.disk);
	if(path == NULL || vfa->count > VFS_FILE_READ_MAX){
		answer(f, vfs_file_not_found);
		free(f);
		return;
	}
	memmove(f->ask.path, path, strlen(path) + 1);
	if(f->ask.disk == 0){
		const storage_device *sd = next_disk(NULL);
		f->any = true;
		f->ask.disk = (sd != NULL) ? sd->id : 0; // (there isn't a disk 0)
		// (it isn't made until they've all said that they don't have it)
		f->create = (vfa->header.type == VFS_FILE_WRITE && (vfa->flags & VFS_FILE_CREATE));
		f->ask.flags &= ~(u32)VFS_FILE_CREATE;
	}
	struct file_request **last = &files;
	while(*last != NULL){
		last = &(*last)->next;
	}
	*last = f;
	send_requests();
}

void mounts_ask(cap_id from, const vfs_file_ask *vfa){
	static union {
		vfs_file_answer answer;
		char data[sizeof(vfs_file_answer) + VFS_FILE_READ_MAX];
	} r;
	const u32 max = ((vfa->count < VFS_FILE_READ_MAX) ? vfa->count : VFS_FILE_READ_MAX) / sizeof(vfs_mount);
	u32 count = 0;
	u64 skip = vfa->offset;
	for(const storage_device *sd = next_disk(NULL); sd != NULL && count < max; sd = next_disk(sd)){
		if(skip > 0){
			skip--;
			continue;
		}
		vfs_mount m = {
			.size = sd->block_count * sd->block_size,
			.disk = sd->id,
			.whole = sd->whole,
			.writable = is_writable(sd),
		};
		if(sd->fs->disk){
			snprintf(m.name, sizeof(m.name), "%u", (unsigned)sd->id);
		}else{
			memcpy(m.name, sd->fs->name, sizeof(m.name));
		}
		memcpy(m.type, sd->fs->type, sizeof(m.type));
		memcpy(&r.answer.data[count++ * sizeof(m)], &m, sizeof(m));
	}
	const size_t length = count * sizeof(vfs_mount);
	r.answer = (vfs_file_answer){
		.header = { VFS_MOUNTS, sizeof(vfs_file_answer) - sizeof(vfs_packet) + length },
		.uid = vfa->uid,
		.status = vfs_file_ok,
		.count = length,
	};
	if(!ipc_reply(from, &r, sizeof(vfs_file_answer) + length, NULL, 0)){
		debug_print("couldn't answer a program\n");
	}
}

// That disk doesn't have it (or, to make a file, the directory that it's in). Is there another to ask ?
static bool ask_another(struct file_request *f){
	const storage_device *last = disk_find(f->ask.disk);
	const storage_device *sd = NULL;
	if(last != NULL && last->fs != NULL){
		sd = f->making ? next_writable(last) : next_disk(last);
	}
	if(sd == NULL && f->create && !f->making){
		sd = next_writable(NULL);
		f->making = true;
		f->ask.flags |= VFS_FILE_CREATE;
	}
	if(sd == NULL){
		return false;
	}
	f->ask.disk = sd->id;
	f->sent = NULL;
	return true;
}

void file_answered(cap_id driver, vfs_file_answer *a, size_t size){
	struct file_request *f = files;
	while(f != NULL && (f->sent == NULL || f->ask.uid != a->uid || f->sent->driver.id != driver.id)){
		f = f->next;
	}
	if(f == NULL){
		return; // (whoever asked has gone)
	}
	if(!f->any || a->status != vfs_file_not_found || !ask_another(f)){
		if(f->create && a->status == vfs_file_not_found && next_writable(NULL) == NULL){
			a->status = vfs_file_read_only;
		}
		a->uid = f->uid;
		if(!ipc_reply(f->program, a, size, NULL, 0)){
			debug_print("couldn't answer a program\n");
		}
		forget(f);
	}
	send_requests();
}

void file_program_gone(cap_id program){
	for(struct file_request *f = files, *next; f != NULL; f = next){
		next = f->next;
		if(f->program.id == program.id){
			forget(f); // (the driver could still answer: that's ignored)
		}
	}
	send_requests();
}

void file_fs_gone(const file_system *fs){
	for(struct file_request *f = files, *next; f != NULL; f = next){
		next = f->next;
		if(f->sent == fs){
			answer(f, vfs_file_error);
			forget(f);
		}
	}
}
