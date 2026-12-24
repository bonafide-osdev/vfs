//              ---- file.c ----
// this source code (making up part of the VFS engine)
// is copyright 2008 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// Programs' files. Each request goes to the driver of the disk that it's on. If it doesn't
// say which that is, it goes to each of them until one has the file

#include "stdlib.h"
#include "string.h"
#include "sys/os.h"

#include "vfs.h"

struct file_request {
	struct file_request *next;
	cap_id program; // who asked
	u32 uid; // and what they call it
	bool any; // is it for whichever disk has it ?
	file_system *sent; // who's been asked (NULL: it's still waiting)
	vfs_file_read ask;
};

static struct file_request *files = NULL; // (the oldest is first)

static void answer(const struct file_request *f, u32 status){
	vfs_file_read_reply r = {
		.header = { VFS_FILE_READ, sizeof(r) - sizeof(vfs_packet) },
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

// The first disk after this one that has a file system, or NULL
static storage_device *next_disk(u32 id){
	storage_device *next = NULL;
	for(storage_device *sd = disk_first(); sd != NULL; sd = sd->next){
		if(sd->fs != NULL && sd->id > id && (next == NULL || sd->id < next->id)){
			next = sd;
		}
	}
	return next;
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
			if(ipc_reply(sd->fs->driver, &f->ask, sizeof(f->ask), NULL, 0)){
				f->sent = sd->fs;
			}else{
				answer(f, vfs_file_error);
				forget(f);
			}
		}
	}
}

// Which disk is it on, and what's it called there ? NULL: that isn't a path. any: it's 0
static const char *split_path(const char *path, u32 *disk){
	*disk = 0;
	if(path[0] != ':'){
		return path;
	}
	char *end;
	unsigned long id = strtoul(path + 1, &end, 10);
	if(end == path + 1 || *end != ':' || id == 0){
		return NULL;
	}
	*disk = id;
	return end + 1;
}

void file_read(cap_id from, const vfs_file_read *vfr){
	static u32 last_uid = 0;
	struct file_request *f = malloc(sizeof(struct file_request));
	if(f == NULL){
		debug_print("no memory for a file\n");
		return;
	}
	*f = (struct file_request){ .program = from, .uid = vfr->uid, .ask = *vfr };
	f->ask.uid = ++last_uid;
	f->ask.path[VFS_PATH_MAX - 1] = '\0';
	const char *path = split_path(f->ask.path, &f->ask.disk);
	if(path == NULL || vfr->count > VFS_FILE_READ_MAX){
		answer(f, vfs_file_not_found);
		free(f);
		return;
	}
	memmove(f->ask.path, path, strlen(path) + 1);
	if(f->ask.disk == 0){
		const storage_device *sd = next_disk(0);
		f->any = true;
		f->ask.disk = (sd != NULL) ? sd->id : 0; // (there isn't a disk 0)
	}
	struct file_request **last = &files;
	while(*last != NULL){
		last = &(*last)->next;
	}
	*last = f;
	send_requests();
}

void file_read_reply(cap_id driver, vfs_file_read_reply *vfrr, size_t size){
	struct file_request *f = files;
	while(f != NULL && (f->sent == NULL || f->ask.uid != vfrr->uid || f->sent->driver.id != driver.id)){
		f = f->next;
	}
	if(f == NULL){
		return; // (whoever asked has gone)
	}
	const storage_device *sd = (f->any && vfrr->status == vfs_file_not_found) ? next_disk(f->ask.disk) : NULL;
	if(sd != NULL){
		f->ask.disk = sd->id;
		f->sent = NULL;
	}else{
		vfrr->uid = f->uid;
		if(!ipc_reply(f->program, vfrr, size, NULL, 0)){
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
