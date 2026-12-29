//              ---- fs.c ----
// this source code (making up part of the VFS engine)
// is copyright 2008 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "stdlib.h"
#include "string.h"
#include "sys/os.h"

#include "vfs.h"

// What an FS driver can read to find out if a disk is for it
#define IS_DISK_MAX 2

static file_system *file_systems = NULL;

static file_system *fs_find(cap_id driver){
	file_system *fs = file_systems;
	while(fs != NULL && fs->driver.id != driver.id){
		fs = fs->next;
	}
	return fs;
}

bool fs_is_driver(cap_id cap){
	return fs_find(cap) != NULL;
}

struct fs_message_s {
	struct fs_message_s *next;
	cap_id cap;
	size_t size;
	char data[];
};

static bool send_now(const file_system *fs, const void *message, size_t size, cap_id cap){
	return ipc_reply(fs->driver, (void *)message, size, &cap, (cap.id != 0) ? 1 : 0);
}

bool fs_send(file_system *fs, const void *message, size_t size, cap_id cap){
	if(fs->unsent == NULL && send_now(fs, message, size, cap)){
		return true;
	}
	struct fs_message_s *m = malloc(sizeof(*m) + size);
	if(m == NULL){
		return false;
	}
	*m = (struct fs_message_s){ .cap = cap, .size = size };
	memcpy(m->data, message, size);
	struct fs_message_s **last = &fs->unsent;
	while(*last != NULL){
		last = &(*last)->next;
	}
	*last = m;
	return true;
}

void fs_send_unsent(void){
	for(file_system *fs = file_systems; fs != NULL; fs = fs->next){
		struct fs_message_s *m;
		while((m = fs->unsent) != NULL && send_now(fs, m->data, m->size, m->cap)){
			fs->unsent = m->next;
			free(m);
		}
	}
}

// (The driver's gone)
static void forget_unsent(file_system *fs){
	struct fs_message_s *m;
	while((m = fs->unsent) != NULL){
		fs->unsent = m->next;
		if(m->cap.id != 0){
			cap_destroy(m->cap);
		}
		free(m);
	}
}

void fs_register(cap_id driver, const vfs_fs_register *vfr){
	if(fs_find(driver) != NULL){
		debug_print("an FS driver is here already\n");
		return;
	}
	file_system *fs = malloc(sizeof(file_system));
	if(fs == NULL){
		debug_print("no memory for an FS driver\n");
		return;
	}
	*fs = (file_system){
		.next = file_systems,
		.driver = driver,
		.write = vfr->write,
		.read = vfr->read,
		.disk = vfr->disk,
	};
	memcpy(fs->name, vfr->name, sizeof(fs->name) - 1); // (there's a 0 at the end)
	memcpy(fs->type, vfr->type, sizeof(fs->type) - 1);
	file_systems = fs;
	debug_print("new fs driver on cap 0x%x, %s read, %s write\n", (unsigned)driver.id,
		fs->read ? "supports" : "does not support", fs->write ? "supports" : "does not support");
	if(fs->disk){
		disk_try_fs(fs);
	}else{
		disk_add_fs(fs);
	}
}

void fs_driver_gone(cap_id driver){
	for(file_system **p = &file_systems; *p != NULL; p = &(*p)->next){
		file_system *fs = *p;
		if(fs->driver.id == driver.id){
			debug_print("an fs driver is gone\n");
			*p = fs->next; // (so its disks aren't offered to it)
			disk_fs_gone(fs);
			file_fs_gone(fs);
			forget_unsent(fs);
			free(fs);
			return;
		}
	}
}

static vfs_fs_is_disk about(const storage_device *sd, vfs_fs_is_disk_state state){
	return (vfs_fs_is_disk){
		.header = { VFS_FS_IS_DISK, sizeof(vfs_fs_is_disk) - sizeof(vfs_packet) },
		.state = state,
		.id = sd->id,
		.blocks = sd->block_count,
		.block_size = sd->block_size,
		.localid = sd->localid,
		.readable = sd->readable,
		.writable = sd->writable,
	};
}

void fs_try_disk(file_system *fs, storage_device *sd){
	vfs_fs_is_disk vfid = about(sd, vfs_fs_is_disk_inform);
	if(!fs_send(fs, &vfid, sizeof(vfid), (cap_id){ 0 })){
		debug_print("couldn't talk to an fs driver\n");
	}
}

void fs_disk_gone(const storage_device *sd){
	vfs_fs_is_disk vfid = about(sd, vfs_fs_is_disk_gone);
	if(sd->fs != NULL && sd->fs->disk && !fs_send(sd->fs, &vfid, sizeof(vfid), (cap_id){ 0 })){
		debug_print("couldn't talk to an fs driver\n");
	}
}

void fs_disk_again(storage_device *sd){
	cap_id cap;
	vfs_fs_is_disk vfid = about(sd, vfs_fs_is_disk_again);
	vfid.start = sd->first; // (as in accept)
	if(!sd->fs->disk || !disk_give(sd, sd->fs, &cap)){
		return;
	}
	if(!fs_send(sd->fs, &vfid, sizeof(vfid), cap)){
		cap_destroy(cap);
		debug_print("couldn't talk to an fs driver\n");
	}
}

void fs_all_try_disk(storage_device *sd){
	for(file_system *fs = file_systems; fs != NULL; fs = fs->next){
		if(fs->disk){
			fs_try_disk(fs, sd);
		}
	}
}

void fs_read_reply(file_system *fs, storage_device *sd, u64 start, u32 count, const void *data){
	static union {
		vfs_fs_is_disk vfid;
		char data[sizeof(vfs_fs_is_disk) + VFS_DISK_READ_MAX];
	} r;
	size_t length = (size_t)count * sd->block_size;
	r.vfid = about(sd, vfs_fs_is_disk_data);
	r.vfid.header.data_length += length;
	r.vfid.start = start;
	r.vfid.count = count;
	if(length > 0){
		memcpy(r.vfid.data, data, length);
	}
	if(!fs_send(fs, &r, sizeof(r.vfid) + length, (cap_id){ 0 })){
		debug_print("couldn't talk to an fs driver\n");
	}
}

// It wants the disk
static void accept(file_system *fs, storage_device *sd, const char *label){
	cap_id cap;
	if(!disk_give(sd, fs, &cap)){
		debug_print("couldn't talk to disk %u's driver\n", (unsigned)sd->id);
		return;
	}
	mount_label(sd, label);
	vfs_fs_is_disk vfid = about(sd, vfs_fs_is_disk_accept);
	vfid.start = sd->first; // (the FS driver talks to the disk's, which doesn't know about partitions)
	if(!fs_send(fs, &vfid, sizeof(vfid), cap)){
		cap_destroy(cap);
		debug_print("couldn't talk to an fs driver\n");
		return;
	}
	debug_print("disk %u is for the fs driver on cap 0x%x\n", (unsigned)sd->id, (unsigned)fs->driver.id);
}

void fs_is_disk(cap_id driver, const vfs_fs_is_disk *vfid){
	file_system *fs = fs_find(driver);
	storage_device *sd = disk_find(vfid->id);
	if(fs == NULL || sd == NULL || sd->fs != NULL || sd->state != disk_ready || sd->waiting){
		return; // (it's gone, or another driver has it)
	}
	switch(vfid->state){
		case vfs_fs_is_disk_req:
			if(vfid->count > IS_DISK_MAX || !disk_read(sd, fs, vfid->start, vfid->count)){
				fs_read_reply(fs, sd, vfid->start, 0, NULL);
			}
			break;
		case vfs_fs_is_disk_accept:
			accept(fs, sd, vfid->label);
			break;
		case vfs_fs_is_disk_reject:
			break;
		default:
			debug_print("fs_is_disk state (%u) not known\n", (unsigned)vfid->state);
			break;
	}
}
