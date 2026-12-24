MODULE_NAME = vfs
C_CODE = main.c debug.c disk.c fs.c file.c mount.c user.c partition.c
ASM_CODE =
CLEAN =
ALL_TARGETS =

LDOPTS = $(STAGING)/lib/libcon.a $(STAGING)/lib/libauth.a $(STAGING)/lib/libdevmgr.a
ALL_OBJS = $(STAGING)/lib/libcon.a $(STAGING)/lib/libauth.a $(STAGING)/lib/libdevmgr.a

include $(BUILD_HELPERS)/Makefile.user
