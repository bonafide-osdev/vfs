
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
	enum { READ, WRITE, LIST, DELETE, RENAME } type;
	u64 offset;			// the offset into the file to act upon (ignored for LIST, DELETE, and RENAME)
	u64 length;			// the length of the act for READ/WRITE, the maximum directory listing length for LIST (ignored for DELETE and RENAME)
} vfs_fs_request;

int vfs_do_request(vfs_fs_request request, void *buffer);
