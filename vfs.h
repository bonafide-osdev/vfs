#ifndef vfs_server_vfs_h
#define vfs_server_vfs_h

#include "vfs/vfs.h"

// (_vfs_ names, as libvfs's vfs_ functions are declared in vfs/vfs.h too)
int vfs_do_request(vfs_fs_request request, thread_num sender, const char *path1, const char *path2, void *buffer);	// path1 is always used, path2 is only used for RENAME
int _vfs_mkdir(const char *path, thread_num sender);
int _vfs_delete(const char *path, thread_num sender);
int _vfs_write(const char *path, thread_num sender, void *data, int offset, int length);
int _vfs_read(const char *path, thread_num sender, void *data, int offset, int length);
int _vfs_rename(const char *path, thread_num sender, const char *newpath);
int _vfs_list(const char *path, thread_num sender, char *listing, int maxlength);

#endif
