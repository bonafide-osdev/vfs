#include "os.h"
#include "locks.h"
#include "vfs.h"
#include "vfs/vfs.h"
#include "devices.h"
#include "diag.h"
#include "malloc.h"
#include "string.h"

#define BUFFER_SIZE 4096	// 4k (or 1 page)

void entry(void) {
	u32 code;
	thread_num sender;
	char *buffer = malloc(BUFFER_SIZE);
	set_ipc_name("VFS");
	setup_devices();

	dprintf("VFS: v%s starting...\n", VFS_VERSION);
	setup_files();
	setup_files();
	dprintf("OK\n");
	
	while(1) {
		// handle IPC
		receive_ipc(&sender, &code, buffer, BUFFER_SIZE, NULL, 0);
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
				file_op((vfs_fs_file_request*)buffer,sender);
				break;
			default:
				dprintf("VFS: Unknown %i\n", (int)code);
				break;
		}
	}
}
