#ifndef vfs_devices_h
#define vfs_devices_h

#include "types.h"
#include "vfs/vfs.h"

struct file_system {
	thread_num handler;
	char name[16];

	//struct file_system *next;   //use linked list
};

struct drive {
	thread_num handler;	// what ipc address its registered to
	struct file_system *fs;	// fs thats handling it (NULL when none is)
	u32 did;	// device ID
	u32 fs_id;	// FS id (assigned by file system
	u8 ownfs;	// if 1 then its handling itself
};

void setup_devices(void);
void add_new_drive(thread_num devprocess, drivereg_request *request);
void remove_drive(thread_num devprocess, u32 did);
void detect_fs(thread_num devprocess, u32 did);
void add_new_fs(thread_num fsprocess, const char *name, u8 autodetect);
thread_num get_fs(thread_num device);

#endif
