#include "os.h"
#include "vfs.h"
#include "diag.h"

void entry(void) {
	set_ipc_name("VFS");

	print("VFS: v%s starting...   ", VERSION);

	/* Do initialisation here */

	print("OK\n");

	while(1) {
		i_give_up();
	}
}
