//              ---- disk.c ----
// this source code (making up part of the VFS engine)
// is copyright 2008 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "stdlib.h"
#include "sys/os.h"

#include "vfs.h"

static storage_device *disks = NULL;

// What an FS driver is waiting for
struct request {
	struct request *next;
	u32 uid; // which one this is
	u32 disk; // (its id)
	file_system *fs;
	u64 start;
	u32 count;
};

static struct request *requests = NULL;

storage_device *disk_first(void){
	return disks;
}

storage_device *disk_find(u32 id){
	storage_device *sd = disks;
	while(sd != NULL && sd->id != id){
		sd = sd->next;
	}
	return sd;
}

void disk_try_fs(file_system *fs){
	for(storage_device *sd = disks; sd != NULL; sd = sd->next){
		if(sd->fs == NULL){
			fs_try_disk(fs, sd);
		}
	}
}

void disk_register(cap_id driver, const vfs_disk_register *vdr){
	static u32 last_id = 0;
	if(vdr->block_size == 0 || vdr->block_size > VFS_DISK_READ_MAX){
		debug_print("can't use a disk with blocks of %u bytes\n", (unsigned)vdr->block_size);
		return;
	}
	storage_device *sd = malloc(sizeof(storage_device));
	if(sd == NULL){
		debug_print("no memory for a disk\n");
		return;
	}
	*sd = (storage_device){
		.next = disks,
		.driver = driver,
		.localid = vdr->localid,
		.id = ++last_id,
		.block_count = vdr->blocks,
		.block_size = vdr->block_size,
		.writable = vdr->writable,
		.readable = vdr->readable,
	};
	disks = sd;
	debug_print("new disk %u on cap 0x%x, size = %u KiB\n", (unsigned)sd->id, (unsigned)driver.id,
		(unsigned)(sd->block_count * sd->block_size / 1024));
	fs_all_try_disk(sd);
}

bool disk_read(storage_device *sd, file_system *fs, u64 start, u32 count){
	static u32 last_uid = 0;
	if(!sd->readable || start >= sd->block_count || count > sd->block_count - start
	   || count > VFS_DISK_READ_MAX / sd->block_size){
		return false;
	}
	struct request *r = malloc(sizeof(struct request));
	if(r == NULL){
		return false;
	}
	*r = (struct request){ requests, ++last_uid, sd->id, fs, start, count };
	const vfs_disk_read vdr = {
		.header = { VFS_DISK_READ, sizeof(vdr) - sizeof(vfs_packet) },
		.localid = sd->localid,
		.uid = r->uid,
		.block = start,
		.count = count,
	};
	if(!ipc_reply(sd->driver, (void *)&vdr, sizeof(vdr), NULL, 0)){
		free(r);
		return false;
	}
	requests = r;
	return true;
}

void disk_read_reply(cap_id driver, const vfs_disk_read_reply *vdrr, size_t size){
	struct request **p = &requests;
	while(*p != NULL && (*p)->uid != vdrr->uid){
		p = &(*p)->next;
	}
	storage_device *sd = (*p != NULL) ? disk_find((*p)->disk) : NULL;
	if(sd == NULL || sd->driver.id != driver.id){
		debug_print("a disk's driver sent something that nobody asked for\n");
		return;
	}
	struct request r = **p;
	free(*p);
	*p = r.next;
	// (Only if it's all there)
	bool ok = (vdrr->count == r.count && size - sizeof(*vdrr) == (size_t)r.count * sd->block_size);
	fs_read_reply(r.fs, sd, r.start, ok ? r.count : 0, vdrr->data);
}

bool disk_give(storage_device *sd, file_system *fs, cap_id *cap){
	cap_id caps[2]; // (the FS driver's, and the disk's driver's)
	if(!create_cap(sd->driver, caps)){
		return false;
	}
	const vfs_disk_fs_driver vdfd = {
		.header = { VFS_DISK_FS_DRIVER, sizeof(vdfd) - sizeof(vfs_packet) },
		.localid = sd->localid,
		.cap = caps[1],
	};
	if(!ipc_reply(sd->driver, (void *)&vdfd, sizeof(vdfd), NULL, 0)){
		cap_destroy(caps[0]);
		return false;
	}
	sd->fs = fs;
	*cap = caps[0];
	return true;
}

// Forget what's being waited for from a disk, or by an FS driver
static void drop_requests(const storage_device *sd, const file_system *fs){
	for(struct request **p = &requests; *p != NULL; ){
		struct request *r = *p;
		if((sd != NULL && r->disk == sd->id) || (fs != NULL && r->fs == fs)){
			*p = r->next;
			free(r);
		}else{
			p = &r->next;
		}
	}
}

void disk_fs_gone(file_system *fs){
	drop_requests(NULL, fs);
	for(storage_device *sd = disks; sd != NULL; sd = sd->next){
		if(sd->fs == fs){
			sd->fs = NULL;
			fs_all_try_disk(sd);
		}
	}
}

void disk_driver_gone(cap_id driver){
	for(storage_device **p = &disks; *p != NULL; ){
		storage_device *sd = *p;
		if(sd->driver.id == driver.id){
			debug_print("disk %u is gone\n", (unsigned)sd->id);
			drop_requests(sd, NULL);
			*p = sd->next;
			free(sd);
		}else{
			p = &sd->next;
		}
	}
}
