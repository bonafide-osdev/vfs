
/* Here we should think about POSIX functions  :) - GaLi */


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

void vfs_init(void);
int vfs_create_dir(const char *name,const char *path);
int vfs_create_file(const char *name,const char *path);
struct vfs_dir *vfs_find_dir(const char *path);
void mkdir(const char *path);
void touch(const char *path);
