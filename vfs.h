
/* Here we should think about POSIX functions  :) - GaLi */


#define	VERSION	"0.0"

#define VFS_PATH_MAX	256	// <--- very very broken. Needs to be like 4096 at least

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
	const char path[VFS_PATH_MAX];	// the absolute pathname of the file to read
	const char path2[VFS_PATH_MAX];	// only used for RENAME. What to change the name to
	u64 offset;			// the offset into the file to act upon (ignored for LIST, DELETE, and RENAME)
	u64 length;			// the length of the act for READ/WRITE, the maximum directory listing length for LIST (ignored for DELETE and RENAME)
	void *data;			// where to read/write data to, or where to copy the directory listing to (ignored for DELETE and RENAME)
} vfs_fs_request;

void vfs_init(void);
int vfs_create_dir(const char *name,const char *path);
int vfs_create_file(const char *name,const char *path);
struct vfs_dir *vfs_find_dir(const char *path);
void mkdir(const char *path);
void touch(const char *path);
