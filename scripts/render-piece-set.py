#!/usr/bin/env python3
"""Renders the cburnett chess piece SVG set into transparent PNGs.

The SVG source lives in Pieces/svg/ (from the KOReader casualkochess plugin,
original artwork by Colin M. L. Burnett, GPLv2+). Output PNGs are committed to
Pieces/cburnett/ and embedded into the binary by the meson build.

Usage:
    python3 scripts/render-piece-set.py [--src Pieces/svg] [--out Pieces/cburnett] [--size 256]

cairosvg is required:  pip install cairosvg
"""
import argparse
import os
import sys

PIECES = ["wK", "wQ", "wR", "wB", "wN", "wP", "bK", "bQ", "bR", "bB", "bN", "bP"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", default="Pieces/svg")
    ap.add_argument("--out", default="Pieces/cburnett")
    ap.add_argument("--size", type=int, default=256)
    args = ap.parse_args()

    try:
        import cairosvg
    except ImportError:
        sys.exit("cairosvg is required:  pip install cairosvg")

    os.makedirs(args.out, exist_ok=True)
    for piece in PIECES:
        src = os.path.join(args.src, piece + ".svg")
        if not os.path.isfile(src):
            print("missing %s, skipping" % src)
            continue
        # KindleChess expects lowercase short names (wk.png, bq.png, ...).
        dst = os.path.join(args.out, piece.lower() + ".png")
        cairosvg.svg2png(url=src, write_to=dst, output_width=args.size,
                         output_height=args.size, background_color=None)
        print("rendered %s -> %s" % (src, dst))
    print("done")


if __name__ == "__main__":
    main()
