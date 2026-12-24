//              ---- file.c ----
// this source code (making up part of the VFS engine)
// is copyright 2008 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// Programs' files. Each request goes to the driver of the file system that it's on

#include "stdlib.h"
#include "string.h"
#include "sys/os.h"

#include "vfs.h"

struct file_request {
	struct file_request *next;
	cap_id program; // who asked
	u32 uid; // and what they call it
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

// What's wrong with doing this to "/", or to a mount point itself (which always stays)
static u32 top_status(const vfs_file_ask *vfa){
	const bool new = (vfa->header.type == VFS_FILE_WRITE && (vfa->flags & VFS_FILE_NEW));
	return new ? vfs_file_exists : vfs_file_is_directory;
}

// (VFS_FILE_RENAME) Change the new path to what the driver calls it, as with the old one. *f can move
static u32 find_new_path(const vfs_user *user, struct file_request **f, const storage_device *sd){
	mount_place place;
	const size_t count = (*f)->ask.count;
	if(count == 0 || count > VFS_PATH_MAX || (*f)->ask.data[count - 1] != '\0' || mount_is_root((*f)->ask.data)){
		return vfs_file_bad_name;
	}
	if(!mount_find(user, (*f)->ask.data, &place)){
		return vfs_file_not_found;
	}
	if(place.sd != sd){
		return vfs_file_other_disk;
	}
	if(place.top){
		return vfs_file_exists;
	}
	if(!place.writable){
		return vfs_file_read_only;
	}
	const size_t length = strlen(place.path) + 1; // (it can be longer, as a mount point can be a directory)
	struct file_request *bigger = realloc(*f, sizeof(struct file_request) + length);
	if(bigger == NULL){
		return vfs_file_error;
	}
	*f = bigger;
	strcpy(bigger->ask.data, place.path);
	bigger->ask.count = length;
	bigger->size = sizeof(vfs_file_ask) + length;
	bigger->ask.header.data_length = bigger->size - sizeof(vfs_packet);
	return vfs_file_ok;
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
	const vfs_user *user = client_user(from, vfa->user);
	const bool root = mount_is_root(f->ask.path), writing = (vfa->header.type == VFS_FILE_WRITE);
	mount_place place;
	u32 status = vfs_file_ok;
	if(user == NULL || vfa->count > VFS_FILE_READ_MAX){
		status = vfs_file_error;
	}else if(root && vfa->header.type == VFS_FILE_LIST){
		mounts_list(from, user, vfa);
		free(f);
		return;
	}else if(root){
		status = top_status(vfa);
	}else if(!mount_find(user, f->ask.path, &place)){
		status = vfs_file_not_found;
	}else if(writing && place.top){
		status = top_status(vfa);
	}else if(writing && !place.writable){
		status = vfs_file_read_only;
	}
	if(status != vfs_file_ok){
		answer(f, status);
		free(f);
		return;
	}
	f->ask.disk = place.sd->id;
	strcpy(f->ask.path, place.path);
	if(writing && (vfa->flags & VFS_FILE_RENAME)){
		status = find_new_path(user, &f, place.sd);
		if(status != vfs_file_ok){
			answer(f, status);
			free(f);
			return;
		}
	}
	struct file_request **last = &files;
	while(*last != NULL){
		last = &(*last)->next;
	}
	*last = f;
	send_requests();
}

void file_answered(cap_id driver, vfs_file_answer *a, size_t size){
	struct file_request *f = files;
	while(f != NULL && (f->sent == NULL || f->ask.uid != a->uid || f->sent->driver.id != driver.id)){
		f = f->next;
	}
	if(f == NULL){
		return; // (whoever asked has gone)
	}
	a->uid = f->uid;
	if(!ipc_reply(f->program, a, size, NULL, 0)){
		debug_print("couldn't answer a program\n");
	}
	forget(f);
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
