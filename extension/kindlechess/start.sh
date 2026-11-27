#!/bin/sh
# KindleChess launcher.
#
# Copy the kindlechess folder anywhere on the Kindle (for example into
# /mnt/us/Documents) and run:
#
#     sh /mnt/us/Documents/kindlechess/start.sh
#
HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$HERE" || exit 1

export KINDLECHESS_HOME="$HERE"
export KINDLECHESS_ENGINE="$HERE/bin/stockfish"
export LD_LIBRARY_PATH="$HERE/lib:$LD_LIBRARY_PATH"

mkdir -p "$HERE/data" "$HERE/pieces/custom" "$HERE/pieces/default" 2>/dev/null

# access(2) reports success for root whatever the mode bits are, so the
# executable flag is read from the directory listing instead.
has_exec_bit() {
    ls -l "$1" 2>/dev/null | head -1 | cut -c1-10 | grep -q 'x'
}

# FAT volumes may drop the executable bit when the files are copied over.
chmod +x "$KINDLECHESS_ENGINE" 2>/dev/null
chmod +x "$HERE/bin/kindlechess" 2>/dev/null

# If the engine is still not executable, run it from a copy on a filesystem
# that does support permissions.
if [ -f "$KINDLECHESS_ENGINE" ] && ! has_exec_bit "$KINDLECHESS_ENGINE"; then
    TMP_ENGINE="${TMPDIR:-/tmp}/kindlechess-stockfish"
    if cp "$KINDLECHESS_ENGINE" "$TMP_ENGINE" 2>/dev/null; then
        chmod +x "$TMP_ENGINE" 2>/dev/null
        if has_exec_bit "$TMP_ENGINE"; then
            KINDLECHESS_ENGINE="$TMP_ENGINE"
        fi
    fi
fi
export KINDLECHESS_ENGINE

LOG="$HERE/data/kindlechess.log"

# The dynamic loader is preferred: it only needs read permission on the
# binary, so it also works when the volume dropped the executable bit or is
# mounted noexec.
for LOADER in /lib/ld-linux-armhf.so.3 /lib/ld-linux.so.3; do
    if [ -f "$LOADER" ] && [ -f "$HERE/bin/kindlechess" ]; then
        exec "$LOADER" "$HERE/bin/kindlechess" >> "$LOG" 2>&1
    fi
done

if has_exec_bit "$HERE/bin/kindlechess"; then
    exec "$HERE/bin/kindlechess" >> "$LOG" 2>&1
fi

echo "kindlechess binary missing: $HERE/bin/kindlechess"
exit 1
