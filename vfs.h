#include "uvfs.h"

#define VERSION	"0.1 : Dragon88"

int vfs_do_request(vfs_fs_request request, thread_num sender, const char *path1, const char *path2, void *buffer);	// path1 is always used, path2 is only used for RENAME
int vfs_mkdir(const char *path, thread_num sender);
int vfs_delete(const char *path, thread_num sender);
int vfs_write(const char *path, thread_num sender, void *data, int offset, int length);
int vfs_read(const char *path, thread_num sender, void *data, int offset, int length);
int vfs_rename(const char *path, thread_num sender, const char *newpath);
int vfs_list(const char *path, thread_num sender, char *listing, int maxlength);
