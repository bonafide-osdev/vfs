//              ---- vfs.h ----
// this source code (making up part of the VFS engine)
// is copyright 2008 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#ifndef vfs_h
#define vfs_h

#include "vfs/disk.h"
#include "vfs/file.h"
#include "vfs/fs.h"

#include "vfs_structs.h"

// from debug.c
void debug_init(void); // make a console for debug_print
void debug_print(const char *format, ...) __attribute__((format(printf, 1, 2))); // (on it, and the kernel's log)

// from disk.c
void disk_register(cap_id driver, const vfs_disk_register *vdr); // a driver has a disk
void disk_driver_gone(cap_id driver); // forget its disks
storage_device *disk_first(void); // (they have a next)
storage_device *disk_find(u32 id); // (NULL: there isn't one)
void disk_try_fs(file_system *fs); // are any of the disks for this one ?
void disk_add_fs(file_system *fs); // one that doesn't use a disk. (It's in the list, so that files can be on it)
void disk_add_partition(const storage_device *whole, u64 first, u64 count);
// Read some blocks for an FS driver: fs_read_reply gets them, later. (Or, if fs is NULL,
// partitions_read_reply does)
bool disk_read(storage_device *sd, file_system *fs, u64 start, u32 count);
void disk_read_reply(cap_id driver, const vfs_disk_read_reply *vdrr, size_t size);
bool disk_give(storage_device *sd, file_system *fs, cap_id *cap); // cap is for the FS driver
void disk_fs_gone(file_system *fs); // it can't have disks, or wait for them

// from fs.c
void fs_register(cap_id driver, const vfs_fs_register *vfr); // there's an FS driver
void fs_driver_gone(cap_id driver);
bool fs_is_driver(cap_id cap);
void fs_try_disk(file_system *fs, storage_device *sd); // is this disk for it ?
void fs_all_try_disk(storage_device *sd); // or for any of them ?
void fs_is_disk(cap_id driver, const vfs_fs_is_disk *vfid); // what the FS driver said
void fs_read_reply(file_system *fs, storage_device *sd, u64 start, u32 count, const void *data);

// from partition.c
void partitions_find(storage_device *sd); // does it have any ? Then offer them, or it, to FS drivers
void partitions_read_reply(storage_device *sd, const void *data); // (NULL: it couldn't be read)

// from mount.c
// Which mount point a path's on, and what the file's called there. NULL: there isn't one
const storage_device *mount_find(const char *path, const char **file);
bool mount_is_root(const char *path); // is it "/", which has all the mount points ?
void mounts_ask(cap_id from, const vfs_file_ask *vfa); // a program wants to know what there is
void mounts_list(cap_id from, const vfs_file_ask *vfa); // the same, but as what's in a directory
void mount_label(storage_device *sd, const char *label); // it's what the disk is called

// from file.c
void file_ask(cap_id from, const vfs_file_ask *vfa, size_t size); // a program wants to read or write a file
void file_answered(cap_id driver, vfs_file_answer *answer, size_t size); // what the FS driver said
void file_program_gone(cap_id program); // it doesn't want them any more
void file_fs_gone(const file_system *fs); // it can't answer now

#endif
