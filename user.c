//              ---- user.c ----
// this source code (making up part of the VFS engine)
// is copyright 2008 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// The programs that use files, and which mount points their users have (which auth knows)

#include "stdlib.h"
#include "string.h"
#include "sys/os.h"

#include "vfs.h"

typedef struct client_s {
	struct client_s *next;
	cap_id program;
	u32 uid;
} client;

static client *clients = NULL;
static vfs_user *users = NULL;
static const vfs_user nobody = { .everything = true }; // (what isn't a user's is part of the system)

static client *client_find(cap_id program){
	client *c = clients;
	while(c != NULL && c->program.id != program.id){
		c = c->next;
	}
	return c;
}

void client_add(const auth_service_cap *asc){
	client *c = malloc(sizeof(client));
	if(c == NULL){
		debug_print("no memory for a program\n");
		cap_destroy(asc->cap);
		return;
	}
	*c = (client){ .next = clients, .program = asc->cap, .uid = asc->user };
	clients = c;
}

bool client_is(cap_id program){
	return client_find(program) != NULL;
}

void client_gone(cap_id program){
	for(client **p = &clients; *p != NULL; p = &(*p)->next){
		if((*p)->program.id == program.id){
			client *c = *p;
			*p = c->next;
			free(c);
			return;
		}
	}
}

// Ask auth about someone
static vfs_user *user_get(u32 uid){
	vfs_user *u = calloc(1, sizeof(vfs_user));
	if(u == NULL){
		return NULL;
	}
	u->uid = uid;
	auth_get_mount_t m;
	for(u32 i = 0; auth_get_mount(uid, i, &m); i++){
		if(strcmp(m.name, "*") == 0){
			u->everything = true;
			continue;
		}
		auth_get_mount_t *more = realloc(u->mounts, sizeof(m) * (u->mount_count + 1));
		if(more == NULL){
			free(u->mounts);
			free(u);
			return NULL;
		}
		u->mounts = more;
		u->mounts[u->mount_count++] = m;
	}
	u->next = users;
	users = u;
	return u;
}

const vfs_user *client_user(cap_id program, u32 uid){
	const client *c = client_find(program);
	if(c == NULL){
		return NULL;
	}
	if(c->uid != 0){
		uid = c->uid; // (it can't say that it's someone else)
	}
	if(uid == 0){
		return &nobody;
	}
	for(const vfs_user *u = users; u != NULL; u = u->next){
		if(u->uid == uid){
			return u;
		}
	}
	return user_get(uid);
}
