#include "locks.h"
#include "vfs.h"
#include "detectfs.h"
#include "diag.h"
#include "string.h"

static struct file_system allfs[10]; 
static struct drive drives[10];       //make these linked lists

static u8 numfs;
static u8 numdrives;

void detect_fs(detectfs_request *request){
	u32 code;
	
	printf("detecting FS... ");
	
	for(int i = 0; i < numfs; i++){
		send_ipc(allfs[i].handler, 0xff, request, sizeof(detectfs_request), NULL, 0);
		receive_ipc_from(allfs[i].handler, &code, NULL, 0, NULL, 0);
		if(code == 1){
			drives[i].fs = allfs[i];
			printf("FS found: %s\n", allfs[i].name);
			return;
		}
	}
	
	printf("no suitable fs found!\n");
	
	return;
}

void add_new_fs(thread_num devprocess, const char *name){
	u32 code;
	
	if(numfs >= sizeof(allfs) / sizeof(allfs[0])){
		printf("no room for another file system\n");
		return;
	}

	strncpy(allfs[numfs].name, name, 16);
	allfs[numfs].name[15] = 0;
	printf("adding file system: %s\n", allfs[numfs].name);
	allfs[numfs].handler = devprocess;
	
	for(int i = 0; i < numdrives; i++){    //check for previously unusable disks
		if(drives[i].fs.handler.tid == INVALID_TID){
			send_ipc(allfs[numfs].handler, 0xff, NULL, 0, NULL, 0);
			receive_ipc_from(allfs[numfs].handler, &code, NULL, 0, NULL, 0);
			if(code == 1){
				drives[i].fs = allfs[numfs];
				printf("FS found\n");
				break;
			}
		}
	}
	
	numfs++;
	
	return;
}
