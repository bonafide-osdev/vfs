#include "os.h"
#include "locks.h"
#include "vfs.h"
#include "uvfs.h"
#include "detectfs.h"
#include "diag.h"
#include "console.h"
#include "locks.h"
#include "malloc.h"

#define BUFFER_SIZE 1024

void entry(void) {
	u32 code;
	char * buffer = (char *) malloc(BUFFER_SIZE);
	thread_num sender;

	set_ipc_name("VFS");

	dprintf("VFS: v%s starting...\n", VERSION);

	/* Do initialisation here */
	vfs_init();
	mkdir("/demo");
	touch("/demo/test");
	
	dprintf("OK\n");
	
	while(1) {
		// handle IPC
		receive_ipc(&sender, &code, buffer, BUFFER_SIZE, NULL, 0);
		switch (code) {
			case CODE_vfs_unused:
				dprintf("VFS: 0 isnt used\n");
				break;
			case CODE_vfs_read:
				dprintf("VFS: 1 yippy read time\n");
				break;
			case CODE_vfs_write:
				dprintf("VFS: 2 yippy write time\n");
				break;
			case CODE_vfs_remove_drive:
				remove_drive(sender, *(u32*)buffer);
				break;
			case CODE_vfs_add_drive:
				add_new_drive(sender, (drivereg_request*)buffer);
				break;
			case CODE_vfs_add_fs:
				add_new_fs(sender, buffer);
				break;
			case CODE_vfs_detect_fs:
			{
				u32 did = *(u32*)buffer;	// (before the name goes over it)
				get_thread_name(sender, buffer, BUFFER_SIZE);
				dprintf("from %s\n", buffer);
				detect_fs(did);
				break;
			}
			default:
				dprintf("VFS: Unknown %i\n",(int)code);
				break;
		}
		i_give_up();
	}
}
