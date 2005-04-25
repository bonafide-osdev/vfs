#ifndef vfs_server_vfs_h
#define vfs_server_vfs_h

#include "vfs/vfs.h"
#include "auth.h"

// A file the VFS has open (not used yet)
struct internal_file {
	user_mp_t *MP; // what mp its using
	thread_num *owners; // list of owners
	thread_num fs_handler; // saves looking it up everytime
	//mimetype_t mimetype; // mime-type (so users dont need file extentions anymore)
	//file_operation *file_operations; // currently running file operations
	char *path; // where the file is (also add MP->path for the fs)
	char *file; // file name
	void *data; // file data (just a buffer)
	unsigned int data_start; // where does the buffer start in the file
	unsigned int data_length; // how much do we have ?
	unsigned int fs_id; // fs handlers id for this file
	unsigned int vfs_id; // what id we assigned this file ourselfs
	u8 mode; // RW/RO
	u8 owners_c; // how many owners
	u8 operations_c; // how many file operations are running
};

// (svn r589 took these out of vfs.c while the VFS is reworked)
// (_vfs_ names, as libvfs's vfs_ functions are declared in vfs/vfs.h too)
int vfs_do_request(vfs_fs_request request, thread_num sender, const char *path1, const char *path2, void *buffer);	// path1 is always used, path2 is only used for RENAME
int _vfs_mkdir(const char *path, thread_num sender);
int _vfs_delete(const char *path, thread_num sender);
int _vfs_write(const char *path, thread_num sender, void *data, int offset, int length);
int _vfs_read(const char *path, thread_num sender, void *data, int offset, int length);
int _vfs_rename(const char *path, thread_num sender, const char *newpath);
int _vfs_list(const char *path, thread_num sender, char *listing, int maxlength);

#endif
