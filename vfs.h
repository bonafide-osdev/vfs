//              ---- vfs.h ----
// this source code (making up part of the VFS engine)
// is copyright 2008 Scott Parlane, ALL RIGHTS RESERVED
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
void disk_driver_gone(cap_id driver); // it could be back, so its disks wait for that
void disk_driver_lost(u32 driver_id); // it won't be, so forget them
void disk_gone(cap_id driver, u32 localid); // or only one of them (and its partitions)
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
// Send something to an FS driver. If too much is waiting for it already, this is kept until there's room. false: it
// couldn't be (and cap is still ours)
bool fs_send(file_system *fs, const void *message, size_t size, cap_id cap);
void fs_send_unsent(void); // is there room for any of that now ?
void fs_try_disk(file_system *fs, storage_device *sd); // is this disk for it ?
void fs_disk_gone(const storage_device *sd); // tell the one that has it
void fs_disk_again(storage_device *sd); // the same, when the disk has a new driver
void fs_all_try_disk(storage_device *sd); // or for any of them ?
void fs_is_disk(cap_id driver, const vfs_fs_is_disk *vfid); // what the FS driver said
void fs_read_reply(file_system *fs, storage_device *sd, u64 start, u32 count, const void *data);

// from partition.c
void partitions_find(storage_device *sd); // does it have any ? Then offer them, or it, to FS drivers
void partitions_read_reply(storage_device *sd, const void *data); // (NULL: it couldn't be read)

// from gpt.c
void gpt_find(storage_device *sd); // it has GUID partition tables: get the partitions
void gpt_read_reply(storage_device *sd, const void *data); // (NULL: it couldn't be read)
void gpt_forget(storage_device *sd); // stop, if that's still being done

// from user.c
void client_add(const auth_service_cap *asc); // auth says that a program can talk to us
bool client_is(cap_id program); // is it one of those ?
void client_gone(cap_id program);
// Whose mount points a program uses. uid: who it says that it's for, if it isn't a user's. NULL: it
// can't have any
const vfs_user *client_user(cap_id program, u32 uid);

// from mount.c
// Find where one of a user's paths is. false: it isn't on any of their mount points
bool mount_find(const vfs_user *user, const char *path, mount_place *place);
bool mount_is_root(const char *path); // is it "/", which has all the mount points ?
void mounts_ask(cap_id from, const vfs_user *user, const vfs_file_ask *vfa); // a program wants to know what there is
void mounts_list(cap_id from, const vfs_user *user, const vfs_file_ask *vfa); // the same, but as what's in a directory
void mount_label(storage_device *sd, const char *label); // it's what the disk is called

// from path.c
// Put what a program calls a file here, without any "." or "//". false: it can't be one, or it's too long
bool path_set(whole_path *path, const char *from);
// Take out each "..", and what's before it. That could be a link, so if nobody's checked it, this returns how
// much of the path is up to there: carry on when checked is that. (0: it's done)
size_t path_go_up(whole_path *path);
size_t path_parent(const whole_path *path); // the same, for the directory that it's in
// What's up to end is a link to this, so go there. Returns vfs_file_ok, or what's wrong
vfs_file_status path_follow(whole_path *path, size_t end, const char *to, size_t length);

// from file.c
void file_ask(cap_id from, const vfs_file_ask *vfa, size_t size); // a program wants to read or write a file
void file_answered(cap_id driver, vfs_file_answer *answer, size_t size); // what the FS driver said
void file_program_gone(cap_id program); // it doesn't want them any more
void file_fs_gone(const file_system *fs); // it can't answer now

#endif
