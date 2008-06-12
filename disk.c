//              ---- disk.c ----
// this source code (making up part of the VFS engine)
// is copyright 2008 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "stdlib.h"

#include "vfs.h"

static storage_device *disks = NULL;

void disk_register(cap_id driver, const vfs_disk_register *vdr){
	static u32 last_id = 0;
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
}

void disk_driver_gone(cap_id driver){
	for(storage_device **p = &disks; *p != NULL; ){
		storage_device *sd = *p;
		if(sd->driver.id == driver.id){
			debug_print("disk %u is gone\n", (unsigned)sd->id);
			*p = sd->next;
			free(sd);
		}else{
			p = &sd->next;
		}
	}
}
