#include "os.h"
#include "vfs.h"
#include "diag.h"
#include "locks.h"

void entry(void) {
	set_ipc_name("VFS");

	grab_startup_lock();
	print("VFS: v%s starting...   ", VERSION);

	/* Do initialisation here */
	i_give_up();

	print("OK\n");
	release_startup_lock();

	while(1) {
		i_give_up();
	}
}
