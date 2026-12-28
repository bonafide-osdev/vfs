//              ---- gpt.c ----
// this source code (making up part of the VFS engine)
// is copyright 2026 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// GUID partition tables. There are two of them: one's at the start of the disk, and the other's at the end, for if
// that's damaged. Each is a header, and an array with an entry for each partition (which can be somewhere else).
// All of it is little endian, and in the disk's own blocks

#include <stddef.h>
#include "stdlib.h"
#include "string.h"

#include "vfs.h"

#define HEADER_SIZE 92 // (it can say that it's bigger, but what's after this isn't for us)
#define ENTRY_SIZE 128 // (and so can these)
#define MAX_ARRAY 0x20000 // (they're nearly always 0x4000)

typedef struct {
	char signature[8]; // "EFI PART"
	u32 revision;
	u32 size; // of this
	u32 crc; // (as if this was 0)
	u32 reserved;
	u64 here; // where this is
	u64 other; // and the other one
	u64 first_usable;
	u64 last_usable;
	u8 disk_guid[16];
	u64 array;
	u32 entry_count;
	u32 entry_size;
	u32 array_crc;
} __attribute__((packed)) gpt_header;
_Static_assert(sizeof(gpt_header) == HEADER_SIZE, "it's what the disk has");

typedef struct {
	u8 type[16]; // (all 0: it isn't used)
	u8 guid[16];
	u64 first;
	u64 last; // (it's part of it)
	u64 attributes;
	u8 name[72];
} __attribute__((packed)) gpt_entry;
_Static_assert(sizeof(gpt_entry) == ENTRY_SIZE, "it's what the disk has");

struct gpt_s {
	bool second; // is this the one at the end ?
	u64 at; // which block's being read
	u32 count; // and how many
	gpt_header header;
	size_t length, got; // how big the array is, and how much there is so far (0: the header's being read)
	u8 *array;
};

// Start with CRC_START, and what comes from the last one is upside down
#define CRC_START 0xFFFFFFFF
static u32 crc_add(u32 crc, const void *data, size_t length){
	const u8 *bytes = data;
	for(size_t i = 0; i < length; i++){
		crc ^= bytes[i];
		for(int bit = 0; bit < 8; bit++){
			crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320 : 0);
		}
	}
	return crc;
}

static u32 header_crc(const u8 *block, size_t size){
	static const u8 none[sizeof(u32)];
	const size_t at = offsetof(gpt_header, crc), after = at + sizeof(none);
	const u32 crc = crc_add(crc_add(CRC_START, block, at), none, sizeof(none));
	return ~crc_add(crc, block + after, size - after);
}

static bool read_blocks(storage_device *sd, u64 at, u32 count){
	sd->gpt->at = at;
	sd->gpt->count = count;
	return disk_read(sd, NULL, at, count);
}

static bool read_header(storage_device *sd){
	return read_blocks(sd, sd->gpt->second ? sd->block_count - 1 : 1, 1);
}

static bool read_array(storage_device *sd){
	const struct gpt_s *g = sd->gpt;
	const u32 most = VFS_DISK_READ_MAX / sd->block_size;
	const u64 left = (g->length - g->got + sd->block_size - 1) / sd->block_size;
	return read_blocks(sd, g->header.array + g->got / sd->block_size, (left < most) ? left : most);
}

// Is this block a header that we can use ?
static bool is_header(const storage_device *sd, const void *block){
	gpt_header h;
	memcpy(&h, block, sizeof(h));
	return memcmp(h.signature, "EFI PART", sizeof(h.signature)) == 0 && h.size >= HEADER_SIZE && h.size <= sd->block_size
		&& header_crc(block, h.size) == h.crc && h.here == sd->gpt->at && h.entry_size >= ENTRY_SIZE && h.entry_count != 0
		&& h.entry_count <= MAX_ARRAY / h.entry_size && h.array != 0 && h.array < sd->block_count;
}

static void add_partitions(const storage_device *sd){
	static const u8 unused[16];
	const struct gpt_s *g = sd->gpt;
	for(u32 i = 0; i < g->header.entry_count; i++){
		gpt_entry e;
		memcpy(&e, g->array + (size_t)i * g->header.entry_size, sizeof(e));
		if(memcmp(e.type, unused, sizeof(unused)) == 0){
			continue;
		}
		if(e.first == 0 || e.last < e.first || e.last >= sd->block_count){
			debug_print("disk %u has a partition that doesn't fit on it\n", (unsigned)sd->id);
		}else{
			disk_add_partition(sd, e.first, e.last - e.first + 1);
		}
	}
}

void gpt_forget(storage_device *sd){
	if(sd->gpt != NULL){
		free(sd->gpt->array);
		free(sd->gpt);
		sd->gpt = NULL;
	}
}

// There's nothing else to read. (Until then, the disk's forgotten if its driver ends, and found again)
static void finished(storage_device *sd){
	sd->state = disk_partitioned;
	gpt_forget(sd);
}

// What was asked for has come (NULL: it couldn't be read). false: this table's no good
static bool got_blocks(storage_device *sd, const void *data){
	struct gpt_s *g = sd->gpt;
	if(data == NULL){
		return false;
	}
	if(g->array == NULL){
		if(!is_header(sd, data)){
			return false;
		}
		memcpy(&g->header, data, sizeof(g->header));
		g->length = (size_t)g->header.entry_count * g->header.entry_size;
		g->array = malloc(g->length);
		return g->array != NULL && read_array(sd);
	}
	const size_t more = (size_t)g->count * sd->block_size, left = g->length - g->got;
	memcpy(g->array + g->got, data, (more < left) ? more : left);
	g->got += (more < left) ? more : left;
	if(g->got < g->length){
		return read_array(sd);
	}
	if(~crc_add(CRC_START, g->array, g->length) != g->header.array_crc){
		return false;
	}
	if(g->second){
		debug_print("disk %u's first partition table can't be used, so this is the other one\n", (unsigned)sd->id);
	}
	add_partitions(sd);
	finished(sd);
	return true;
}

// This one's no good: try the other one, if that wasn't it
static void try_next(storage_device *sd){
	struct gpt_s *g = sd->gpt;
	free(g->array);
	*g = (struct gpt_s){ .second = true };
	if(!read_header(sd)){
		debug_print("couldn't read disk %u's partition tables\n", (unsigned)sd->id);
		finished(sd);
	}
}

void gpt_find(storage_device *sd){
	sd->gpt = calloc(1, sizeof(*sd->gpt));
	if(sd->gpt == NULL){
		debug_print("no memory for disk %u's partitions\n", (unsigned)sd->id);
		finished(sd);
	}else if(!read_header(sd)){
		try_next(sd);
	}
}

void gpt_read_reply(storage_device *sd, const void *data){
	if(got_blocks(sd, data)){
		return;
	}
	if(sd->gpt->second){
		debug_print("both of disk %u's partition tables are damaged\n", (unsigned)sd->id);
		finished(sd);
	}else{
		try_next(sd);
	}
}
