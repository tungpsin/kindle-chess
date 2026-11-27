#!/bin/sh
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="${1:-$ROOT/builddir_kindlehf/kindlechess}"
OUT="$ROOT/dist"
STAGE="$OUT/.stage"
EXT="$STAGE/kindlechess"
rm -rf "$STAGE"
mkdir -p "$OUT"
mkdir -p "$EXT/bin" "$EXT/data" "$EXT/pieces/custom" "$EXT/pieces/default" "$EXT/licenses"
cp "$ROOT/extension/kindlechess/config.xml" "$EXT/config.xml"
cp "$ROOT/extension/kindlechess/menu.json" "$EXT/menu.json"
cp "$ROOT/extension/kindlechess/start.sh" "$EXT/start.sh"
cp "$ROOT/extension/kindlechess/bin/start.sh" "$EXT/bin/start.sh"
cp "$BIN" "$EXT/bin/kindlechess"
if [ -d "$ROOT/extension/kindlechess/pieces" ]; then cp -R "$ROOT/extension/kindlechess/pieces/." "$EXT/pieces/"; fi
# Bundled artwork: Pieces/ is the built-in set, Pieces/custom/ is the user set
# and takes precedence at runtime.
if [ -d "$ROOT/Pieces" ]; then
  for f in "$ROOT"/Pieces/*.png; do [ -e "$f" ] && cp "$f" "$EXT/pieces/default/"; done
fi
if [ -d "$ROOT/Pieces/custom" ]; then
  for f in "$ROOT"/Pieces/custom/*.png; do [ -e "$f" ] && cp "$f" "$EXT/pieces/custom/"; done
fi
if [ -d "$ROOT/licenses" ]; then
  cp "$ROOT"/licenses/*.txt "$EXT/licenses/" 2>/dev/null || true
fi
chmod +x "$EXT/bin/start.sh" "$EXT/bin/kindlechess"
cat > "$EXT/README-INSTALL.txt" <<'TXT'
Copy this entire kindlechess folder to:

  /mnt/us/extensions/kindlechess

Then open KUAL and launch KindleChess.

Engine:
  The UCI engine is built into the kindlechess binary and is unpacked to /tmp
  on first use. The default opponent plays at Elo 1000 (Stockfish Skill Level 0
  with a short search). Change the rating in Settings -> Engine Elo before the
  first move. Drop another engine in as bin/stockfish to replace the built-in
  one.

Custom piece PNGs:
  Put transparent PNG chess-piece images here:
  /mnt/us/extensions/kindlechess/pieces/custom
  Required short names:
    wk.png wq.png wr.png wb.png wn.png wp.png
    bk.png bq.png br.png bb.png bn.png bp.png
  Recommended size: 256x256 PNG, transparent background.
  The shipped pieces/default set is used when a custom file is missing.

Game data:
  Autosave: /mnt/us/extensions/kindlechess/data/save.txt
  Save slots: /mnt/us/extensions/kindlechess/data/slots
  PGN exports: /mnt/us/extensions/kindlechess/data/games
TXT
( cd "$STAGE" && zip -r "$OUT/kindlechess-kual.zip" kindlechess >/dev/null )
rm -rf "$STAGE"
echo "Created: $OUT/kindlechess-kual.zip"
