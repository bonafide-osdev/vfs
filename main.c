#include "os.h"
#include "locks.h"
#include "vfs.h"
#include "diag.h"
#include "console.h"
#include "locks.h"
#include "malloc.h"

#define BUFFER_SIZE 1024

void entry(void) {
	u32 code;
	unsigned int codet;
	char * buffer = (char *) malloc(BUFFER_SIZE);
	thread_num sender;

	set_ipc_name("VFS");

	grab_console();
	print("VFS: v%s starting...   ", VERSION);

	/* Do initialisation here */
	vfs_init();
	mkdir("/demo");
	touch("/demo/test");
	i_give_up();

	print("OK\n");
	release_console();

	while(1) {
		// handle IPC
		receive_ipc(&sender, &code, buffer, BUFFER_SIZE, NULL, 0);
		codet = code;
		grab_console();
		switch (code) {
			case 0: print("VFS: 0 isnt used\n");
				break;
			case 1: print("VFS: 1 yippy read time\n");
				break;
			case 2: print("VFS: 2 yippy write time\n");
				break;
			default: print("VFS: Unknown %i\n",codet);
				break;
		}
		release_console();
		i_give_up();
	}
}
