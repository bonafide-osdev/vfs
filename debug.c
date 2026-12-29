//              ---- debug.c ----
// this source code (making up part of the VFS engine)
// is copyright 2008 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "stdarg.h"
#include "stdio.h"
#include "string.h"
#include "auth/auth.h"
#include "con/con.h"

#include "vfs.h"

static const con *debug_myout = NULL;

void debug_init(void){
	if(auth_become_user("scott", "scottspass")){
		debug_myout = con_create("VFS (debug)", (size_2d){ 80, 24 });
	}
	debug_print("This is the Debug Console for VFS\n");
}

void debug_print(const char *format, ...){
	char text[256];
	va_list args;
	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	printf("VFS: %s", text);
	if(debug_myout != NULL){
		con_writes_s(debug_myout, text, strlen(text));
	}
}
