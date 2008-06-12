//              ---- vfs.h ----
// this source code (making up part of the VFS engine)
// is copyright 2008 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#ifndef vfs_h
#define vfs_h

#include "vfs/disk.h"

#include "vfs_structs.h"

// from debug.c
void debug_init(void); // make a console for debug_print
void debug_print(const char *format, ...) __attribute__((format(printf, 1, 2))); // (on it, and the kernel's log)

// from disk.c
void disk_register(cap_id driver, const vfs_disk_register *vdr); // a driver has a disk
void disk_driver_gone(cap_id driver); // forget its disks

#endif
