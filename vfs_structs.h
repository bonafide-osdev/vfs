//              ---- vfs_structs.h ----
// this source code (making up part of the VFS engine)
// is copyright 2008 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#ifndef vfs_structs_h
#define vfs_structs_h

#include "sys/types.h"
#include "sys/cap.h"
#include "auth/auth.h"
#include "vfs/file.h"

typedef struct file_system_s {
	struct file_system_s *next;
	cap_id driver; // how to talk to the driver
	bool write; // can we write with it ?
	bool read; // can we read with it ? (kinda useless without this)
	bool disk; // data is stored on a disk
	char name[16]; // (if it isn't) what paths call it
	char type[16]; // what sort it is
	struct fs_message_s *unsent; // what there's been no room for yet (the oldest is first)
} file_system;

typedef enum {
	disk_checking = 1, // does it have partitions ?
	disk_ready, // an FS driver can have it
	disk_partitioned, // its partitions are disks, for those to have
} disk_state;

// (Or a partition of one, or a file system that doesn't use one)
typedef struct storage_device_s {
	struct storage_device_s *next;
	cap_id driver; // how to talk to the driver
	u32 driver_id; // devmgr's id for it (0: this isn't on a real disk)
	bool waiting; // the driver has ended, but it's being started again
	u32 localid; // the driver's id for it
	u32 id; // and ours
	u32 whole; // our id for the disk that it's a partition of (0: it isn't one)
	u64 first; // the driver's number for the first block
	u64 block_count; // how many blocks
	u32 block_size; // of how big ? (in Bytes)
	bool writable; // can we write to it ?
	bool readable; // can we read it ? (kinda useless without this)
	file_system *fs; // which FS driver has it (NULL: none)
	char label[16]; // what it's called ("": it isn't)
	disk_state state;
	// Looking for partitions: which table's being read, where the extended partition is, and
	// how many tables there have been
	u64 table, extended;
	u32 tables;
	struct gpt_s *gpt; // (NULL: it isn't a GUID partition table that's being read)
} storage_device;

// Someone whose programs use files
typedef struct vfs_user_s {
	struct vfs_user_s *next;
	u32 uid;
	bool everything; // can they use all of the file systems, by their own names ?
	size_t mount_count;
	auth_get_mount_t *mounts; // (these are looked for first)
} vfs_user;

// What a program calls a file: /mount/dir/file. It can be longer than drivers' while it still has ".." in it
#define WHOLE_PATH_MAX 1024
typedef struct whole_path_s {
	size_t checked; // how much of it is a directory, and has no links
	char text[WHOLE_PATH_MAX];
} whole_path;

// Where a path really is
typedef struct mount_place_s {
	const storage_device *sd;
	bool writable; // is the user allowed to ? (If it can be at all)
	bool top; // it's the mount point itself
	char path[VFS_PATH_MAX]; // and for the FS driver
} mount_place;

#endif
