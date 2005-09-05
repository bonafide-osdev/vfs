#ifndef vfs_devices_h
#define vfs_devices_h

#include "types.h"
#include "vfs/vfs.h"

struct file_system {
	pid_t handler;
	char name[16];
};

struct drive {
	pid_t handler;	// what ipc address its registered to
	struct file_system *fs;	// fs thats handling it (NULL when none is)
	u32 did;	// device ID
	u32 fs_id;	// FS id (assigned by file system)
	u8 ownfs;	// if 1 then its handling itself
};

void setup_devices(void);
void add_new_drive(pid_t devprocess, drivereg_request *request);
void remove_drive(pid_t devprocess, u32 did);
void detect_fs(pid_t devprocess, u32 did);
void add_new_fs(pid_t fsprocess, const char *name, u8 autodetect);
pid_t getfs(pid_t driver,u32 did);
#define NO_FS_ID	0xFFFFFFFF	// (getfs_id's answer when nothing handles the drive)
u32 getfs_id(pid_t driver,u32 did);	// the FS's id for the drive (the did when it is its own)

#endif
