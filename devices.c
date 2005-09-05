#include "locks.h"
#include "vfs/vfs.h"
#include "diag.h"
#include "string.h"
#include "malloc.h"
#include "devices.h"
#include "vfs.h"

static struct file_system **allfs; // all the file system handlers we know of
static struct drive **drives; // all the drives we know of
static u32 fs_count, drives_count; // how many of each

void setup_devices(void){
	allfs = NULL; // NULL means it will create it on first add
	drives = NULL; // NULL means it will create it on first add
	fs_count = 0; // no fs's
	drives_count = 0; // no drive's
}

// Register a new drive with VFS , MP's map against the data here
void add_new_drive(pid_t devprocess, drivereg_request *request)
{
	if (devprocess != request->device_handler) // does the pid match (cant register a handler for someone else)
	{
		return;
	}

	dprintf("adding drive (did=0x%x)...\n", (unsigned)request->did);

	// (one more slot: realloc of NULL allocates)
	struct drive **grown = realloc(drives, sizeof(struct drive *) * (drives_count + 1));
	if (grown == NULL)
	{
		dprintf("no room for another drive\n");
		return;
	}
	drives = grown;
	struct drive *drive = malloc(sizeof(struct drive));
	if (drive == NULL)
	{
		dprintf("no room for another drive\n");
		return;
	}
	drive->handler = request->device_handler;
	drive->did = request->did;
	drive->ownfs = request->ownfs;
	drive->fs = NULL;	// none found on it yet
	drive->fs_id = 0;
	drives[drives_count++] = drive;

	return;
}

// Un-register a drive from VFS
void remove_drive(pid_t devprocess, u32 did)
{
	dprintf("removing drive...\n");
	for (u32 i = 0; i < drives_count; i++)
	{
		if (drives[i]->did == did && devprocess == drives[i]->handler)
		{
			post_ipc(drives[i]->handler, VFS_dev_removed, NULL, 0, NULL, 0);
			if(drives[i]->fs != NULL){
				post_ipc(drives[i]->fs->handler, VFS_dev_removed, &drives[i]->fs_id, sizeof(u32), NULL , 0);
			}
			free(drives[i]);
			// (the last drive takes its place; the array keeps its size)
			drives[i] = drives[--drives_count];
			return;
		}
	}
}

// The drive a driver registered as did (NULL when there is none)
static struct drive *find_drive(pid_t devprocess, u32 did)
{
	for (u32 j = 0; j < drives_count; j++)
	{
		if (drives[j]->did == did && drives[j]->handler == devprocess)
		{
			return drives[j];
		}
	}
	return NULL;
}

// Asks fs whether it can read drive (if so it answers non-zero, its id for the
// drive, and it handles the drive)
static bool try_fs(struct file_system *fs, struct drive *drive)
{
	device_details_t device_details;
	device_details.handler = drive->handler;
	device_details.did = drive->did;
	struct ipc_mesg ipc_out = { .to = fs->handler, .message = VFS_dev_detect_fs,
		.copy_data = &device_details, .copy_length = sizeof(device_details_t) };
	struct ipc_mesg ipc_in = { .message = 0 };
	send_ipc(&ipc_out, &ipc_in); // (this blocks the VFS until the FS answers)
	if (ipc_in.message != 0)	// (the file system's id for the drive)
	{
		drive->fs = fs;
		drive->fs_id = ipc_in.message;
		dprintf("FS found: %s\n", fs->name);
		return true;
	}
	return false;
}

// Request that all FS drivers see if the drive has a matching FS
void detect_fs(pid_t devprocess, u32 did)
{
	dprintf("detecting FS (did=0x%x)...\n", (unsigned)did);

	struct drive *drive = find_drive(devprocess, did);
	if (drive == NULL)
	{
		// (nothing to ask the file systems to read from)
		dprintf("VFS: no drive with id %u\n", (unsigned)did);
		return;
	}

	for (u32 i = 0; i < fs_count; i++)
	{
		if (try_fs(allfs[i], drive))
		{
			return;
		}
	}
	
	dprintf("no suitable fs found!\n");
	
	return;
}


// Add new fs to the system
// will auto-prob any existing drives that dont have a FS
void add_new_fs(pid_t fsprocess, const char *name, u8 autodetect)
{
	struct file_system **grown = realloc(allfs, sizeof(struct file_system *) * (fs_count + 1));
	if (grown == NULL)
	{
		dprintf("no room for another file system\n");
		return;
	}
	allfs = grown;
	struct file_system *fs = malloc(sizeof(struct file_system));
	if (fs == NULL)
	{
		dprintf("no room for another file system\n");
		return;
	}
	strncpy(fs->name, name, sizeof(fs->name));
	fs->name[sizeof(fs->name) - 1] = '\0';
	fs->handler = fsprocess;
	allfs[fs_count++] = fs;
	dprintf("adding file system: %s\n", fs->name);

	if (autodetect)
	{
		/* Check for previously unused disks */
		for (u32 i = 0; i < drives_count; i++)
		{
			if (drives[i]->fs == NULL && !drives[i]->ownfs)
			{
				try_fs(fs, drives[i]);
			}
		}
	}
	
	return;
}

// The process that handles a drive's files: its file system, or the driver
// when it is its own (INVALID_PID when there is none)
pid_t getfs(pid_t driver,u32 did){
	struct drive *drive = find_drive(driver, did);
	if(drive == NULL){
		return INVALID_PID;
	}
	if(drive->fs != NULL){
		return drive->fs->handler;
	}
	if(drive->ownfs){
		return drive->handler;
	}
	return INVALID_PID;
}

// The FS's id for a driver's drive: its fs_id, or the did when the driver is
// its own FS (NO_FS_ID when nothing handles it)
u32 getfs_id(pid_t driver,u32 did){
	struct drive *drive = find_drive(driver, did);
	if(drive == NULL){
		return NO_FS_ID;
	}
	if(drive->fs != NULL){
		return drive->fs_id;
	}
	if(drive->ownfs){
		return drive->did;
	}
	return NO_FS_ID;
}
