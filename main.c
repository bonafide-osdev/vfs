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

	printf("VFS: v%s starting...   ", VERSION);

	/* Do initialisation here */
	vfs_init();
	mkdir("/demo");
	//touch("/demo/test");
	i_give_up();

	printf("OK\n");
	
	while(1) {
		// handle IPC
		receive_ipc(&sender, &code, buffer, BUFFER_SIZE, NULL, 0);
		codet = code;
		switch (code) {
			case 0: printf("VFS: 0 isnt used\n");
				break;
			case 1: printf("VFS: 1 yippy read time\n");
				break;
			case 2: printf("VFS: 2 yippy write time\n");
				break;
			default: printf("VFS: Unknown %i\n",codet);
				break;
		}
		i_give_up();
	}
}
