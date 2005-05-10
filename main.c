#include "os.h"
#include "locks.h"
#include "vfs.h"
#include "vfs/vfs.h"
#include "devices.h"
#include "diag.h"
#include "malloc.h"
#include "string.h"

#define BUFFER_SIZE 4096	// 4k (or 1 page)
#define VIRT_SIZE 16	// pages for a file system's shared data: 16 pages should suffice

void entry(void) {
	u32 code;
	//u32 length; // how long was the shared data (not working yet)
	thread_num sender;
	char *buffer = malloc(BUFFER_SIZE);
	char *virt_buffer = virt_alloc(VIRT_SIZE * 4096); // allocate a place for incoming shared mem
	set_ipc_name("VFS");
	setup_devices();

	dprintf("VFS: v%s starting...\n", VFS_VERSION);
	setup_files();
	setup_files();
	dprintf("OK\n");
	
	while(1) {
		// handle IPC
		receive_ipc(&sender, &code, buffer, BUFFER_SIZE, virt_buffer, VIRT_SIZE * 4096);
		buffer[BUFFER_SIZE - 1] = '\0';	// (a file system's name must end in the buffer)
		switch (code) {
			case VFS_dev_remove_dev:
				remove_drive(sender, *(u32*)buffer);
				break;
			case VFS_dev_add_dev:
				add_new_drive(sender, (drivereg_request*)buffer);
				break;
			case VFS_dev_add_fs:
				add_new_fs(sender, buffer, 1);
				break;
			case VFS_dev_detect_fs:
				detect_fs(sender,*(u32*)buffer);
				break;
			case VFS_file_open:
				open_file((vfs_file_open*)buffer,sender,BUFFER_SIZE);
				break;
			case VFS_file_read:
				read_file((vfs_file_read*)buffer,sender);
				break;
			case VFS_dev_file_op:
				file_op((vfs_fs_file_request*)buffer,sender,virt_buffer);
				break;
			default:
				dprintf("VFS: Unknown %i\n", (int)code);
				break;
		}
	}
}
