
/* Here we should think about POSIX functions  :) - GaLi */
#include "uvfs.h"

#define	VERSION	"0.0"

typedef struct
{
	enum { READ, WRITE, LIST, DELETE, RENAME, MKDIR } type;
	thread_num handler;
	u64 offset;			// the offset into the file to act upon (ignored for LIST, DELETE, and RENAME)
	u64 length;			// the length of the act for READ/WRITE, the maximum directory listing length for LIST (ignored for DELETE and RENAME)
} vfs_fs_request;

int vfs_do_request(vfs_fs_request request, thread_num sender, const char *path1, const char *path2, void *buffer);	// path1 is always used, path2 is only used for RENAME
int vfs_mkdir(const char *path, thread_num sender);
int vfs_delete(const char *path, thread_num sender);
int vfs_write(const char *path, thread_num sender, void *data, int offset, int length);
int vfs_read(const char *path, thread_num sender, void *data, int offset, int length);
int vfs_rename(const char *path, thread_num sender, const char *newpath);
int vfs_list(const char *path, thread_num sender, char *listing, int maxlength);
