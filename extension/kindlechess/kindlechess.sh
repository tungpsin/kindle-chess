#!/bin/sh
# Runner for the single-file build. Place it next to the "kindlechess" binary:
#
#     sh kindlechess.sh
#
# The binary is started through the dynamic loader, which only needs read
# permission on the file. This works even when the filesystem dropped the
# executable bit (FAT volumes) or refuses to execute files at all.
HERE="$(cd "$(dirname "$0")" && pwd)"
BIN="$HERE/kindlechess"

if [ ! -f "$BIN" ]; then
    echo "kindlechess binary not found in $HERE"
    exit 1
fi

for LOADER in /lib/ld-linux-armhf.so.3 /lib/ld-linux.so.3; do
    if [ -f "$LOADER" ]; then
        exec "$LOADER" "$BIN"
    fi
done

# No dynamic loader found: try to run it directly.
exec "$BIN"
