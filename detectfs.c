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

	if (devprocess.pid != request->device_handler.pid)
	{
		return;
	}
	drives[numdrives].handler = request->device_handler;
	drives[numdrives].fs = NULL;	// none found on it yet
	drives[numdrives].readcode = request->readcode;
	drives[numdrives].writecode = request->writecode;
	drives[numdrives].did = (numfs + 10) * numdrives + 5;	// I dunno why... just to give it some uniqueness
	numdrives++;

	send_ipc(devprocess, CODE_vfs_reg_reply, &drives[numdrives - 1].did, sizeof(u32), NULL, 0);

	return;
}

void remove_drive(thread_num devprocess, u32 did)
{
	dprintf("removing drive...\n");
	for (u32 i = 0; i < numdrives; i++)
	{
		if (drives[i].did == did && devprocess.pid == drives[i].handler.pid)
		{
			send_ipc(drives[i].handler, CODE_vfs_removed, NULL, 0, NULL, 0);
		}
	}
}

void detect_fs(u32 did){
	u32 code;
	int i;
	detectfs_request request;

	dprintf("detecting FS...\n");

	struct drive *drive = NULL;
	for (i = 0; i < numdrives; i++)
	{
		if (drives[i].did == did)
		{
			drive = &drives[i];
			break;
		}
	}
	if (drive == NULL)
	{
		// (nothing to ask the file systems to read from)
		dprintf("VFS: no drive with id %u\n", (unsigned)did);
		return;
	}
	request.device_handler = drive->handler;
	request.did = did;
	request.readcode = drive->readcode;
	request.writecode = drive->writecode;

	for (i = 0; i < numfs; i++)
	{
		send_ipc(allfs[i].handler, CODE_vfs_detect_fs, &request, sizeof(detectfs_request), NULL, 0);
		receive_ipc_from(allfs[i].handler, &code, NULL, 0, NULL, 0);
		if(code == 1)
		{
			drive->fs = &allfs[i];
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
