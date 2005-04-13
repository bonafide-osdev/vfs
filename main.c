#include "os.h"
#include "locks.h"
#include "vfs.h"
#include "vfs/vfs.h"
#include "detectfs.h"
#include "diag.h"
#include "console.h"
#include "malloc.h"
#include "string.h"

#define BUFFER_SIZE 4096

void entry(void) {
	u32 code;
	char *buffer = (char *)malloc(BUFFER_SIZE);
	char *shared_buffer = (char*)virt_alloc(BUFFER_SIZE);
	thread_num sender;
	int length;
	int offset;
	char temp[128];

	set_ipc_name("VFS");

	dprintf("VFS: v%s starting...\n", VFS_VERSION);

	dprintf("OK\n");
	
	while(1) {
		// handle IPC
		receive_ipc(&sender, &code, buffer, BUFFER_SIZE, shared_buffer, BUFFER_SIZE);
		buffer[BUFFER_SIZE - 1] = '\0';	// (the path must end in the buffer)
		get_thread_name(sender, temp, sizeof(temp));
		dprintf("VFS: Got request %i from %s\n", (int)code, temp);
		switch (code) {
			case CODE_vfs_read:
				memcpy(&offset, &shared_buffer[0], 4);
				memcpy(&length, &shared_buffer[4], 4);
				if (length < 0 || length > BUFFER_SIZE) {	// (the data must fit the shared buffer)
					send_ipc(sender, 0, NULL, 0, NULL, 0);
					break;
				}
				code = _vfs_read(buffer, sender, shared_buffer, offset, length);
				send_ipc(sender, code, NULL, 0, shared_buffer, length);
				break;
			case CODE_vfs_write:
				memcpy(&offset, &shared_buffer[0], 4);
				memcpy(&length, &shared_buffer[4], 4);
				if (length < 0 || length > BUFFER_SIZE - 8) {	// (the data must fit after offset and length)
					send_ipc(sender, 0, NULL, 0, NULL, 0);
					break;
				}
				// the data goes on from the start of the shared buffer (overlapping: memmove)
				memmove(shared_buffer, &shared_buffer[8], length);
				code = _vfs_write(buffer, sender, shared_buffer, offset, length);
				send_ipc(sender, code, NULL, 0, NULL, 0);
				break;
			case CODE_vfs_create:
				shared_buffer[BUFFER_SIZE - 1] = '\0';	// (the path comes in the shared buffer)
				code = _vfs_write(shared_buffer, sender, NULL, 0, 0);	// (an empty write creates it)
				send_ipc(sender, code, NULL, 0, NULL, 0);
				break;
			case CODE_vfs_rename:
				shared_buffer[BUFFER_SIZE - 1] = '\0';	// (the new path must end in it too)
				code = _vfs_rename(buffer, sender, shared_buffer);
				send_ipc(sender, code, NULL, 0, NULL, 0);
				break;
			case CODE_vfs_delete:
				shared_buffer[BUFFER_SIZE - 1] = '\0';	// (the path comes in the shared buffer)
				code = _vfs_delete(shared_buffer, sender);
				send_ipc(sender, code, NULL, 0, NULL, 0);
				break;
			case CODE_vfs_list:
				code = _vfs_list(buffer, sender, shared_buffer, BUFFER_SIZE);
				send_ipc(sender, code, NULL, 0, shared_buffer, BUFFER_SIZE);
				break;
			case CODE_vfs_mkdir:
				shared_buffer[BUFFER_SIZE - 1] = '\0';	// (the path comes in the shared buffer)
				code = _vfs_mkdir(shared_buffer, sender);
				send_ipc(sender, code, NULL, 0, NULL, 0);
				break;
			case CODE_vfs_remove_drive:
				remove_drive(sender, *(u32*)buffer);
				break;
			case CODE_vfs_add_drive:
				add_new_drive(sender, (drivereg_request*)buffer);
				break;
			case CODE_vfs_add_fs:
				add_new_fs(sender, buffer, 1);
				break;
			case CODE_vfs_detect_fs:
				detect_fs(*(u32*)buffer);
				break;
			default:
				dprintf("VFS: Unknown %i\n", (int)code);
				break;
		}
		yield();
	}
}
