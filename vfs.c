#include "os.h"
#include "diag.h"
#include "locks.h"
#include "vfs.h"
#include "vfs/vfs.h"
#include "malloc.h"
#include "string.h"
#include "auth.h"
#include "devices.h"


static u32 *file_id_bitmap; // indicates which file id's are valid and which arent
static u32 bitmap_length; // how many rows there are in the bitmap (so we dont over run it)
static struct internal_file **files; // all the files structures
static u32 files_count; // how many file structs are there ?

void setup_files(void){
	u32 i;
	file_id_bitmap = malloc(sizeof(u32) * 256); // 8192 file id's (auto-expanding)
	if(file_id_bitmap == NULL){
		bitmap_length = 0;	// (every id is out of range; get_file_id tries to grow it)
		files = NULL;
		return;
	}
	for(i = 0; i < 256; i++){ // clean the bitmap (incase we got pre-used memory)
		file_id_bitmap[i] = 0x0;
	}
	bitmap_length = 256;
	files = NULL; // no files are currently open
	files_count = 0; // no files in list
}

// A new file structure, kept in files (NULL when there is no room)
struct internal_file *new_int_file(void){
	struct internal_file **grown = realloc(files, sizeof(struct internal_file *) * (files_count + 1));
	if(grown == NULL){
		return NULL;
	}
	files = grown;
	struct internal_file *file = malloc(sizeof(struct internal_file));
	if(file == NULL){
		return NULL;
	}
	files[files_count++] = file;
	return file;
}
// The open file with VFS id id (NULL when there is none)
struct internal_file *find_file(u32 id){
	u32 i=0;
	while(i < files_count && files[i]->vfs_id != id) i++;
	if(i < files_count)
		return files[i];
	return NULL;
}


// Forgets the open file with VFS id id (and frees the structure and its id)
static void remove_file(u32 id){
	u32 i=0;
	while(i < files_count && files[i]->vfs_id != id) i++;
	if(i < files_count){
		free_file_id(id);
		free(files[i]);
		files[i] = files[files_count-1]; // (the last file takes its place)
		files_count--;
		// (the list keeps its size: it grows again on the next open)
	}
}

// A free file id, now marked used (INVALID_FILE_ID when there is no room)
u32 get_file_id(void){
	u32 i=0;
	u32 t=0;
	while(i < bitmap_length && file_id_bitmap[i] == 0xFFFFFFFF){
		i++;
	}
	if(i < bitmap_length){
		while(file_id_bitmap[i] & (1u << t)){
			t++;
		}
	}else{
		// need to expanding the file_id_bitmap
		u32 *grown = realloc(file_id_bitmap, sizeof(u32) * (bitmap_length + 32)); // add another 1024 file id's
		if(grown == NULL){
			return INVALID_FILE_ID;
		}
		file_id_bitmap = grown;
		for(u32 j = bitmap_length; j < bitmap_length + 32; j++){
			file_id_bitmap[j] = 0x0;	// (the new rows are free)
		}
		i = bitmap_length;
		bitmap_length += 32;
		t = 0;
	}
	file_id_bitmap[i] |= (1u << t); // mark the id as used
	return ((i * 32) + t); // return the file id
}

bool check_file_id(u32 file_id){
	u32 i = file_id / 32;
	u32 t = file_id % 32;
	if(i >=  bitmap_length){
		return false;
	}else if(file_id_bitmap[i] & (1u << t)){
		return true;
	}else{
		return false;
	}
}

void free_file_id(u32 file_id){
	u32 i = file_id / 32;
	u32 t = file_id % 32;
	if(i >= bitmap_length) // dont free file_id's out side of range
		return;
	file_id_bitmap[i] = file_id_bitmap[i] & ~(1u << t); // we could auto-strink this maybe , but not sure how to do it fast yet
}

// Frees what seperate_path gave
static void free_path(char **path){
	for(int i = 0; i < 3; i++){
		free(path[i]);
	}
	free(path);
}

// Splits a path, :mp:/dir/file, into its parts: [0] the mount point's name,
// [1] the directory (after its first slash, to its last), [2] the file name.
// NULL when it isn't such a path.
static char **seperate_path(const char *path){
	char **out;
	size_t i=1;
	size_t l = strlen(path);
	size_t j = l;
	if(path[0] != ':'){ // not a valid MP
		return NULL;
	}
	while(path[i] != '\0' && path[i] != ':') i++;
	if(path[i] == '\0' || path[i+1] != '/'){
		return NULL;
	}
	out = malloc(sizeof(char *)*3);
	if(out == NULL){
		return NULL;
	}
	size_t mp_end = i;	// (the second colon)
	i+=2;	// (the directory starts after the slash after the mount point)
	while(path[j] != '/') j--;	// (there is one, at i - 1)
	j++;
	out[0] = malloc(mp_end);	// (the name between the colons, and a terminator)
	out[1] = malloc((j-i)+1);
	out[2] = malloc((l-j)+1);
	if(out[0] == NULL || out[1] == NULL || out[2] == NULL){
		free_path(out);
		return NULL;
	}
	memcpy(out[0],&path[1],mp_end-1);
	out[0][mp_end-1] = '\0';
	memcpy(out[2],&path[j],l-j);
	out[2][l-j] = '\0';
	memcpy(out[1],&path[i],j-i);
	out[1][j-i] = '\0';
	return out;
}

// Answers an open that failed with code, freeing what it had
static void open_failed(thread_num sender, u32 code, char **path, user_mp_t *MP){
	free(MP);
	free_path(path);
	send_ipc(sender,code,NULL,0,NULL,0);
}

void open_file(vfs_file_open *vfo, thread_num sender, size_t size){
	char **path;
	char *temp_path;
	struct internal_file *file;
	user_mp_t *MP;
	thread_num fs_handler;

	if(size < sizeof(vfs_file_open) || vfo->name_length == 0 || vfo->name_length >= size - sizeof(vfs_file_open)){
		// bounds checking (the name must fit in the buffer)
		send_ipc(sender,VFS_err_invalid_path,NULL,0,NULL,0);
		return;
	}
	vfo->filename[vfo->name_length] = '\0';
	if((path=seperate_path(vfo->filename)) == NULL){
		send_ipc(sender,VFS_err_invalid_path,NULL,0,NULL,0);
		return;
	}
	MP = get_mp(path[0],sender);
	if(MP == NULL || MP->valid != true){
		open_failed(sender,VFS_err_invalid_mp,path,MP);
		return;
	}
	if((vfo->mode & 2) && !(MP->permissions & 2)){ // cannot write (although they want to)
		open_failed(sender,VFS_err_no_write,path,MP);
		return;
	}
	if((vfo->mode & 1) && !(MP->permissions & 1)){ // cannot read (although they want to)
		open_failed(sender,VFS_err_no_read,path,MP);
		return;
	}
	MP->dname[sizeof(MP->dname) - 1] = '\0';
	thread_num driver = find_ipc_name(MP->dname);
	fs_handler = getfs(driver,MP->device); // find the fs's thread_num
	u32 fs_id = getfs_id(driver,MP->device); // find the fs's id for this device
	if(fs_handler.pid == INVALID_PID || fs_handler.tid == INVALID_TID || fs_id == NO_FS_ID){ // else they probably havent been detected yet
		dprintf("error with %u on '%s' or its fs_handler\n",(unsigned)MP->device,MP->dname);
		open_failed(sender,VFS_err_not_mounted,path,MP);
		return;
	}
	// the path on the device: the mount point's path, then the directory and file
	MP->path[sizeof(MP->path) - 1] = '\0';
	size_t mp_path_length = strlen(MP->path);
	bool need_slash = mp_path_length == 0 || MP->path[mp_path_length - 1] != '/';
	size_t temp_length = mp_path_length + (need_slash ? 1 : 0) + strlen(path[1]) + strlen(path[2]);
	temp_path = malloc(temp_length + 1);
	file = new_int_file();
	thread_num *owners = malloc(sizeof(thread_num));
	vfs_fs_file_request *pending = malloc(sizeof(vfs_fs_file_request));
	if(temp_path == NULL || file == NULL || owners == NULL || pending == NULL){
		free(temp_path);
		free(owners);
		free(pending);
		if(file != NULL){
			files_count--;	// (it was the last added)
			free(file);
		}
		open_failed(sender,VFS_err_no_file,path,MP);
		return;
	}
	strcpy(temp_path,MP->path);
	if(need_slash){
		strcat(temp_path,"/");
	}
	strcat(temp_path,path[1]);
	strcat(temp_path,path[2]);

	file->MP = MP;
	file->owners = owners;
	file->owners[0] = sender;
	file->fs_handler = fs_handler; // who handles this file ?
	file->fs_dev_id = fs_id; // what id has the fs assigned to this device ?
	file->mimetype = vfo->mimetype;
	file->pending = pending;
	file->path = path[1];	// (the file keeps these two)
	file->file = path[2];
	free(path[0]);
	free(path);
	file->data = NULL;
	file->data_start = 0;
	file->data_length = 0;
	file->fs_id = 0;
	file->vfs_id = get_file_id();
	file->mode = vfo->mode;	
	file->owners_c = 1;
	file->operations_c = 1;

	// (the file system is asked to open it; the opener is answered when it has)
	file->pending[0].type = OPEN;
	file->pending[0].fs_id = 0; // none assigned yet
	file->pending[0].fs_dev_id = file->fs_dev_id;
	file->pending[0].vfs_id = file->vfs_id;
	file->pending[0].offset = 0;
	file->pending[0].mimetype = file->mimetype;
	file->pending[0].length = temp_length;
	file->pending[0].mode = file->mode;
	send_ipc(file->fs_handler,VFS_dev_file_op,&file->pending[0],sizeof(vfs_fs_file_request),NULL,0);
	send_ipc(file->fs_handler,VFS_dev_file_op,temp_path,temp_length+1,NULL,0);
	free(temp_path);
}

// Asks the file system for part of an open file (the owner is answered when it has)
void read_file(vfs_file_read *vfr,thread_num sender){
	struct internal_file *file = find_file(vfr->vfs_id);
	if(!check_file_id(vfr->vfs_id) || file == NULL){
		send_ipc(sender,VFS_err_invalid_file_handler,NULL,0,NULL,0);
		return;
	}
	if(file->owners[0].pid != sender.pid){
		// dont own this file
		send_ipc(sender,VFS_err_invalid_file_handler,NULL,0,NULL,0);
		return;
	}
	if(vfr->data_length > VIRT_SIZE * 4096){
		// the answer wouldn't fit in the buffer the FS's data comes to
		send_ipc(sender,VFS_err_file_data_oor,NULL,0,NULL,0);
		return;
	}
	vfs_fs_file_request *pending = realloc(file->pending,sizeof(vfs_fs_file_request) * (file->operations_c + 1));
	if(pending == NULL){
		send_ipc(sender,VFS_err_no_file,NULL,0,NULL,0);
		return;
	}
	file->pending = pending;
	vfs_fs_file_request *request = &file->pending[file->operations_c];
	request->type = READ;
	request->fs_id = file->fs_id;
	request->fs_dev_id = file->fs_dev_id; // FS assigned id (for the device)
	request->vfs_id = file->vfs_id;
	request->mimetype = file->mimetype;
	request->mode = file->mode;
	request->length = vfr->data_length; // how much data (at most VIRT_SIZE pages)
	request->offset = vfr->data_offset;
	send_ipc(file->fs_handler,VFS_dev_file_op,request,sizeof(vfs_fs_file_request),NULL,0);
	file->operations_c++;
}

// Asks the file system for an open file's size (the owner is answered when it
// has)
void size_file(vfs_file_size *v_f_s, thread_num sender){
	struct internal_file *file = find_file(v_f_s->vfs_id);
	if(!check_file_id(v_f_s->vfs_id) || file == NULL){ // is the file even valid
		send_ipc(sender,VFS_err_invalid_file_handler,NULL,0,NULL,0); // cant deal with this
		return;
	}
	if(file->owners[0].pid != sender.pid){
		// dont own this file
		send_ipc(sender,VFS_err_invalid_file_handler,NULL,0,NULL,0);
		return;
	}
	vfs_fs_file_request *pending = realloc(file->pending,sizeof(vfs_fs_file_request) * (file->operations_c + 1)); // create new request for this file
	if(pending == NULL){
		send_ipc(sender,VFS_err_no_file,NULL,0,NULL,0);
		return;
	}
	file->pending = pending;
	vfs_fs_file_request *request = &file->pending[file->operations_c];
	request->type = GETFILESZ; // size request
	request->fs_id = file->fs_id; // FS assigned id
	request->fs_dev_id = file->fs_dev_id; // FS assigned id (for the device)
	request->vfs_id = file->vfs_id; // our id
	request->mimetype = file->mimetype;
	request->mode = file->mode;
	request->length = 0;
	request->offset = 0;
	send_ipc(file->fs_handler,VFS_dev_file_op,request,sizeof(vfs_fs_file_request),NULL,0); // send the request
	file->operations_c++;
}

// A file system answering a request (maybe)
void file_op(vfs_fs_file_request* ffr,thread_num sender,void *virt_buff){ // FS finished a request (maybe)
	struct internal_file *file = find_file(ffr->vfs_id);
	if(!check_file_id(ffr->vfs_id) || file == NULL){
		return; // invalid vfs_id (nothing to answer)
	}
	if(file->fs_handler.pid != sender.pid){
		return; // wrong FS
	}
	if(ffr->fs_id == 0){
		send_ipc(file->owners[0],(u32)ffr->length,NULL,0,NULL,0); // problem with file (the error is in length)
		if(ffr->type == OPEN){
			// error opening file (cleanup the file)
			free(file->pending); // nothing else will be running if it was a pending OPEN
			free(file->MP);
			free(file->path);
			free(file->file);
			free(file->owners);
			remove_file(file->vfs_id);
		}
		return;
	}
	switch (ffr->type){
		case OPEN:;
			vfs_object vo;
			file->fs_id = ffr->fs_id;
			vo.vfs_id = file->vfs_id;
			vo.data = NULL;
			vo.data_offset = 0;
			vo.data_length = 0;
			vo.mode = ffr->mode;
			send_ipc(file->owners[0],VFS_file_open,&vo,sizeof(vfs_object),NULL,0);
			free(file->pending); // nothing else will be running if it was a pending OPEN
			file->pending = NULL;
			file->operations_c = 0;
			break;
		case READ:; // may not work correctly (some functions are pre-alpha)
			// hopefully this was the only operation on this file
			u64 length = ffr->length < file->pending[0].length ? ffr->length : file->pending[0].length;
			if(file->data != NULL){
				virt_free(file->data,(size_t)file->data_length);
				file->data = NULL;
				file->data_length = 0;
			}
			if(length != 0){
				// the FS's data is in virt_buff: map it into the file's buffer
				file->data = virt_alloc((size_t)length);
				if(file->data == NULL || virt_copy((pointer)virt_buff, (pointer)file->data, (size_t)length) != 0){
					if(file->data != NULL){
						virt_free(file->data,(size_t)length);
						file->data = NULL;
					}
					send_ipc(file->owners[0],VFS_err_file_data_oor,NULL,0,NULL,0);
					free(file->pending);
					file->pending = NULL;
					file->operations_c = 0;
					break;
				}
			}
			file->data_length = length; // new length
			file->data_start = file->pending[0].offset; // new start point
			vfs_file_read vfr;
			vfr.vfs_id = file->vfs_id;
			vfr.data_length = file->data_length;
			vfr.data_offset = file->data_start;
			send_ipc(file->owners[0],VFS_file_read,&vfr,sizeof(vfs_file_read),file->data,(size_t)file->data_length);
			free(file->pending); // assuming only operation running on file
			file->pending = NULL;
			file->operations_c = 0;
			break;
		case GETFILESZ:; // (the size is in length)
			vfs_file_size v_f_s;
			v_f_s.file_size = ffr->length;
			v_f_s.vfs_id = file->vfs_id;
			send_ipc(file->owners[0],VFS_file_size,&v_f_s,sizeof(vfs_file_size),NULL,0);
			free(file->pending); // assuming only operation running on file
			file->pending = NULL;
			file->operations_c = 0;
			break;
		default:
			break;
	}
}
