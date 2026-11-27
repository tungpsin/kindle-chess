# KindleChess

A native chess application for jailbroken Kindle devices.

KindleChess is designed specifically for E Ink displays, providing a clean, distraction-free chess experience with touch controls, local engine support, custom piece themes, and persistent game management. Unlike web-based ports, KindleChess runs natively on the Kindle and is optimized for readability, battery life, and long-form play.

---

## Screenshots

| Main board — opening detection, engine evaluation and captured pieces | Training mode — Danish Gambit lesson with scripted replies |
| --- | --- |
| ![Main board](docs/screenshot-main.png) | ![Training lesson](docs/screenshot-training.png) |

| Training picker — seven levels, fifty exercises |
| --- |
| ![Training levels](docs/screenshot-training-picker.png) |

---

## Features

### Chess Gameplay

* Full chess rules and move validation
* Legal move highlighting
* Move history tracking
* Undo support
* Check and checkmate detection
* Check highlight: the king in check gets a heavy frame, easy to spot on E Ink
* Pawn promotion support
* Review completed games

### Position Feedback (from the kochess KOReader plugin)

* Opening detection: the game name and ECO code are shown while you play
  ("Ruy Lopez (C60)"), powered by an embedded 80-opening book
* Engine evaluation line: "eval: +0.35 (slight advantage for White)",
  parsed from Stockfish `info` scores and normalized White-positive
* Move ticker in algebraic notation below the board (SAN, including
  castling as O-O and check marks)

### Stockfish Engine

* Integrated local Stockfish engine
* Adjustable engine strength (Elo-based)
* Default opponent strength: **Elo 1000** (beginner level)
* Play as White or Black
* In-game hint system
* Engine restart option
* Fully offline gameplay

The engine is Stockfish 15.1 cross-compiled for `armv7` with the classical
evaluation (no NNUE network embedded) and is compiled into the executable, so
the whole game is a single 2.7 MB file that starts instantly on the device.
Drop any other UCI engine in as `bin/stockfish` to replace the built-in one.

#### Engine strength and the Elo 1000 default

Stockfish only accepts `UCI_Elo` values between 1320 and 3190, so KindleChess
maps the rating you pick onto the engine like this:

| Selected Elo | Engine setting | Thinking time |
| --- | --- | --- |
| 250 – 1250 | `Skill Level 0`, `UCI_LimitStrength false` | 200 – 1000 ms |
| 1320 – 3000 | `UCI_Elo = <selected>`, `UCI_LimitStrength true` | 1320 – 3000 ms |

The default **Elo 1000** therefore runs Stockfish at its weakest skill level
with a 750 ms search, which plays at roughly beginner strength (~1000–1200)
instead of Stockfish's normal 2600+ level. Ratings of 1320 and above are
honoured exactly by Stockfish itself.

The engine side and the Elo can only be changed before the first move of a
game; the current values are stored in `data/settings.txt` and restored on the
next launch.

### Training Mode

Seven levels and 50 scripted exercises that teach chess step by step.
Every exercise is a sequence of moves: the child plays the move, sees a
short explanation, and the scripted opponent answers, so each lesson ends
in a realistic position.

| Level | Topic | Lessons |
| --- | --- | --- |
| 1 | Mate in one | 7 |
| 2 | Openings | 8 |
| 3 | Tactics (forks, pins, discovered checks) | 8 |
| 4 | Middlegame plans | 4 |
| 5 | Endgame technique | 5 |
| 6 | Gambits (Danish, King's Gambit, Evans, Vienna, Smith-Morra, ...) | 14 |
| 7 | Gaining an advantage (development, centre, castling) | 4 |

* Wrong moves are refused with a friendly message; from the second try on,
  the target square is circled and the piece to move is dotted
* A "Try again / Next lesson" panel appears after every finished exercise
* Level progress is stored per profile

> **Note:** the lesson text (titles, explanations) is currently written in
> **Vietnamese**. The interface itself supports English and Vietnamese
> (Settings → Ngôn ngữ / Language).

### Player Profiles and Game History

* Named profiles with per-player win/loss/draw scores and difficulty stats
* Finished games are archived automatically as PGN files
* History page: browse the archive and replay any game move by move

### Kindle-Friendly Interface

* Full-width board: the board spans the entire screen width (about 132px
  cells on the Paperwhite 12), with the move ticker, captured pieces and
  status stacked underneath
* Large touch targets
* Adjustable font sizes
* High-contrast E Ink design (light/dark square grays tuned like kochess)
* Minimal screen refreshes
* Optimized for battery life
* Dark mode compatibility options

### Pass-and-Play Helpers

* Board flip: Auto (mirrors when you play Black), Off or On
* Invert Top Pieces: the side seated at the top of the screen is drawn
  upside down, so both players see their pieces upright in hotseat games

### Custom Piece Themes

* Three built-in sets: **Cburnett** (the classic chess.com/lichess-style
  set, default), **Classic** (light line-art) and **Detailed** (heavy
  artwork) — switch them in Settings under "Pieces:"
* Support for custom PNG chess pieces
* User-replaceable piece artwork
* Automatic fallback to built-in pieces
* Promotion menu supports custom piece graphics

### Save & Export

* Automatic game saving
* Multiple manual save slots
* PGN export support
* Review mode for completed games

---

## Installation

**Prebuilt binaries:** every `v*` tag (e.g. `v0.8.0`) automatically gets a
GitHub Release with ready-made packages — see the
[Releases](../../releases) page. Building from source is described in
[BUILD.md](BUILD.md).

KUAL is not required. The release ships a **single file** that contains the
game, the UCI engine and the piece artwork.

### Which files to copy

| File | Where | Needed |
| --- | --- | --- |
| `kindlechess` | `/mnt/us/Documents/kindlechess` | yes, the game |
| `kindlechess.sh` | `/mnt/us/Documents/kindlechess.sh` | optional, runner script |

Connect the Kindle over USB, it shows up as the "Documents" drive, and drag the
file(s) over. Nothing else is needed - no zip, no KUAL, no extra libraries.

### Running it

```sh
sh /mnt/us/Documents/kindlechess.sh
```

or, if you copied only the binary:

```sh
/lib/ld-linux-armhf.so.3 /mnt/us/Documents/kindlechess
```

The loader only needs read permission on the file, so it works even when the
filesystem dropped the executable bit or is mounted `noexec` - both make a
direct `./kindlechess` fail with "Permission denied". If the binary does run
directly, `/mnt/us/Documents/kindlechess` is enough.

### What happens on the first start

The built-in engine is unpacked to `/tmp/kindlechess-stockfish` and a
`kindlechess.sdr` folder is created next to the executable:

```text
/mnt/us/Documents/kindlechess.sdr/data/save.txt      current game
/mnt/us/Documents/kindlechess.sdr/data/settings.txt   engine side and Elo
/mnt/us/Documents/kindlechess.sdr/pieces/custom/      your own piece PNGs
```

### Alternative: folder layout

`dist/kindlechess-documents.zip` contains the same binary in a normal folder
with a launcher script. Unzip it **on your computer** and copy the
`kindlechess` folder into `/mnt/us/Documents/`, then run:

```sh
sh /mnt/us/Documents/kindlechess/start.sh
```

Both layouts use the same binary. Anything you drop into
`kindlechess.sdr/pieces/custom/` overrides the built-in artwork.

### Optional: KUAL

The `scripts/package-kual.sh` script still produces a KUAL extension for
people who want the menu entry, but nothing depends on it any more.

---

## Target device

The release packages are built for 32-bit ARM hard-float (`armhf`) Linux, which
is the userland of every Kindle running firmware 5.16.3 or newer. This covers
the **Kindle Paperwhite 12th generation** (2024) as well as the Paperwhite 11th
generation, Scribe and the current basic Kindle.

The app is a native GTK 2 binary that links against the Kindle's own
`libgtk-2.0.so.0`, `libcairo` and `libgdk-pixbuf`, so it needs no extra
libraries on the device.

### Building

See **[BUILD.md](BUILD.md)** for the full, verified build guide (Docker setup
for macOS Apple Silicon, toolchain bootstrap, Stockfish build, packaging and
smoke-testing). Quick summary:

The build requires the koxtoolchain `arm-kindlehf-linux-gnueabihf` toolchain
plus the Kindle firmware sysroot. On macOS or Linux the whole chain can be
reproduced in Docker (Apple Silicon requires `--platform linux/amd64`):

```sh
docker run --rm --platform linux/amd64 --privileged -v "$PWD:/work" \
  -v kindlechess-cache:/cache -v kindlechess-root:/root \
  ubuntu:24.04 bash /work/scripts/build-docker.sh
```

The script installs the toolchain and the SDK, cross-compiles Stockfish and
builds `builddir_kindlehf/kindlechess` with the engine and the artwork
embedded. Pass `-v kindlechess-cache:/cache` and `-v kindlechess-root:/root`
to keep the downloaded toolchain, firmware and engine between runs.

Inside a Linux host with the toolchain and SDK installed:

```sh
./scripts/build-kindlehf.sh          # builds builddir_kindlehf/kindlechess
./scripts/package-standalone.sh      # builds dist/kindlechess + the zip
./scripts/package-kual.sh            # optional KUAL variant
```

The engine and the artwork are compiled into the executable. Meson takes the
engine with `-Dengine=/path/to/stockfish` (the Docker build does this
automatically); without it the binary still works but has no engine.

Build artifacts (`builddir_*/`, `dist/`) are ignored by git.

### Manual testing in Docker (no Kindle needed)

Run the app in a container and click it directly from a browser, at the
exact Paperwhite 12 resolution (1072x1448) — real interactive testing
without a device:

```sh
sh scripts/interactive-sim.sh          # start the simulator
sh scripts/interactive-sim.sh rebuild  # recompile after source changes
sh scripts/interactive-sim.sh shell    # bash inside the container
```

Then open **http://localhost:7900** in a browser and press **Connect**
(if the ports are taken by another simulator, start it with
`PORT_VNC=5901 PORT_WEB=7901 sh scripts/interactive-sim.sh` and use
http://localhost:7901 instead)
(mouse clicks act as taps). A native Stockfish is installed in the
container automatically, so the engine, hints and evaluation all work.

* Game data persists inside the `kindlesim` container
  (`/root/kindlechess-home`) — delete the container for a factory reset.
* The window can feel too tall for a laptop: the script serves a scaled
  framebuffer (default 0.55). Change it with
  `SIM_SCALE=0.8 sh scripts/interactive-sim.sh`, or use noVNC's
  "Scaling > Local scaling" option.
* App log: `docker exec kindlesim cat /root/sim/app.log`.

See [BUILD.md](BUILD.md) section 5 for the full details.

### Verified configuration

| Item | Value |
| --- | --- |
| Target | Kindle Paperwhite 12th gen (2024), firmware 5.16.3+ |
| Architecture | ARM 32-bit, EABI5, hard-float (`armhf`) |
| Screen | 1072 × 1448 (portrait) |
| Single file | `dist/kindlechess`, 2.7 MB — app + engine + artwork |
| Engine | Stockfish 15.1 (`armhf`, classical eval, 864 KB, embedded) |
| Package | `dist/kindlechess-documents.zip`, 2.6 MB (folder layout) |

The single file was verified by copying just that binary to a fresh
directory, running it without any environment variable and playing a move at
1072 × 1448: the embedded engine was unpacked to `/tmp`, answered `bestmove`
at the configured Elo 1000, the embedded artwork was drawn and the game was
saved to `kindlechess.sdr/data/save.txt`.

---

## Custom Chess Pieces

KindleChess ships three piece sets and supports custom PNG sets.

Switch sets in **Settings → Pieces:** (Cburnett / Classic / Detailed).

Place your own piece files next to the app, in:

```text
/mnt/us/Documents/kindlechess.sdr/pieces/custom/
```

(the folder layout uses `/mnt/us/Documents/kindlechess/pieces/custom/`)

A complete custom set in that folder overrides the built-in artwork.

Supported filenames:

```text
wk.png  wq.png  wr.png  wb.png  wn.png  wp.png
bk.png  bq.png  br.png  bb.png  bn.png  bp.png
```

Recommended format:

* PNG
* Transparent background
* 256×256 pixels
* Centered artwork

The embedded ECO opening book (`data/aperturas.json`, GPLv3, from the
kochess plugin) can be overridden by placing your own file at
`kindlechess.sdr/data/aperturas.json`.

---

## Exported Files

Game data is stored next to the executable:

```text
/mnt/us/Documents/kindlechess.sdr/data/
```

This includes:

* Autosaves (`save.txt`)
* Manual save slots (`slots/`)
* PGN exports (`games/`)
* Engine log (`engine.log`)
* App log (`kindlechess.log`)
* User settings (`settings.txt`)

---

## Credits

KindleChess is a fork of
[Tiger2911-KindleHB/Kindle-Chess](https://github.com/Tiger2911-KindleHB/Kindle-Chess).

This project would not exist without:

* **[Stockfish](https://stockfishchess.org/)** — the engine. Built for the
  Kindle from the official sources (GPLv3); see `licenses/`.
* **[casualkochess.koplugin](https://github.com/kbarni/casualkochess.koplugin)**
  — a KOReader chess plugin by kbarni. Source of the ECO opening book
  (`data/aperturas.json`, GPLv3) and of the "cburnett" piece artwork
  (originally drawn by Colin M. L. Burnett, GPLv2+); see `licenses/`.
* **[koxtoolchain](https://github.com/koreader/koxtoolchain)** and
  **[Kindle SDK](https://github.com/KindleModding/kindle-sdk)** — the
  toolchain that makes native Kindle development possible.
* The **KOReader** community for proving that good chess apps belong on
  E Ink readers.

## Project Goals

KindleChess aims to provide the best native chess experience available for jailbroken Kindle devices by focusing on:

* Simplicity
* Performance
* Readability
* Offline functionality
* Long battery life
* Community customization

---

## Disclaimer

KindleChess is an unofficial community project and is not affiliated with Amazon, Kindle, Stockfish, Chess.com, or any other chess platform.

Use at your own risk on jailbroken devices.

---

## License

KindleChess itself is released under the **GNU General Public License
version 3** (see `LICENSE`), because the binary embeds Stockfish, which is
GPLv3-licensed.

Component licenses:

| Component | License |
| --- | --- |
| KindleChess source | GPLv3 |
| Stockfish engine | GPLv3 (`licenses/Stockfish-GPLv3-Copying.txt`) |
| "cburnett" chess pieces (Colin M. L. Burnett) | GPLv2+ |
| Opening book `data/aperturas.json` | GPLv3 (via casualkochess.koplugin) |

