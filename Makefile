C_CODE = main.c
ASM_CODE = 
CLEAN = vfs.bin

all: vfs.bin

USER_BIN_FILE = vfs
INSTALL_BINS = vfs.bin

include $(BUILD_HELPERS)/Makefile.common
include $(BUILD_HELPERS)/Makefile.user
