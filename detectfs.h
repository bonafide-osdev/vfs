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
	struct file_system fs;

	u32 readcode, writecode;
};

typedef struct{
	thread_num device_handler;
	
	u32 readcode, writecode;
} detectfs_request;



void detect_fs(detectfs_request *request);
void add_new_fs(thread_num devprocess, const char *name);

#endif
