#ifndef vfs_detectfs_h
#define vfs_detectfs_h

#include "types.h"

struct file_system{
	thread_num handler;
	char name[16];

	//struct file_system *next;   //use linked list
};

struct drive{
	thread_num handler;
	struct file_system *fs;
	u32 did;			// device ID
	u32 readcode, writecode;
	u8 ownfs;
};

void add_new_drive(thread_num devprocess, drivereg_request *request);
void remove_drive(thread_num devprocess, u32 did);
void detect_fs(u32 did);
void add_new_fs(thread_num devprocess, const char *name, u8 autodetect);
thread_num get_fs(thread_num device);

#endif
