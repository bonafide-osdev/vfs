//              ---- vfs_structs.h ----
// this source code (making up part of the VFS engine)
// is copyright 2008 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#ifndef vfs_structs_h
#define vfs_structs_h

#include "sys/types.h"
#include "sys/cap.h"

typedef struct file_system_s {
	struct file_system_s *next;
	cap_id driver; // how to talk to the driver
	bool write; // can we write with it ?
	bool read; // can we read with it ? (kinda useless without this)
	bool disk; // data is stored on a disk
} file_system;

typedef struct storage_device_s {
	struct storage_device_s *next;
	cap_id driver; // how to talk to the driver
	u32 localid; // the driver's id for it
	u32 id; // and ours
	u64 block_count; // how many blocks
	u32 block_size; // of how big ? (in Bytes)
	bool writable; // can we write to it ?
	bool readable; // can we read it ? (kinda useless without this)
	file_system *fs; // which FS driver has it (NULL: none)
} storage_device;

#endif
