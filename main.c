//              ---- main.c ----
// this source code (making up part of the VFS engine)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// we have serveral jobs but mostly
// we know every disk in the system
// we know every fs driver in the system

// this means we can:
// supply files from disk to applications on request
// automatically mount disks as they are connected (or an FS drivers becomes available)

#include "sys/os.h"
#include "extra/diag.h"

#include "vfs_structs.h"

int main(void){
	set_description("VFS");
	if(!init_structs()){
		printf("VFS: thanks, but i like running where i actually work\n");
		return 1;
	}
	printf("VFS: started\n");

	while(1){
		// (there's nothing to do yet)
		cap_id from = { CAP_ALL };
		char message;
		if(ipc_recv(&from, &message, sizeof(message), NULL, 0, true) == 0){
			yield();
		}
	}
}
