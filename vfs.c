#include "os.h"
#include "diag.h"
#include "locks.h"
#include "vfs.h"
#include "uvfs.h"
#include "malloc.h"
#include "string.h"
#include "extras.h"

// Passes a request on to a file system (only ext2 so far; nothing waits for an answer yet).
// The paths follow as one shared block: path1, its terminator, path2 (empty when NULL), its terminator.
int vfs_do_request(vfs_fs_request request, const char *path1, const char *path2, void *buffer)
{
	thread_num handler;
	size_t len1, len2;
	char *paths;

	if (path2 == NULL)
		path2 = "";
	len1 = strlen(path1);
	len2 = strlen(path2);

	handler = find_ipc_name("FS-EXT2");
	if (handler.pid != INVALID_PID)
	{
		paths = malloc(len1 + len2 + 2);
		if (paths == NULL)
			return -1;
		memcpy(paths, path1, len1 + 1);
		memcpy(&paths[len1 + 1], path2, len2 + 1);
		send_ipc(handler, CODE_vfs_request, &request, sizeof(request), buffer, request.length);
		send_ipc(handler, CODE_vfs_request_paths, NULL, 0, paths, len1 + len2 + 2);
		free(paths);
	}
	return 0;
}

int vfs_mkdir(const char *path)
{
	vfs_fs_request request;
	request.type = MKDIR;
	request.offset = 0;
	request.length = 0;
	return vfs_do_request(request, path, NULL, NULL);
}

int vfs_delete(const char *path)
{
	vfs_fs_request request;
	request.type = DELETE;
	request.offset = 0;
	request.length = 0;
	return vfs_do_request(request, path, NULL, NULL);
}

int vfs_write(const char *path, void *data, int offset, int length)
{
	vfs_fs_request request;
	request.type = WRITE;
	request.offset = offset;
	request.length = length;
	return vfs_do_request(request, path, NULL, data);
}

int vfs_read(const char *path, void *data, int offset, int length)
{
	vfs_fs_request request;
	request.type = READ;
	request.offset = offset;
	request.length = length;
	return vfs_do_request(request, path, NULL, data);
}

int vfs_rename(const char *path, const char *newpath)
{
	vfs_fs_request request;
	request.type = RENAME;
	request.offset = 0;
	request.length = 0;
	return vfs_do_request(request, path, newpath, NULL);
}

int vfs_list(const char *path, char *listing, int maxlength)
{
	vfs_fs_request request;
	request.type = LIST;
	request.offset = 0;
	request.length = maxlength;
	return vfs_do_request(request, path, NULL, listing);
}

