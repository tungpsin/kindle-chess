#!/bin/sh
# Builds the standalone (no KUAL) KindleChess package.
#
#   sh scripts/package-standalone.sh [app-binary]
#
# Produces:
#   dist/kindlechess                  the single file to copy to the Kindle
#   dist/kindlechess-documents.zip    the folder bundle (alternative layout)
#
# The app binary already contains the UCI engine and the piece artwork, so a
# single file is enough to run the game.
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="${1:-$ROOT/builddir_kindlehf/kindlechess}"
OUT="$ROOT/dist"
STAGE="$OUT/.stage"
EXT="$STAGE/kindlechess"

rm -rf "$OUT" "$STAGE"
mkdir -p "$OUT"
mkdir -p "$EXT/bin" "$EXT/data" "$EXT/pieces/custom" "$EXT/pieces/default" "$EXT/licenses"

# Single file deliverable: copy it and run it.
cp "$BIN" "$OUT/kindlechess"
chmod +x "$OUT/kindlechess"
cp "$ROOT/extension/kindlechess/kindlechess.sh" "$OUT/kindlechess.sh"
chmod +x "$OUT/kindlechess.sh"

# Folder bundle for people who prefer a normal directory.
cp "$ROOT/extension/kindlechess/start.sh" "$EXT/start.sh"
cp "$BIN" "$EXT/bin/kindlechess"

# Bundled artwork: Pieces/ is the built-in set, Pieces/custom/ is the user set
# and takes precedence at runtime. The same artwork is also compiled into the
# binary, so these files are only there for easy editing.
if [ -d "$ROOT/Pieces" ]; then
  for f in "$ROOT"/Pieces/*.png; do [ -e "$f" ] && cp "$f" "$EXT/pieces/default/"; done
fi
if [ -d "$ROOT/Pieces/custom" ]; then
  for f in "$ROOT"/Pieces/custom/*.png; do [ -e "$f" ] && cp "$f" "$EXT/pieces/custom/"; done
fi
if [ -d "$ROOT/licenses" ]; then
  cp "$ROOT"/licenses/*.txt "$EXT/licenses/" 2>/dev/null || true
fi

chmod +x "$EXT/start.sh" "$EXT/bin/kindlechess" 2>/dev/null || true

cat > "$EXT/README-INSTALL.txt" <<'TXT'
KindleChess - standalone install (no KUAL required)

Option A - single file
  Copy the file "kindlechess" anywhere on the Kindle, for example into
  /mnt/us/Documents, and run it:

      /mnt/us/Documents/kindlechess

  If you see "Permission denied" the filesystem dropped the executable bit or
  refuses to execute files. Either start it through the dynamic loader:

      /lib/ld-linux-armhf.so.3 /mnt/us/Documents/kindlechess

  or run the helper script placed next to it:

      sh /mnt/us/Documents/kindlechess.sh

  The UCI engine and the piece artwork are built into that single file. The
  engine is unpacked to /tmp on first use and the saved games are written to
  the "kindlechess.sdr" folder next to the executable.

Option B - folder
  Copy the kindlechess folder into /mnt/us/Documents and run:

      sh /mnt/us/Documents/kindlechess/start.sh

Engine:
  The default opponent plays at Elo 1000 (Stockfish Skill Level 0 with a short
  search). Change the rating in Settings -> Engine Elo before the first move.
  Drop another UCI engine in as bin/stockfish to replace the built-in one.

Custom piece PNGs:
  /mnt/us/Documents/kindlechess/pieces/custom
  Required short names:
    wk.png wq.png wr.png wb.png wn.png wp.png
    bk.png bq.png br.png bb.png bn.png bp.png
  Recommended size: 256x256 PNG, transparent background.
  The shipped pieces/default set is used when a custom file is missing.

Game data:
  Autosave:     kindlechess.sdr/data/save.txt
  Settings:     kindlechess.sdr/data/settings.txt
  Save slots:   kindlechess.sdr/data/slots
  PGN exports:  kindlechess.sdr/data/games
  Engine log:   kindlechess.sdr/data/engine.log
  App log:      kindlechess.sdr/data/kindlechess.log
TXT

( cd "$STAGE" && zip -r "$OUT/kindlechess-documents.zip" kindlechess >/dev/null )
rm -rf "$STAGE"
echo "Created: $OUT/kindlechess + kindlechess.sh (single file)"
echo "Created: $OUT/kindlechess-documents.zip"
