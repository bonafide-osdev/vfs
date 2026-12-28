//              ---- disk.c ----
// this source code (making up part of the VFS engine)
// is copyright 2008 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "stdlib.h"
#include "sys/os.h"
#include "devmgr/devmgr.h"

#include "vfs.h"

static storage_device *disks = NULL;

// What an FS driver is waiting for
struct request {
	struct request *next;
	u32 uid; // which one this is
	u32 disk; // (its id)
	file_system *fs; // (NULL: we are, for the partitions)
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
		if(sd->fs == NULL && sd->state == disk_ready && !sd->waiting){
			fs_try_disk(fs, sd);
		}
	}
}

// (it's copied, and gets an id)
static storage_device *add(const storage_device *from){
	static u32 last_id = 0;
	storage_device *sd = malloc(sizeof(storage_device));
	if(sd == NULL){
		debug_print("no memory for a disk\n");
		return NULL;
	}
	*sd = *from;
	sd->id = ++last_id;
	sd->next = disks;
	disks = sd;
	return sd;
}

static unsigned size_in_kib(const storage_device *sd){
	return sd->block_count * sd->block_size / 1024;
}

static void forget_disks(cap_id driver, u32 driver_id, const u32 *localid);

// A driver that has been started again has found a disk. Is it one that was waiting for that ? (Only a disk that's
// just the same is)
static bool disk_is_back(cap_id driver, u32 driver_id, const vfs_disk_register *vdr){
	bool same = false;
	for(const storage_device *sd = disks; sd != NULL && !same; sd = sd->next){
		same = sd->waiting && sd->driver_id == driver_id && sd->localid == vdr->localid && sd->whole == 0
			&& sd->block_count == vdr->blocks && sd->block_size == vdr->block_size && sd->writable == (vdr->writable != 0);
	}
	if(!same){
		forget_disks((cap_id){ CAP_ALL }, driver_id, &vdr->localid);
		return false;
	}
	for(storage_device *sd = disks; sd != NULL; sd = sd->next){ // (and its partitions)
		if(sd->waiting && sd->driver_id == driver_id && sd->localid == vdr->localid){
			debug_print("disk %u is back, on cap 0x%x\n", (unsigned)sd->id, (unsigned)driver.id);
			sd->driver = driver;
			sd->waiting = false;
			if(sd->fs != NULL){
				fs_disk_again(sd);
			}else if(sd->state == disk_ready){
				fs_all_try_disk(sd);
			}
		}
	}
	return true;
}

void disk_register(cap_id driver, const vfs_disk_register *vdr){
	const u32 driver_id = devmgr_driver_id(driver);
	if(driver_id != 0 && disk_is_back(driver, driver_id, vdr)){
		return;
	}
	if(vdr->block_size == 0 || vdr->block_size > VFS_DISK_READ_MAX){
		debug_print("can't use a disk with blocks of %u bytes\n", (unsigned)vdr->block_size);
		return;
	}
	storage_device *sd = add(&(storage_device){
		.driver = driver,
		.driver_id = driver_id,
		.localid = vdr->localid,
		.block_count = vdr->blocks,
		.block_size = vdr->block_size,
		.writable = vdr->writable,
		.readable = vdr->readable,
		.state = disk_checking,
	});
	if(sd != NULL){
		debug_print("new disk %u on cap 0x%x, size = %u KiB\n", (unsigned)sd->id, (unsigned)driver.id, size_in_kib(sd));
		partitions_find(sd);
	}
}

void disk_add_fs(file_system *fs){
	const storage_device *sd = add(&(storage_device){ .driver = fs->driver, .fs = fs, .writable = true, .state = disk_ready });
	if(sd != NULL){
		debug_print("disk %u is '%s', which isn't on a real one\n", (unsigned)sd->id, fs->name);
	}
}

void disk_add_partition(const storage_device *whole, u64 first, u64 count){
	storage_device *sd = add(&(storage_device){
		.driver = whole->driver,
		.driver_id = whole->driver_id,
		.localid = whole->localid,
		.whole = whole->id,
		.first = first,
		.block_count = count,
		.block_size = whole->block_size,
		.writable = whole->writable,
		.readable = whole->readable,
		.state = disk_ready,
	});
	if(sd != NULL){
		debug_print("disk %u is a partition of disk %u, size = %u KiB\n", (unsigned)sd->id, (unsigned)whole->id, size_in_kib(sd));
		fs_all_try_disk(sd);
	}
}

bool disk_read(storage_device *sd, file_system *fs, u64 start, u32 count){
	static u32 last_uid = 0;
	if(!sd->readable || sd->waiting || start >= sd->block_count || count > sd->block_count - start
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
		.block = sd->first + start,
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
	if(r.fs == NULL){
		partitions_read_reply(sd, ok ? vdrr->data : NULL);
	}else{
		fs_read_reply(r.fs, sd, r.start, ok ? r.count : 0, vdrr->data);
	}
}

bool disk_give(storage_device *sd, file_system *fs, cap_id *cap){
	cap_id caps[2]; // (the FS driver's, and the disk's driver's)
	if(sd->waiting || !create_cap(sd->driver, caps)){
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
			if(!sd->waiting){
				fs_all_try_disk(sd);
			}
		}
	}
}

// Forget a driver's disks: all of them, or only one (and its partitions). It's the driver with this cap, or (if
// that's CAP_ALL) with this id
static void forget_disks(cap_id driver, u32 driver_id, const u32 *localid){
	for(storage_device **p = &disks; *p != NULL; ){
		storage_device *sd = *p;
		if(((driver.id != CAP_ALL) ? sd->driver.id == driver.id : sd->driver_id == driver_id) && (localid == NULL || sd->localid == *localid)){
			debug_print("disk %u is gone\n", (unsigned)sd->id);
			drop_requests(sd, NULL);
			fs_disk_gone(sd);
			gpt_forget(sd);
			*p = sd->next;
			free(sd);
		}else{
			p = &sd->next;
		}
	}
}

void disk_driver_gone(cap_id driver){
	for(storage_device *sd = disks; sd != NULL; sd = sd->next){
		if(sd->driver.id == driver.id && sd->driver_id != 0 && sd->state != disk_checking){
			debug_print("disk %u is waiting for its driver\n", (unsigned)sd->id);
			drop_requests(sd, NULL);
			sd->waiting = true;
			sd->driver = (cap_id){ CAP_ALL };
		}
	}
	forget_disks(driver, 0, NULL); // (the others)
	devmgr_forget_driver(driver);
}

void disk_driver_lost(u32 driver_id){
	forget_disks((cap_id){ CAP_ALL }, driver_id, NULL);
}

void disk_gone(cap_id driver, u32 localid){
	forget_disks(driver, 0, &localid);
}
