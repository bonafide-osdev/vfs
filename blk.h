/*
 * When a process want to read/write something from/to a block device, it uses a
 * vfs_request
 */





/* vfs_request types */
#define	READ	0
#define	WRITE	1





/* I have to think about this */
struct vfs_request {
	u8  type;						/* READ or WRITE */
	u8  errors;						/* Errors counter */
	u32 sector; 					/* We begin with this sector */
	u32 nb_sectors;				/* We are going to read/write nb_sectors sectors */
	u32 buffer;						/* Data is stored in buffer */
	struct vfs_request *next;	/* Pointer to next request */
};
