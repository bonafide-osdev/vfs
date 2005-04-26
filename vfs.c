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
	(void)files;	// (not used yet)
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
// [1] the directory (from its first slash to its last), [2] the file name.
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
	i++;	// (the directory starts at the slash after the mount point)
	while(path[j] != '/') j--;	// (there is one, at i)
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
	vfs_object object;
	user_mp_t *MP;
	thread_num fs_handler;

	if(size < sizeof(vfs_file_open) || vfo->name_length >= size - sizeof(vfs_file_open)){
		// (the name must fit in the buffer)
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
	fs_handler = getfs(find_ipc_name(MP->dname),MP->device);
	if(fs_handler.pid == INVALID_PID || fs_handler.tid == INVALID_TID){
		open_failed(sender,VFS_err_not_mounted,path,MP);
		return;
	}
	free(MP);
	free_path(path);
	// (nothing is kept about the file yet)
	object.vfs_id = get_file_id();
	object.data = NULL;
	object.data_offset = 0;
	object.data_length = 0;
	object.mode = vfo->mode;
	send_ipc(sender,VFS_file_open,&object,sizeof(vfs_object),NULL,0);
}
