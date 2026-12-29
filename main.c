//              ---- main.c ----
// this source code (making up part of the VFS engine)
// is copyright 2006-2008 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// we have serveral jobs but mostly
// we know every disk in the system
// we know every fs driver in the system

// this means we can:
// supply files from disk to applications on request
// automatically mount disks as they are connected (or an FS driver becomes available)

#include "string.h"
#include "sys/os.h"
#include "extra/diag.h"
#include "auth/auth.h"
#include "devmgr/devmgr.h"

#include "vfs.h"

// Any of the packets that devmgr or the drivers send
union packet {
	vfs_packet header; // (devmgr's is the same)
	devmgr_find_class found;
	devmgr_driver_lost lost;
	vfs_disk_register disk;
	vfs_disk_gone gone;
	vfs_disk_read_reply read;
	vfs_fs_register fs;
	vfs_fs_is_disk is_disk;
	vfs_file_ask file;
	vfs_file_answer file_answer;
	char client[sizeof(auth_packet) + sizeof(auth_service_cap)]; // (from auth)
	char data[sizeof(vfs_file_ask) + VFS_FILE_READ_MAX]; // (the biggest)
};

// Something about a file, for the FS driver that has it
static bool is_file_type(u32 type){
	return type == VFS_FILE_READ || type == VFS_FILE_WRITE || type == VFS_FILE_LIST || type == VFS_FILE_SYNC || type == VFS_FILE_PATH;
}

// Something from a program. (They can't say that they're drivers)
static void handle_client(cap_id from, const union packet *p, size_t size){
	const vfs_user *user;
	if(size >= sizeof(p->file) && is_file_type(p->header.type)
			&& size - sizeof(p->file) == ((p->header.type == VFS_FILE_WRITE) ? p->file.count : 0)){
		file_ask(from, &p->file, size);
	}else if(size == sizeof(p->file) && p->header.type == VFS_MOUNTS && (user = client_user(from, p->file.user)) != NULL){
		mounts_ask(from, user, &p->file);
	}else{
		debug_print("unknown request 0x%x (%u bytes) from a program\n", (unsigned)p->header.type, (unsigned)size);
	}
}

static void handle_message(cap_id from, union packet *p, size_t size, cap_id cap){
	if(client_is(from)){
		handle_client(from, p, size);
		return;
	}
	if(from.id == devmgr_get_cap().id){
		if(size == sizeof(p->found) && p->header.type == DEVMGR_ENGINE_FIND_CLASS && cap.id != 0){
			bool fs = (strncmp(p->found.classname, "FS", sizeof(p->found.classname)) == 0);
			// The driver knows, and will say what it has. There could be more
			debug_print("found a%s driver, cap = 0x%x\n", fs ? "n FS" : " STORAGE", (unsigned)cap.id);
			if(!fs && !devmgr_remember_driver(cap, p->found.driver)){
				debug_print("no memory, so its disks can't wait for it if it crashes\n");
			}
			if(!devmgr_want_class(fs ? "FS" : "STORAGE")){
				debug_print("couldn't talk to devmgr\n");
			}
			return;
		}
		if(size == sizeof(p->lost) && p->header.type == DEVMGR_DRIVER_LOST){
			disk_driver_lost(p->lost.driver);
			return;
		}
	}else if(size == sizeof(p->disk) && p->header.type == VFS_DISK_REGISTER){
		disk_register(from, &p->disk);
		return;
	}else if(size == sizeof(p->gone) && p->header.type == VFS_DISK_GONE){
		disk_gone(from, p->gone.localid);
		return;
	}else if(size >= sizeof(p->read) && p->header.type == VFS_DISK_READ){
		disk_read_reply(from, &p->read, size);
		return;
	}else if(size == sizeof(p->fs) && p->header.type == VFS_FS_REGISTER){
		fs_register(from, &p->fs);
		return;
	}else if(size == sizeof(p->is_disk) && p->header.type == VFS_FS_IS_DISK){
		fs_is_disk(from, &p->is_disk);
		return;
	}else if(is_file_type(p->header.type) && fs_is_driver(from)){
		const bool data = (p->header.type != VFS_FILE_WRITE || (size >= sizeof(p->file_answer) && p->file_answer.status == vfs_file_link));
		if(size >= sizeof(p->file_answer) && size - sizeof(p->file_answer) == (data ? p->file_answer.count : 0)){
			file_answered(from, &p->file_answer, size);
			return;
		}
	}else if(from.id == auth_get_cap().id && p->header.type == AUTH_SERVICE_CAP){
		if(size == sizeof(p->client)){
			auth_service_cap asc;
			memcpy(&asc, &p->client[sizeof(auth_packet)], sizeof(asc));
			client_add(&asc);
			return;
		}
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
	if(!devmgr_want_class("STORAGE") || !devmgr_want_class("FS")){
		debug_print("couldn't ask for drivers\n");
	}
	printf("VFS: started\n");
	while(1){
		static union packet p;
		// (some can come while we wait for something else from auth)
		for(auth_service_cap kept; auth_kept_client(&kept); ){
			client_add(&kept);
		}
		cap_id from = { CAP_ALL }, cap = { 0 };
		size_t size = ipc_recv(&from, &p, sizeof(p), &cap, 1, true);
		if(size >= sizeof(p.header)){
			handle_message(from, &p, size, cap);
		}else if(size == 0){
			if(from.id != CAP_ALL){
				disk_driver_gone(from);
				fs_driver_gone(from);
				file_program_gone(from);
				client_gone(from);
				cap_destroy(from); // (its cap is ours to free)
			}
			yield(); // (NPM's doesn't wait)
		}
		fs_send_unsent(); // (a driver always answers some of what fills its room, so this is soon enough)
	}
}
