#include "locks.h"
#include "vfs.h"
#include "uvfs.h"
#include "detectfs.h"
#include "diag.h"
#include "string.h"

static struct file_system allfs[10]; 
static struct drive drives[10];       //make these linked lists

static u8 numfs;
static u8 numdrives;

void add_new_drive(thread_num devprocess, drivereg_request *request)
{
	if(numdrives >= sizeof(drives) / sizeof(drives[0])){
		dprintf("no room for another drive\n");
		return;
	}

	dprintf("adding drive...\n");

	drives[numdrives].handler = devprocess;
	drives[numdrives].fs = NULL;	// none found on it yet
	drives[numdrives].readcode = request->readcode;
	drives[numdrives].writecode = request->writecode;
	drives[numdrives].did = (numfs + 10) * numdrives + 5;	// I dunno why... just to give it some uniqueness
	numdrives++;

	send_ipc(devprocess, CODE_vfs_reg_reply, &drives[numdrives - 1].did, sizeof(u32), NULL, 0);

	return;
}

void detect_fs(detectfs_request *request){
	u32 code;
	
	dprintf("detecting FS...\n");
	
	for(int i = 0; i < numfs; i++){
		send_ipc(allfs[i].handler, CODE_vfs_detect_fs, request, sizeof(detectfs_request), NULL, 0);
		receive_ipc_from(allfs[i].handler, &code, NULL, 0, NULL, 0);
		if(code == 1){
			// (the drive with that id, if it registered)
			for(u32 d = 0; d < numdrives; d++){
				if(drives[d].did == request->did){
					drives[d].fs = &allfs[i];
				}
			}
			dprintf("FS found: %s\n", allfs[i].name);
			return;
		}
	}
	
	dprintf("no suitable fs found!\n");
	
	return;
}

void add_new_fs(thread_num devprocess, const char *name){
	u32 code;
	
	if(numfs >= sizeof(allfs) / sizeof(allfs[0])){
		dprintf("no room for another file system\n");
		return;
	}

	strncpy(allfs[numfs].name, name, 16);
	allfs[numfs].name[15] = 0;
	dprintf("adding file system: %s\n", allfs[numfs].name);
	allfs[numfs].handler = devprocess;
	
	for(int i = 0; i < numdrives; i++){    //check for previously unusable disks
		if(drives[i].fs == NULL){	// no file system found on it yet
			send_ipc(allfs[numfs].handler, CODE_vfs_detect_fs, NULL, 0, NULL, 0);
			receive_ipc_from(allfs[numfs].handler, &code, NULL, 0, NULL, 0);
			if(code == 1){
				drives[i].fs = &allfs[numfs];
				dprintf("FS found\n");
				break;
			}
		}
	}
	numfs++;
	
	return;
}
