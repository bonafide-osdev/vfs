#include "os.h"
#include "diag.h"
#include "locks.h"
#include "vfs.h"
#include "vfs/vfs.h"
#include "malloc.h"
#include "string.h"
#include "extras.h"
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
