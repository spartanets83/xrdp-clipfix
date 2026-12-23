#!/bin/bash
# Builds test_clip.c against the original and the patched clipboard_file.c
# (same hardening flags as the package) and runs both.
# Usage (inside the build container): run.sh <xrdp source dir> <orig .c> <patched .c>
set -u
SRC=$1 ORIG=$2 PATCHED=$3
T=$(mktemp -d)
BASE=$T/files

mkdir -p "$BASE/2/РД непрерывность и раскрытие"
printf 'hello-clipfix' > "$BASE/2/РД непрерывность и раскрытие/Компания 2025 23.1 Непрерывность деятельности (доп. РД).xlsx"
printf 'plain' > "$BASE/plain.txt"
printf 'space' > "$BASE/with space.txt"
printf 'root' > /rootfile-clipfix.txt
DEEP=""
for i in 1 2 3 4 5 6; do DEEP="${DEEP}Очень длинная папка с документами номер $i/"; done
mkdir -p "$BASE/deep/$DEEP"
printf 'deep' > "$BASE/deep/${DEEP}файл.txt"
LONG=$(printf 'Я%.0s' $(seq 1 120)).txt   # 244 bytes, NAME_MAX is 255
printf 'long' > "$BASE/$LONG"

FLAGS="-DHAVE_CONFIG_H -I$SRC -I$SRC/sesman/chansrv -I$SRC/common -DXRDP_FUSE
 -I/usr/include/fuse -D_FILE_OFFSET_BITS=64 -DFUSE_USE_VERSION=26 -include config_ac.h
 -D_FORTIFY_SOURCE=3 -g -O2 -fstack-protector-strong -Wall -Wno-unused-function"
LIBS="-L$SRC/common/.libs -lcommon -Wl,-rpath,$SRC/common/.libs"

rc=0
for v in original:$ORIG patched:$PATCHED; do
    name=${v%%:*} file=${v#*:}
    echo "===== $name ====="
    gcc $FLAGS -DCLIP_SRC="\"$file\"" "$(dirname "$0")/test_clip.c" $LIBS -o "$T/test_$name" || { rc=1; continue; }
    "$T/test_$name" "$BASE" "$DEEP" "$LONG" 2>&1
    echo "exit status: $?"
done
rm -rf "$T" /rootfile-clipfix.txt
exit $rc
