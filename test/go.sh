#!/bin/sh
# SPDX-FileCopyrightText: 2026 Scott Parlane
# SPDX-License-Identifier: GPL-3.0-only
# go.sh INCLUDE WORK [SEED [SECONDS]]: build the test, and run it on disks that parted made, and then ones that
# are damaged. It's for Linux. INCLUDE is lib's include directory, and WORK is where to put it all
set -eu
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$2/include/sys"
# (not all of lib's: the rest is Linux's)
cp "$here/types.h" "$1/sys/cap.h" "$2/include/sys/"
cp -r "$1/vfs" "$1/auth" "$2/include/"
gcc -std=gnu99 -O1 -g -Wall -Wextra -Wshadow -Wvla -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
	-I"$2/include" -I"$here/.." -o "$2/test" "$here/test.c" "$here/../partition.c" "$here/../gpt.c"
truncate -s 64M "$2/gpt.img" "$2/mbr.img"
parted -s "$2/gpt.img" mklabel gpt mkpart one fat32 1MiB 10MiB mkpart two ext2 10MiB 30MiB mkpart three ext2 40MiB 100%
parted -s "$2/mbr.img" mklabel msdos mkpart primary fat32 1MiB 10MiB mkpart extended 10MiB 60MiB \
	mkpart logical ext2 11MiB 20MiB mkpart logical ext2 21MiB 30MiB
"$2/test" "$2/gpt.img" "$2/mbr.img" "${3:-1}" "${4:-20}"
