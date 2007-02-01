//              ---- vfs_structs.h ----
// this source code (making up part of the VFS engine)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#ifndef vfs_structs_h
#define vfs_structs_h

#include "sys/types.h"
#include "sys/cap.h"

// a disk driver
struct driver {
	cap_id cap; // how to contact
};

// a FS in the system
struct FS {
	cap_id cap; // how to contact
};

struct v_system {
	struct driver **drivers;
	int drivers_c;
	struct FS **FSs;
	int FSs_c;
};

extern struct v_system *v_system;

bool init_structs(void);

#endif
