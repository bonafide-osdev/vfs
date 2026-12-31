//              ---- file.c ----
// this source code (making up part of the VFS engine)
// is copyright 2026 Scott Parlane
// SPDX-License-Identifier: GPL-3.0-only

// Programs' files. Each request goes to the driver of the file system that it's on

#include "stdlib.h"
#include "string.h"
#include "sys/os.h"

#include "vfs.h"

// What a driver's been asked. First it's whether what's before each ".." is a link
typedef enum { step_path, step_new_path, step_do } file_step;

struct file_request {
	struct file_request *next;
	cap_id program; // who asked
	u32 uid; // and what they call it
	file_system *sent; // who's been asked (NULL: it's still waiting)
	file_step step;
	whole_path path;
	whole_path new_path; // (VFS_FILE_RENAME)
	u32 links; // how many there have been
	size_t part; // how much of path (or new_path) the driver's been asked about
	size_t size; // how big ask is, with its data
	vfs_file_ask ask; // (path and disk are for the driver)
};

#define LINKS_MAX 8
#define ANSWERED 0 // (instead of a vfs_file_status)
#define ASKED 0xFFFF

static struct file_request *files = NULL; // (the oldest is first)

static void send_answer(const struct file_request *f, vfs_file_answer *a, size_t size){
	a->header = (vfs_packet){ f->ask.header.type, size - sizeof(vfs_packet) };
	const vfs_user *user = client_user(f->program, f->ask.user);
	a->uid = f->uid;
	a->user = (user != NULL) ? user->uid : 0;
	if(!ipc_reply(f->program, a, size, NULL, 0)){
		debug_print("couldn't answer a program\n");
	}
}

static void answer(const struct file_request *f, u32 status){
	vfs_file_answer r = { .status = status };
	send_answer(f, &r, sizeof(r));
}

// (VFS_FILE_PATH) Say where it is
static u32 answer_path(struct file_request *f, u32 status, u64 size){
	static union {
		vfs_file_answer answer;
		char data[sizeof(vfs_file_answer) + VFS_PATH_MAX];
	} r;
	char *text = f->path.text;
	size_t length = strlen(text);
	if(length > 1 && text[length - 1] == '/'){
		text[--length] = '\0';
	}
	if(length + 1 > f->ask.count || length + 1 > VFS_PATH_MAX){
		return vfs_file_long_path;
	}
	r.answer = (vfs_file_answer){ .status = status, .size = size, .count = length + 1 };
	memcpy(r.answer.data, text, length + 1);
	send_answer(f, &r.answer, sizeof(r.answer) + length + 1);
	return ANSWERED;
}

// (VFS_FILE_ITSELF) "/" isn't on any file system
static u32 answer_itself(const struct file_request *f){
	static union {
		vfs_file_answer answer;
		char data[sizeof(vfs_file_answer) + sizeof(vfs_file_entry)];
	} r;
	const vfs_file_entry e = { .directory = VFS_ENTRY_DIRECTORY };
	const size_t length = (f->ask.offset == 0 && f->ask.count >= sizeof(e)) ? sizeof(e) : 0;
	r.answer = (vfs_file_answer){ .status = vfs_file_ok, .count = length };
	memcpy(r.answer.data, &e, length);
	send_answer(f, &r.answer, sizeof(r.answer) + length);
	return ANSWERED;
}

static void forget(struct file_request *f){
	struct file_request **p = &files;
	while(*p != f){
		p = &(*p)->next;
	}
	*p = f->next;
	free(f);
}

static bool is_busy(const file_system *fs){
	for(const struct file_request *f = files; f != NULL; f = f->next){
		if(f->sent == fs){
			return true;
		}
	}
	return false;
}

// (reading none of something says what it is)
static bool ask_driver(file_system *fs, struct file_request *f){
	static u32 last_uid = 0;
	const vfs_user *user = client_user(f->program, f->ask.user);
	if(user == NULL){
		return false;
	}
	f->ask.uid = ++last_uid;
	f->ask.user = user->uid; // (whatever the program said)
	if(f->step == step_do && f->ask.header.type != VFS_FILE_PATH){
		return fs_send(fs, &f->ask, f->size, (cap_id){ 0 });
	}
	vfs_file_ask what = {
		.header = { VFS_FILE_READ, sizeof(what) - sizeof(vfs_packet) },
		.uid = f->ask.uid,
		.disk = f->ask.disk,
		.user = f->ask.user,
	};
	memcpy(what.path, f->ask.path, sizeof(what.path));
	return fs_send(fs, &what, sizeof(what), (cap_id){ 0 });
}

// Ask the drivers that aren't doing anything. (They only have one each, as the answers to
// two might not fit in what can wait for us)
static void send_requests(void){
	for(struct file_request *f = files, *next; f != NULL; f = next){
		next = f->next;
		if(f->sent != NULL){
			continue;
		}
		const storage_device *sd = disk_find(f->ask.disk);
		if(sd == NULL || sd->fs == NULL){
			answer(f, vfs_file_not_found);
			forget(f);
		}else if(!is_busy(sd->fs)){
			if(ask_driver(sd->fs, f)){
				f->sent = sd->fs;
			}else{
				answer(f, vfs_file_error);
				forget(f);
			}
		}
	}
}

// What's wrong with doing this to "/", or to a mount point itself (which always stays)
static u32 top_status(const vfs_file_ask *vfa, bool writable){
	if(vfa->header.type == VFS_FILE_WRITE && (vfa->flags & VFS_FILE_TIME)){
		return writable ? vfs_file_ok : vfs_file_read_only; // (nobody sees when it was, so there's nothing to do)
	}
	const bool new = (vfa->header.type == VFS_FILE_WRITE && (vfa->flags & VFS_FILE_NEW));
	return new ? vfs_file_exists : vfs_file_is_directory;
}

// Which file system is it on, and what does that call it ?
static u32 find_place(const vfs_user *user, const char *path, mount_place *place){
	if(mount_find(user, path, place)){
		return vfs_file_ok;
	}
	return (strlen(path) >= VFS_PATH_MAX) ? vfs_file_long_path : vfs_file_not_found;
}

// Find out about this much of a path
static u32 ask_about(struct file_request *f, const vfs_user *user, file_step step, size_t part){
	const whole_path *path = (step == step_new_path) ? &f->new_path : &f->path;
	char text[WHOLE_PATH_MAX];
	mount_place place;
	memcpy(text, path->text, part);
	text[part] = '\0';
	const u32 status = find_place(user, text, &place);
	if(status != vfs_file_ok){
		return status;
	}
	f->step = step;
	f->part = part;
	f->ask.disk = place.sd->id;
	strcpy(f->ask.path, place.path);
	return ASKED;
}

// (VFS_FILE_RENAME) The driver needs its own name for the new path too. (There's room for it)
static u32 set_new_path(const vfs_user *user, struct file_request *f, const storage_device *sd){
	mount_place place;
	if(mount_is_root(f->new_path.text)){
		return vfs_file_bad_name;
	}
	const u32 status = find_place(user, f->new_path.text, &place);
	if(status != vfs_file_ok){
		return status;
	}
	if(place.sd != sd){
		return vfs_file_other_disk;
	}
	if(place.top){
		return vfs_file_exists;
	}
	if(!place.writable){
		return vfs_file_read_only;
	}
	strcpy(f->ask.data, place.path);
	f->ask.count = strlen(place.path) + 1;
	f->size = sizeof(vfs_file_ask) + f->ask.count;
	f->ask.header.data_length = f->size - sizeof(vfs_packet);
	return vfs_file_ok;
}

// Find out the next thing that we need to know, or if that's all, do what's been asked. Returns ASKED (a driver will
// say), ANSWERED, or what to answer
static u32 go_on(struct file_request *f){
	const vfs_user *user = client_user(f->program, f->ask.user);
	const u32 type = f->ask.header.type;
	const bool writing = (type == VFS_FILE_WRITE), renames = writing && (f->ask.flags & VFS_FILE_RENAME);
	if(user == NULL){
		return vfs_file_error;
	}
	size_t part = path_go_up(&f->path);
	if(part != 0){
		return ask_about(f, user, step_path, part);
	}
	if(mount_is_root(f->path.text)){
		if(type == VFS_FILE_LIST && (f->ask.flags & VFS_FILE_ITSELF)){
			return answer_itself(f);
		}
		if(type == VFS_FILE_LIST){
			f->ask.uid = f->uid;
			mounts_list(f->program, user, &f->ask);
			return ANSWERED;
		}
		return (type == VFS_FILE_PATH) ? answer_path(f, vfs_file_is_directory, 0) : top_status(&f->ask, false);
	}
	mount_place place;
	const u32 found = find_place(user, f->path.text, &place);
	if(found != vfs_file_ok){
		return found;
	}
	if(place.top && type == VFS_FILE_PATH){
		return answer_path(f, vfs_file_is_directory, 0);
	}
	if(writing && place.top && !(f->ask.flags & (VFS_FILE_MODE | VFS_FILE_OWNER | VFS_FILE_SHARES))){
		return top_status(&f->ask, place.writable);
	}
	if(writing && !place.writable){
		return vfs_file_read_only;
	}
	if(renames){
		part = path_go_up(&f->new_path);
		part = (part != 0) ? part : path_parent(&f->new_path);
		if(part != 0){
			return ask_about(f, user, step_new_path, part);
		}
		const u32 status = set_new_path(user, f, place.sd);
		if(status != vfs_file_ok){
			return status;
		}
	}
	return ask_about(f, user, step_do, strlen(f->path.text));
}

// (whatever go_on said, or something else that's wrong)
static void finish(struct file_request *f, u32 status){
	if(status != ASKED){
		if(status != ANSWERED){
			answer(f, status);
		}
		forget(f);
	}
	send_requests();
}

// Is what a program says about it all right ?
static bool set_paths(struct file_request *f, const vfs_file_ask *vfa){
	const bool writing = (vfa->header.type == VFS_FILE_WRITE);
	if(writing && (vfa->flags & VFS_FILE_RENAME)){
		if(vfa->count == 0 || vfa->count > VFS_PATH_MAX || vfa->data[vfa->count - 1] != '\0' || !path_set(&f->new_path, vfa->data)){
			return false;
		}
	}
	if(writing && (vfa->flags & VFS_FILE_LINK)){
		return vfa->count > 0 && vfa->count < VFS_PATH_MAX && memchr(vfa->data, '\0', vfa->count) == NULL
			&& (vfa->flags & VFS_FILE_NEW) && !(vfa->flags & (VFS_FILE_RENAME | VFS_FILE_DIRECTORY | VFS_FILE_DELETE));
	}
	return true;
}

void file_ask(cap_id from, const vfs_file_ask *vfa, size_t size){
	const size_t data = size - sizeof(vfs_file_ask);
	struct file_request *f = malloc(sizeof(struct file_request) + ((data > VFS_PATH_MAX) ? data : VFS_PATH_MAX));
	if(f == NULL){
		debug_print("no memory for a file\n");
		return;
	}
	*f = (struct file_request){ .program = from, .uid = vfa->uid, .size = size };
	memcpy(&f->ask, vfa, size);
	f->ask.path[VFS_PATH_MAX - 1] = '\0';
	struct file_request **last = &files;
	while(*last != NULL){
		last = &(*last)->next;
	}
	*last = f;
	u32 status = vfs_file_error;
	if(vfa->count <= VFS_FILE_READ_MAX){
		status = !path_set(&f->path, f->ask.path) ? vfs_file_not_found : !set_paths(f, vfa) ? vfs_file_bad_name : go_on(f);
	}
	finish(f, status);
}

// The driver got to a link. (Its paths can start with more than ours, or less, but they end the same)
static u32 follow(struct file_request *f, const vfs_file_answer *a){
	const size_t length = strlen(f->ask.path);
	if(a->size > length || ++f->links > LINKS_MAX){
		return (a->size > length) ? vfs_file_error : vfs_file_many_links;
	}
	const size_t after = length - a->size;
	if(after > f->part){
		return vfs_file_error;
	}
	const u32 status = path_follow((f->step == step_new_path) ? &f->new_path : &f->path, f->part - after, a->data, a->count);
	return (status == vfs_file_ok) ? go_on(f) : status;
}

void file_answered(cap_id driver, vfs_file_answer *a, size_t size){
	struct file_request *f = files;
	while(f != NULL && (f->sent == NULL || f->ask.uid != a->uid || f->sent->driver.id != driver.id)){
		f = f->next;
	}
	if(f == NULL){
		return; // (whoever asked has gone)
	}
	f->sent = NULL;
	const bool wanted = (f->ask.flags & VFS_FILE_NO_FOLLOW) && f->step == step_do && a->size == strlen(f->ask.path)
		&& f->ask.header.type != VFS_FILE_WRITE;
	const bool about = (f->step != step_do || f->ask.header.type == VFS_FILE_PATH); // (see ask_driver)
	if(a->status != vfs_file_link && f->ask.header.type == VFS_FILE_WRITE && (f->ask.flags & VFS_FILE_RENAME)){
		a->count = 0; // (it's how long the new path is on the disk, which isn't what the program gave us)
	}
	u32 status;
	if(a->status == vfs_file_link && !wanted){
		status = follow(f, a);
	}else if(!about){
		if(a->count > f->ask.count){
			status = vfs_file_error; // (a link that's longer than what there's room for)
		}else{
			send_answer(f, a, size);
			status = ANSWERED;
		}
	}else if(f->step == step_do){
		const bool there = (a->status == vfs_file_ok || a->status == vfs_file_is_directory || a->status == vfs_file_link);
		status = there ? answer_path(f, a->status, (a->status == vfs_file_link) ? a->count : a->size) : a->status;
	}else if(a->status == vfs_file_is_directory){
		((f->step == step_new_path) ? &f->new_path : &f->path)->checked = f->part;
		status = go_on(f);
	}else{
		status = (a->status == vfs_file_ok) ? vfs_file_not_directory : a->status;
	}
	finish(f, status);
}

void file_program_gone(cap_id program){
	for(struct file_request *f = files, *next; f != NULL; f = next){
		next = f->next;
		if(f->program.id == program.id){
			forget(f); // (the driver could still answer: that's ignored)
		}
	}
	send_requests();
}

void file_fs_gone(const file_system *fs){
	for(struct file_request *f = files, *next; f != NULL; f = next){
		next = f->next;
		if(f->sent == fs){
			answer(f, vfs_file_error);
			forget(f);
		}
	}
}
