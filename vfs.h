
/* Here we should think about POSIX functions  :) - GaLi */
#include "uvfs.h"

#define	VERSION	"0.0"

struct vfs_file {
	unsigned long length;
	void *data;
	unsigned short type;
	char name[16];
};

struct vfs_dir {
	struct vfs_dir **sub_dirs;
	struct vfs_file **files;
	void *priv;
	lock lock;
	int directory_count;
	int file_count;
	char name[16];
};

typedef struct
{
	enum { READ, WRITE, LIST, DELETE, RENAME, MKDIR } type;
	u64 offset;			// the offset into the file to act upon (ignored for LIST, DELETE, and RENAME)
	u64 length;			// the length of the act for READ/WRITE, the maximum directory listing length for LIST (ignored for DELETE and RENAME)
} vfs_fs_request;

int vfs_do_request(vfs_fs_request request, const char *path1, const char *path2, void *buffer);	// path1 is always used, path2 is only used for RENAME
int vfs_mkdir(const char *path);
int vfs_delete(const char *path);
int vfs_write(const char *path, void *data, int offset, int length);
int vfs_read(const char *path, void *data, int offset, int length);
int vfs_rename(const char *path, const char *newpath);
int vfs_list(const char *path, char *listing, int maxlength);
