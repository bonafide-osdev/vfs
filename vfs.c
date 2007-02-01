//              ---- vfs.c ----
// this source code (making up part of the VFS engine)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "sys/os.h"
#include "stdlib.h"
#include "string.h"
#include "extra/diag.h"

#include "vfs_structs.h"

struct v_system *v_system;

bool init_structs(void){
	v_system = malloc(sizeof(struct v_system));
	if(v_system == NULL){
		debug_printf("VFS: v_system failed\n");
		return false;
	}
	memset(v_system, 0, sizeof(struct v_system)); // (nothing in it)
	return true;
}
