//              ---- partition.c ----
// this source code (making up part of the VFS engine)
// is copyright 2008 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// Finding a disk's partitions, so that no driver has to. Each is a disk too (of the same
// driver's), that starts part of the way in. FS drivers aren't offered the whole one then.
// These are the PC's own partition tables: gpt.c has GUID partition tables

#include "string.h"

#include "vfs.h"

#define SECTOR 512 // (how big a table is)
#define BIG_SECTOR 4096 // some disks only have these: it's at the start of one, and counts in them
#define MAX_TABLES 64 // (a bad disk's could go round in a circle)
#define MAGIC 0xAA55

#define TYPE_NONE 0x00
#define TYPE_EXTENDED 0x05
#define TYPE_EXTENDED_LBA 0x0F
#define TYPE_CD 0xCD // what's on a CD, copied to a USB stick
#define TYPE_GPT 0xEE

typedef struct {
	u8 active; // 0x80: boot from this one (0 if not)
	u8 first_chs[3];
	u8 type;
	u8 last_chs[3];
	u32 start; // (from this table, or from the extended partition for the next table)
	u32 size;
} __attribute__((packed)) table_entry;

typedef struct {
	u8 code[446];
	table_entry entries[4];
	u16 magic;
} __attribute__((packed)) partition_table;
_Static_assert(sizeof(partition_table) == SECTOR, "it's a sector");

static bool is_extended(const table_entry *e){
	return e->type == TYPE_EXTENDED || e->type == TYPE_EXTENDED_LBA;
}

// A disk without partitions can have the magic number too, as file systems that can be booted
// from do. Then there's code (or nothing) where these would be
static bool is_table(const storage_device *sd, const partition_table *t){
	bool any = false;
	if(t->magic != MAGIC){
		return false;
	}
	for(size_t i = 0; i < 4; i++){
		const table_entry *e = &t->entries[i];
		if((e->active & 0x7F) != 0){
			return false;
		}
		if(e->type != TYPE_NONE){
			any = true;
			if(sd->table == 0 && (e->start == 0 || e->start >= sd->block_count)){
				return false;
			}
		}
	}
	return any;
}

static bool read_table(storage_device *sd, u64 where){
	sd->table = where;
	return ++sd->tables <= MAX_TABLES && disk_read(sd, NULL, where, 1);
}

static void add_partition(const storage_device *sd, const table_entry *e){
	const u64 start = sd->table + e->start;
	if(e->size == 0 || start >= sd->block_count || e->size > sd->block_count - start){
		debug_print("disk %u has a partition that doesn't fit on it\n", (unsigned)sd->id);
	}else{
		disk_add_partition(sd, start, e->size);
	}
}

// The whole disk is for an FS driver
static void no_partitions(storage_device *sd){
	sd->state = disk_ready;
	fs_all_try_disk(sd);
}

// Is one of them this type ?
static bool has_type(const partition_table *t, u8 type){
	for(size_t i = 0; i < 4; i++){
		if(t->entries[i].type == type){
			return true;
		}
	}
	return false;
}

void partitions_find(storage_device *sd){
	// (a CD can have a table that's for when it's copied to a USB stick)
	if((sd->block_size != SECTOR && sd->block_size != BIG_SECTOR) || !read_table(sd, 0)){
		no_partitions(sd);
	}
}

void partitions_read_reply(storage_device *sd, const void *data){
	const bool first = (sd->tables == 1);
	partition_table t;
	if(sd->gpt != NULL){
		gpt_read_reply(sd, data);
		return;
	}
	if(data != NULL){
		memcpy(&t, data, sizeof(t));
	}
	// (a CD's file system starts where the disk does, but its partition is after this table)
	if(data == NULL || !is_table(sd, &t) || (first && has_type(&t, TYPE_CD))){
		if(first){
			no_partitions(sd);
		}
		return;
	}
	if(first && has_type(&t, TYPE_GPT)){
		gpt_find(sd); // (this table's only so that nothing thinks that the disk is empty)
		return;
	}
	sd->state = disk_partitioned;
	const table_entry *next = NULL;
	for(size_t i = 0; i < 4; i++){
		const table_entry *e = &t.entries[i];
		if(is_extended(e)){
			next = (next == NULL) ? e : next;
		}else if(e->type != TYPE_NONE){
			add_partition(sd, e);
		}
	}
	// An extended partition has a table for each partition in it, and where the next one is
	if(next != NULL){
		if(first){
			sd->extended = next->start;
		}
		const u64 where = first ? next->start : sd->extended + next->start;
		if(!read_table(sd, where)){
			debug_print("couldn't read all of disk %u's partitions\n", (unsigned)sd->id);
		}
	}
}
