//              ---- test.c ----
// this source code (making up part of the VFS engine)
// is copyright 2026 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// Finds the partitions of disks that are files, and then of ones that are damaged. See go.sh

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "vfs.h"

#define DISK_SIZE (64 << 20)
#define ENDS 0x8000 // (all of the tables are in this much of the start, or of the end)
#define MAX_FOUND 4096

static u8 *image; // what's on the disk
static bool loud = true;
static bool pending; // is it reading ?
static u64 pending_at;
static u32 pending_count;
static struct { u64 first, count; } found[MAX_FOUND];
static size_t found_count;
static bool whole; // an FS driver can have all of it

void debug_print(const char *format, ...){
	va_list args;
	va_start(args, format);
	if(loud){
		vprintf(format, args);
	}
	va_end(args);
}

static void must(bool ok, const char *what){
	if(!ok){
		printf("vfs: %s is WRONG\n", what);
		exit(1);
	}
}

bool disk_read(storage_device *sd, file_system *fs, u64 start, u32 count){
	must(fs == NULL && !pending, "reading");
	if(start >= sd->block_count || count > sd->block_count - start || count > VFS_DISK_READ_MAX / sd->block_size){
		return false;
	}
	must(count > 0, "how much to read");
	pending = true;
	pending_at = start;
	pending_count = count;
	return true;
}

void disk_add_partition(const storage_device *sd, u64 first, u64 count){
	must(count > 0 && first < sd->block_count && count <= sd->block_count - first, "a partition");
	must(found_count < MAX_FOUND, "how many there are");
	found[found_count].first = first;
	found[found_count++].count = count;
}

void fs_all_try_disk(storage_device *sd){
	must(sd->state == disk_ready, "offering a disk");
	whole = true;
}

// Find what the disk has. fail: which read doesn't work (0: they all do)
static void look(u32 block_size, unsigned fail){
	storage_device sd = { .block_size = block_size, .block_count = DISK_SIZE / block_size, .state = disk_checking, .id = 1 };
	found_count = 0;
	whole = pending = false;
	partitions_find(&sd);
	for(unsigned reads = 1; pending; reads++){
		must(reads < 200, "how many reads there are");
		// (in memory of its own, so that going past the end of it is noticed)
		const size_t length = (size_t)pending_count * block_size;
		void *data = (reads == fail) ? NULL : malloc(length);
		if(data != NULL){
			memcpy(data, image + pending_at * block_size, length);
		}
		pending = false;
		partitions_read_reply(&sd, data);
		free(data);
	}
	must(sd.gpt == NULL && sd.state == (whole ? disk_ready : disk_partitioned), "how it ended");
	must(!whole || found_count == 0, "having the whole disk, and partitions");
}

static void expect(const char *what, size_t count, const u64 (*parts)[2], u32 each){
	printf("vfs: %s\n", what);
	must(!whole && found_count == count, what);
	for(size_t i = 0; i < count; i++){
		must(found[i].first == parts[i][0] / each && found[i].count == parts[i][1] / each, what);
	}
}

static void load(const char *path){
	FILE *f = fopen(path, "rb");
	must(f != NULL && fread(image, 1, DISK_SIZE, f) == DISK_SIZE, path);
	fclose(f);
}

static u32 crc(const u8 *data, size_t length){
	u32 c = ~0u;
	while(length-- > 0){
		c ^= *data++;
		for(int i = 0; i < 8; i++){
			c = (c >> 1) ^ (0xEDB88320 & -(c & 1));
		}
	}
	return ~c;
}

static void set(u8 *at, u64 value, size_t size){
	memcpy(at, &value, size);
}

static u64 get(const u8 *at, size_t size){
	u64 value = 0;
	memcpy(&value, at, size);
	return value;
}

// Make a header's checksums right
static void sign(u8 *header, u32 block_size){
	const u64 array = get(header + 72, 8), length = get(header + 80, 4) * get(header + 84, 4), size = get(header + 12, 4);
	if(array < DISK_SIZE / block_size && length <= DISK_SIZE - array * block_size){
		set(header + 88, crc(image + array * block_size, length), 4);
	}
	set(header + 16, 0, 4);
	set(header + 16, crc(header, (size <= block_size) ? size : block_size), 4);
}

#define MIB(x) ((u64)(x) << 20)

int main(int argc, char *argv[]){
	must(argc == 5, "what to do");
	srand(atoi(argv[3]));
	image = malloc(DISK_SIZE);
	u8 *start = malloc(ENDS), *end = malloc(ENDS), *last = image + DISK_SIZE - 512;
	must(image != NULL && start != NULL && end != NULL, "memory");

	static const u64 mbr[][2] = { { MIB(1), MIB(9) }, { MIB(11), MIB(9) }, { MIB(21), MIB(9) } };
	load(argv[2]);
	look(512, 0);
	expect("the PC's own partitions", 3, mbr, 512);

	set(image + 446 + 4, 0xCD, 1);
	look(512, 0);
	must(whole, "a CD that's on a USB stick");

	load(argv[1]);
	look(512, 0);
	const u64 gpt[][2] = { { MIB(1), MIB(9) }, { MIB(10), MIB(20) }, { MIB(40), found[2].count * 512 } };
	must(found_count == 3 && gpt[2][1] > MIB(23) && gpt[2][1] < MIB(24), "the last partition");
	expect("GUID partitions", 3, gpt, 512);
	for(unsigned fail = 2; fail < 5; fail++){
		look(512, fail); // (the header, and both parts of the array)
		expect("when the first table can't be read", 3, gpt, 512);
	}
	memcpy(start, image, ENDS);
	memcpy(end, image + DISK_SIZE - ENDS, ENDS);
	image[512 + 40] ^= 1;
	look(512, 0);
	expect("when the first header's damaged", 3, gpt, 512);
	image[512 + 40] ^= 1;
	image[1024 + 32] ^= 1;
	look(512, 0);
	expect("when the first array's damaged", 3, gpt, 512);
	last[40] ^= 1;
	look(512, 0);
	expect("when both are damaged", 0, NULL, 512);
	image[1024 + 32] ^= 1;
	last[40] ^= 1;
	set(image + 512 + 12, 512, 4); // (a header that's as big as it can be)
	image[512 + 300] = 7;
	sign(image + 512, 512);
	memset(last, 0, 512);
	look(512, 0);
	expect("a longer header", 3, gpt, 512);

	// The same on a disk with big blocks: the array's after the header
	memset(image, 0, DISK_SIZE);
	memcpy(image, start, 512);
	memcpy(image + 4096, start + 512, 512);
	memcpy(image + 8192, start + 1024, 128 * 128);
	for(int i = 0; i < 3; i++){
		u8 *entry = image + 8192 + i * 128;
		set(entry + 32, gpt[i][0] / 4096, 8);
		set(entry + 40, (gpt[i][0] + gpt[i][1]) / 4096 - 1, 8);
	}
	sign(image + 4096, 4096);
	look(4096, 0);
	expect("GUID partitions with big blocks", 3, gpt, 4096);
	look(2048, 0);
	must(whole, "a CD, which hasn't got partitions");

	// Damage it in all sorts of ways. Often the checksums are right, or it would never get far
	loud = false;
	unsigned long tries = 0, some = 0;
	for(const time_t stop = time(NULL) + atoi(argv[4]); time(NULL) < stop; tries++){
		memcpy(image, start, ENDS);
		memcpy(image + DISK_SIZE - ENDS, end, ENDS);
		for(int i = rand() % 8; i >= 0; i--){
			static const u8 values[] = { 0, 1, 0x7F, 0x80, 0xFF };
			u8 *header = (rand() % 2) ? image + 512 : last;
			u8 *where = (rand() % 2) ? header + rand() % 92 : image + ((rand() % 4) ? 1024 : 446) + rand() % 1024;
			const u8 value = (rand() % 2) ? values[rand() % 5] : rand();
			memset(where, value, (rand() % 3) ? 1 : 1 + rand() % 8);
		}
		if(rand() % 8 != 0){
			memcpy(image + 512, "EFI PART", 8);
			sign(image + 512, 512);
			sign(last, 512);
		}
		look(512, (rand() % 8) ? 0 : 1 + rand() % 8);
		some += (found_count > 0);
	}
	printf("vfs: %lu damaged disks, and %lu had partitions\nvfs: PASS\n", tries, some);
	free(image);
	free(start);
	free(end);
	return 0;
}
