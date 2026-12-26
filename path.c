//              ---- path.c ----
// this source code (making up part of the VFS engine)
// is copyright 2008 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// What programs call files, while we find out where they are. These are always /mount/dir/file

#include "string.h"

#include "vfs.h"

static bool is_name(const char *name, size_t length, const char *is){
	return length == strlen(is) && memcmp(name, is, length) == 0;
}

bool path_set(whole_path *p, const char *from){
	char *to = p->text;
	size_t length = 0;
	if(from[0] == ':'){
		const char *name = from + 1, *end = strchr(name, ':');
		const size_t size = (end != NULL) ? (size_t)(end - name) : 0;
		if(size == 0 || size >= VFS_PATH_MAX || (end[1] != '/' && end[1] != '\0') || memchr(name, '/', size) != NULL
		   || is_name(name, size, ".") || is_name(name, size, "..")){
			return false;
		}
		to[length++] = '/';
		memcpy(&to[length], name, size);
		length += size;
		from = end + 1;
	}else if(from[0] != '/'){
		return false;
	}
	bool slash = false;
	while(*from != '\0'){
		const size_t part = strcspn(from, "/");
		if(part > 0 && !is_name(from, part, ".")){
			if(length + 1 + part + 1 >= sizeof(p->text)){
				return false;
			}
			to[length++] = '/';
			memcpy(&to[length], from, part);
			length += part;
		}
		slash = (part == 0 || is_name(from, part, ".")); // (what ends like that is a directory)
		from += part;
		if(*from == '/'){
			slash = true;
			from++;
		}
	}
	if(length == 0 || slash){
		to[length++] = '/';
	}
	to[length] = '\0';
	return true;
}

// How long is the part of it that's the mount point ?
static size_t mount_length(const whole_path *p){
	return 1 + strcspn(p->text + 1, "/");
}

size_t path_go_up(whole_path *p){
	char *at = p->text;
	while((at = strstr(at, "/..")) != NULL){
		if(at[3] != '/' && at[3] != '\0'){
			at += 3; // (it's a name that starts like that)
			continue;
		}
		const size_t before = at - p->text;
		size_t start = 0; // where what's above that is
		if(before > mount_length(p)){
			if(before > p->checked){
				return before;
			}
			for(start = before - 1; p->text[start] != '/'; start--){}
		}
		memmove(&p->text[start], &at[3], strlen(&at[3]) + 1);
		if(p->text[0] == '\0'){
			strcpy(p->text, "/");
		}
		p->checked = (start < p->checked) ? start : p->checked;
		at = p->text;
	}
	return 0;
}

size_t path_parent(const whole_path *p){
	size_t length = strlen(p->text);
	while(length > 0 && p->text[length - 1] == '/'){
		length--;
	}
	while(length > 0 && p->text[length - 1] != '/'){
		length--;
	}
	length -= (length > 0);
	return (length <= mount_length(p) || length <= p->checked) ? 0 : length;
}

vfs_file_status path_follow(whole_path *p, size_t end, const char *to, size_t length){
	whole_path new = { .checked = 0 };
	char all[WHOLE_PATH_MAX + VFS_PATH_MAX];
	const size_t size = strlen(p->text);
	if(end <= mount_length(p) + 1 || end > size || (p->text[end] != '/' && p->text[end] != '\0') || p->text[end - 1] == '/'
	   || length == 0 || length >= VFS_PATH_MAX || memchr(to, '\0', length) != NULL){
		return vfs_file_error; // (the driver's wrong, or it's in the mount point's own path)
	}
	size_t start = 0;
	if(to[0] != '/' && to[0] != ':'){
		for(start = end; p->text[start - 1] != '/'; start--){}
		new.checked = (start - 1 < p->checked) ? start - 1 : p->checked;
	}
	memcpy(all, p->text, start);
	memcpy(&all[start], to, length);
	strcpy(&all[start + length], &p->text[end]);
	const bool whole = (to[0] != ':' || memchr(to + 1, ':', length - 1) != NULL);
	if(!whole || !path_set(&new, all)){
		return whole && start + length + size - end >= WHOLE_PATH_MAX - 2 ? vfs_file_long_path : vfs_file_not_found;
	}
	*p = new;
	return vfs_file_ok;
}
