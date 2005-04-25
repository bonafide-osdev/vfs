#include "os.h"
#include "locks.h"
#include "vfs.h"
#include "vfs/vfs.h"
#include "devices.h"
#include "diag.h"
#include "malloc.h"
#include "string.h"

#define BUFFER_SIZE 1024

void entry(void) {
	u32 code;
	thread_num sender;
	char *buffer = malloc(BUFFER_SIZE);
	set_ipc_name("VFS");
	setup_devices();

	dprintf("VFS: v%s starting...\n", VFS_VERSION);

	dprintf("OK\n");
	
	while(1) {
		// handle IPC
		receive_ipc(&sender, &code, buffer, BUFFER_SIZE, NULL, 0);
		buffer[BUFFER_SIZE - 1] = '\0';	// (a file system's name must end in the buffer)
		switch (code) {
			case CODE_vfs_remove_drive:
				remove_drive(sender, *(u32*)buffer);
				break;
			case CODE_vfs_add_drive:
				add_new_drive(sender, (drivereg_request*)buffer);
				break;
			case CODE_vfs_add_fs:
				add_new_fs(sender, buffer, 1);
				break;
			case CODE_vfs_detect_fs:
				detect_fs(sender,*(u32*)buffer);
				break;
			default:
				dprintf("VFS: Unknown %i\n", (int)code);
				break;
		}
	}
}
