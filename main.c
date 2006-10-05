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

#include "os/os.h"
#include "extra/diag.h"

#include "vfs_structs.h"

void entry(void){
	if(!init_structs()){
		return;
	}
	debug_printf("VFS: started\n");

	while(1){
		yield(); // (there's nothing to do yet)
	}
}
