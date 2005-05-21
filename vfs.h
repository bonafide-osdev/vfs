#ifndef vfs_server_vfs_h
#define vfs_server_vfs_h

#include "vfs/vfs.h"
#include "auth.h"

// A file the VFS has open (not used yet)
struct internal_file {
	user_mp_t *MP; // what mp its using
	thread_num *owners; // list of owners (only 1 owner is supported currently)
	thread_num fs_handler; // saves looking it up everytime
	mimetype_t mimetype; // mime-type (so users dont need file extentions anymore)
	vfs_fs_file_request *pending; // currently running (or pending) file operations
	char *path; // where the file is (also add MP->path for the fs)
	char *file; // file name
	void *data; // file data (just a buffer)
	u64 data_start; // where does the buffer start in the file
	u64 data_length; // how much do we have ?
	u32 fs_id; // fs handlers id for this file
	u32 fs_dev_id; // fs handlers id for the device
	u32 vfs_id; // what id we assigned this file ourselfs
	u8 mode; // RW/RO
	u8 owners_c; // how many owners
	u8 operations_c; // how many file operations are running
};

#define INVALID_FILE_ID	0xFFFFFFFF	// (get_file_id's answer when it has no room)

void setup_files(void);
struct internal_file *new_int_file(void);
struct internal_file *find_file(u32 id);
u32 get_file_id(void);
bool check_file_id(u32 file_id);
void free_file_id(u32 file_id);
#define VIRT_SIZE 16	// pages for a file system's shared data: 16 pages should suffice

void file_op(vfs_fs_file_request* ffr,thread_num sender,void *virt_buff);	// a file system answering a request (virt_buff: its shared data)
void open_file(vfs_file_open *vfo, thread_num sender, size_t size);	// size: the request buffer's size
void read_file(vfs_file_read *vfr,thread_num sender);
void size_file(vfs_file_size *v_f_s, thread_num sender);	// asks the file system for an open file's size

#endif
