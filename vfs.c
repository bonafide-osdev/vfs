#include "os.h"
#include "diag.h"
#include "locks.h"
#include "vfs.h"
#include "uvfs.h"
#include "malloc.h"
#include "string.h"
#include "extras.h"

int vfs_do_request(vfs_fs_request request, void *buffer)
{
	thread_num handler;

	handler = find_ipc_name("FS-EXT2");
	if (handler.pid != INVALID_PID)
	{
		send_ipc(handler, CODE_vfs_request, &request, sizeof(request), buffer, request.length);
	}
	return 0;
}
