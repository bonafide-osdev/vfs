//              ---- main.c ----
// this source code (making up part of the VFS engine)
// is copyright 2006-2008 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// we have serveral jobs but mostly
// we know every disk in the system
// we know every fs driver in the system

// this means we can:
// supply files from disk to applications on request
// automatically mount disks as they are connected (or an FS driver becomes available)

#include "sys/os.h"
#include "extra/diag.h"
#include "auth/auth.h"
#include "devmgr/devmgr.h"

#include "vfs.h"

// Any of the packets that devmgr or the drivers send
union packet {
	vfs_packet header; // (devmgr's is the same)
	devmgr_find_class found;
	vfs_disk_register disk;
	char data[4096];
};

static void handle_message(cap_id from, const union packet *p, size_t size, cap_id cap){
	if(from.id == devmgr_get_cap().id){
		if(size == sizeof(p->found) && p->header.type == DEVMGR_ENGINE_FIND_CLASS && cap.id != 0){
			// The driver knows, and will say what it has. There could be more
			debug_print("found a STORAGE driver, cap = 0x%x\n", (unsigned)cap.id);
			if(!devmgr_want_class("STORAGE")){
				debug_print("couldn't talk to devmgr\n");
			}
			return;
		}
	}else if(size == sizeof(p->disk) && p->header.type == VFS_DISK_REGISTER){
		disk_register(from, &p->disk);
		return;
	}
	debug_print("unknown request 0x%x (%u bytes)\n", (unsigned)p->header.type, (unsigned)size);
}

int main(void){
	set_description("VFS");
	if(!auth_init_connect() || !devmgr_init(auth_get_service("devmgr"))){
		printf("VFS: could not start, there's no devmgr\n");
		return 1;
	}
	debug_init();
	if(!devmgr_want_class("STORAGE")){
		debug_print("couldn't ask for drivers\n");
	}
	printf("VFS: started\n");
	while(1){
		static union packet p;
		cap_id from = { CAP_ALL }, cap = { 0 };
		size_t size = ipc_recv(&from, &p, sizeof(p), &cap, 1, true);
		if(size >= sizeof(p.header)){
			handle_message(from, &p, size, cap);
		}else if(size == 0){
			if(from.id != CAP_ALL){
				disk_driver_gone(from);
			}
			yield(); // (NPM's doesn't wait)
		}
	}
}
