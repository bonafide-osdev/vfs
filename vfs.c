#include "os.h"
#include "diag.h"
#include "locks.h"
#include "vfs.h"
#include "blk.h"
#include "malloc.h"
#include "string.h"
#include "extras.h"

struct vfs_dir *vfs_root;

void vfs_init(void){
	vfs_root = (struct vfs_dir *)malloc(sizeof(struct vfs_dir));
	vfs_root->files = (struct vfs_file **)malloc(sizeof(struct vfs_file *)*1024);
	vfs_root->sub_dirs = (struct vfs_dir **)malloc(sizeof(struct vfs_dir *)*1024);
	vfs_root->directory_count = 0;
	vfs_root->file_count = 0;
	vfs_root->priv = NULL;
	vfs_root->lock = initial_lock;
	strcpy(vfs_root->name,"root");
	print("vfs is a go!\n");
	return;
}

int vfs_create_dir(const char *name,const char *path){
	int id;
	struct vfs_dir *temp;
	if(strcmp(path,"/")==0){
		temp = (struct vfs_dir *)vfs_root;
	}else{
		if((temp=vfs_find_dir(path))==0){
			return -1;
		}
		
	}
	grab_lock(&temp->lock); // oh so thread safe
	id = temp->directory_count;
	temp->directory_count++;
	temp->sub_dirs[id] = malloc(sizeof(struct vfs_dir));
	strcpy(temp->sub_dirs[id]->name,name);
	temp->sub_dirs[id]->sub_dirs = (struct vfs_dir **)malloc(sizeof(struct vfs_dir *)*1024);
	temp->sub_dirs[id]->files = (struct vfs_file **)malloc(sizeof(struct vfs_file *)*1024);
	temp->sub_dirs[id]->directory_count = 0;
	temp->sub_dirs[id]->file_count = 0;
	temp->sub_dirs[id]->lock = initial_lock;
	print("Created Dir %s in %s\n",name,path);
	release_lock(&temp->lock);
	return 0;
}

int vfs_create_file(const char *name,const char *path){
	int id;
	struct vfs_dir *temp;
	print("creating %s in %s\n",name,path);
	if(strcmp(path,"/")==0){
		temp = vfs_root;
	}else{
		if((temp=vfs_find_dir(path))==0){
			return -1;
		}
		
	}
	grab_lock(&temp->lock);
	id = temp->file_count;
	temp->file_count++;
	temp->files[id] = malloc(sizeof(struct vfs_file));
	strcpy(temp->files[id]->name,name);
	temp->files[id]->length = 0;
	print("Created File %s in %s\n",name,path);
	release_lock(&temp->lock);
	return 0;
}

struct vfs_dir *vfs_find_dir(const char *path){
	int s=0;
	int d=0;
	int slashs = count_slashs(path);
	struct vfs_dir *temp = (struct vfs_dir *)vfs_root;

	print("gonna find %s with %i slashs\n",path,slashs);
	if(strcmp(path,"/")==0){
		return temp;
	}

	char **split = seperate_path(path,slashs-1);
	char *test_dir = malloc(strlen(path) + 1);
	do{
		slashless(test_dir,split[s]);
		print("gonna look for %s in %s\n",test_dir,temp->name);
		d=0;
		// check the count before looking at the entry
		while((d < temp->directory_count) && (strcmp(test_dir,temp->sub_dirs[d]->name)!=0)) d++ ;
		if(d >= temp->directory_count){
			temp = NULL;
			break;
		}
		temp = (struct vfs_dir *)temp->sub_dirs[d];
		s++;
	}while(s < (slashs-1));
	free(test_dir);
	cleanup_path(split,slashs-1);
	return temp;
}

void mkdir(const char *path){
	char **split;
	split = seperate_path(path,2);
	print("vfs_create_dir(%s,%s);\n",split[1],split[0]);
	vfs_create_dir(split[1],split[0]);
	cleanup_path(split,2);
}

void touch(const char *path){
	char **split;
	split = seperate_path(path,2);
	print("vfs_create_file(%s,%s);\n",split[1],split[0]);
	vfs_create_file(split[1],split[0]);
	cleanup_path(split,2);
}
