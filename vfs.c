#include "os.h"
#include "diag.h"
#include "locks.h"
#include "vfs.h"
#include "uvfs.h"
#include "malloc.h"
#include "string.h"
#include "extras.h"
#include "auth.h"
#include "detectfs.h"

// Passes a request on to the mount point's driver, and returns its answer (non-zero when it worked).
// path1 starts with its mount point, :name:, which AUTH turns into the driver for sender.
// The paths follow as one shared block: path1, its terminator, path2 (empty when NULL), its terminator.
int vfs_do_request(vfs_fs_request request, thread_num sender, const char *path1, const char *path2, void *buffer)
{
	thread_num handler;
	size_t len1, len2;
	char *paths;
	char mp[64];
	size_t idx;
	u32 code;

	// (a request that can't be sent fails: 0, as a driver's failure does; svn returned 1)
	if ((path1 && path1[0] != ':') || (path2 && path2[0] != ':') || (!path1))
	{
		return 0;
	}

	// the mount point's name, up to the second ':' (and no longer than mp holds)
	for (idx = 1; path1[idx] != '\0' && path1[idx] != ':'; idx++)
	{
		if (idx - 1 >= sizeof(mp) - 1)
		{
			return 0;
		}
		mp[idx - 1] = path1[idx];
	}
	mp[idx - 1] = '\0';
	if (path1[idx] != ':')
	{
		return 0;	// (no end to the mount point)
	}
	// the driver gets the rest of the path, after the mount point
	path1 = &path1[idx + 1];

	if (path2 == NULL)
		path2 = "";
	len1 = strlen(path1);
	len2 = strlen(path2);

	// the mount point names a drive: its file system handles the request
	handler = get_fs(get_mp_driver(mp, sender));
	if (handler.pid != INVALID_PID)
	{
		request.handler = handler;
		get_thread_name(handler, mp, sizeof(mp));
		dprintf("Request handler: %s (0x%X:0x%X)\n", mp, (unsigned)handler.pid, (unsigned)handler.tid);
		// (a block of its own, to share: svn r538)
		paths = virt_alloc(len1 + len2 + 2);
		if (paths == NULL)
			return 0;
		memcpy(paths, path1, len1 + 1);
		memcpy(&paths[len1 + 1], path2, len2 + 1);
		send_ipc(handler, CODE_vfs_request, &request, sizeof(request), buffer, request.length);
		send_ipc(handler, CODE_vfs_request_paths, NULL, 0, paths, len1 + len2 + 2);
		virt_free(paths, len1 + len2 + 2);
		// the driver's answer (non-zero when it worked), with any data
		receive_ipc_from(handler, &code, NULL, 0, buffer, request.length);
		dprintf("vfs_do_request done\n");
	}
	else
	{
		dprintf("Bad mountpoint driver!\n");
		code = 0;
	}
	return code;
}

int vfs_mkdir(const char *path, thread_num sender)
{
	vfs_fs_request request;
	request.type = MKDIR;
	request.offset = 0;
	request.length = 0;
	return vfs_do_request(request, sender, path, NULL, NULL);
}

int vfs_delete(const char *path, thread_num sender)
{
	vfs_fs_request request;
	request.type = DELETE;
	request.offset = 0;
	request.length = 0;
	return vfs_do_request(request, sender, path, NULL, NULL);
}

int vfs_write(const char *path, thread_num sender, void *data, int offset, int length)
{
	vfs_fs_request request;
	request.type = WRITE;
	request.offset = offset;
	request.length = length;
	return vfs_do_request(request, sender, path, NULL, data);
}

int vfs_read(const char *path, thread_num sender, void *data, int offset, int length)
{
	vfs_fs_request request;
	request.type = READ;
	request.offset = offset;
	request.length = length;
	return vfs_do_request(request, sender, path, NULL, data);
}

int vfs_rename(const char *path, thread_num sender, const char *newpath)
{
	vfs_fs_request request;
	request.type = RENAME;
	request.offset = 0;
	request.length = 0;
	return vfs_do_request(request, sender, path, newpath, NULL);
}

int vfs_list(const char *path, thread_num sender, char *listing, int maxlength)
{
	vfs_fs_request request;
	request.type = LIST;
	request.offset = 0;
	request.length = maxlength;
	return vfs_do_request(request, sender, path, NULL, listing);
}

