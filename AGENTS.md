# AGENTS.md — quick guide for working on KindleChess

Native C++/GTK2 chess app for jailbroken Kindles (Paperwhite 12, 1072x1448).
Detailed docs: `README.md` (usage/features), `BUILD.md` (build, packaging,
simulator, common mistakes), `backlog.md` (planned work).

## Everyday commands

```sh
# Native x86 build + smoke test (Docker, ubuntu:24.04)
sh scripts/build-docker.sh

# Cross-ARM build for the Kindle + single-file package
# (long-lived container with the koxtoolchain, see scripts/build-docker.sh
# and BUILD.md section 2)
docker exec <build-container> bash -c 'cd /work && meson compile -C builddir_kindlehf'
sh scripts/package-standalone.sh   # -> dist/kindlechess (copy to the Kindle)

# Interactive simulator (click the app in a browser, no Kindle needed)
sh scripts/interactive-sim.sh
```

## Simulator (interactive testing)

Start the long-lived container `kindlesim` and open the app in a browser:

```sh
sh scripts/interactive-sim.sh          # start (or restart) the app
sh scripts/interactive-sim.sh rebuild  # recompile after source changes
sh scripts/interactive-sim.sh shell    # bash inside the container
```

Open **http://localhost:7900** → press **Connect** → mouse clicks act as taps.
A native Stockfish is installed in the container automatically
(`KINDLECHESS_ENGINE` points at it), so engine moves, hints and the
evaluation line all work. On Apple Silicon the container runs native arm64.

### Start the simulator FRESH (factory reset)

All test data (profiles, saved games, settings) lives **inside the
container** at `/root/kindlechess-home`. Delete the container and let the
script recreate everything:

```sh
docker rm -f kindlesim                 # wipe container + all test data
sh scripts/interactive-sim.sh          # recreate: apt deps + rebuild + launch
```

The first start after a wipe installs the apt packages again (GTK2, Xvfb,
x11vnc, novnc, stockfish) — a few minutes. Only the repo is mounted
(`/work`); nothing else on the host changes.

### Ports already in use

The defaults are 5900 (VNC) / 7900 (web). If another simulator (e.g. the
sudoku project) owns them, start on free ones:

```sh
PORT_VNC=5901 PORT_WEB=7901 sh scripts/interactive-sim.sh
# then open http://localhost:7901
```

### Gotchas

* `docker exec` sessions kill their whole process tree on exit (Docker
  Desktop/cgroup behaviour). To run the app headless in a container
  (Xvfb + app + xdotool clicks + `import` screenshots) do everything in
  **ONE** `docker exec ... bash -c '...'` call.
* In amd64/Rosetta containers Xvfb crashes with a MIT-SHM assertion —
  start it with `Xvfb :99 -screen 0 1072x1448x24 -extension MIT-SHM`.
* `pkill -f kindlechess` can match the wrapping bash command itself; use
  `pkill -x kindlechess`.
* Board pixel math for xdotool clicks: boardX=20, boardY=90 (toolbar ~90px),
  cell=129 at 1072x1448; click the **centre** of a square, not its edges.
* Test hooks: `KINDLECHESS_TEST_OPEN=settings|hint|picker|keyboard|train|
  trainsolve|trainwrong|trainseq|trainwrongseq|history|resign|resigndo|
  gameover` open a state right after startup (see `main.cpp`).
* The simulator build has **no embedded engine** — always launch with
  `KINDLECHESS_ENGINE=/usr/games/stockfish` (the script does this).
