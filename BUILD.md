# Building KindleChess

This document records the verified build workflow (macOS Apple Silicon +
Docker). There are two build types:

| Type | Purpose | Time |
| --- | --- | --- |
| **Native** (x86_64 in a container) | Quick compile check | ~2 min |
| **Cross ARM kindlehf** | Binary that runs on a real Kindle | first run ~20 min, later ~1 min |

Final output: `builddir_kindlehf/kindlechess` → packaged into `dist/`.

---

## 0. Requirements

- Docker. On Mac Apple Silicon, **always** run toolchain containers with
  `--platform linux/amd64` — the koxtoolchain ships x86_64 binaries.
- A reusable armv7 Stockfish binary from a previous build:
  `build/stockfish-armv7` (864 KB, classical eval, no NNUE). See section 3
  to build it from scratch.

---

## 1. Native build (compile check, cannot run the ARM GUI)

Used to catch compile errors after code changes:

```sh
docker run --rm -v "$PWD:/work" -w /work ubuntu:24.04 bash -c "
  apt-get update -qq && apt-get install -y -qq build-essential libgtk2.0-dev meson ninja-build python3
  meson setup builddir_native && meson compile -C builddir_native"
```

You can add Xvfb to run it and take screenshots (x86_64 binary):

```sh
apt-get install -y xvfb imagemagick openbox
Xvfb :99 -screen 0 1072x1448x24 &   # the exact Kindle PW12 resolution
DISPLAY=:99 openbox &                # a WM is needed for gtk_window_fullscreen
DISPLAY=:99 ./builddir_native/kindlechess &
DISPLAY=:99 import -window root shot.png
```

---

## 2. Cross build for the Kindle (kindlehf) — recommended

Use a **long-lived** amd64 container so the setup survives between runs.

### 2.1. Create the container (first time)

```sh
docker run -d --name kindlebuild64 --platform linux/amd64 --privileged \
  -v "$PWD":/work -v kindlebuild-tools:/root/x-tools \
  ubuntu:24.04 sleep infinity

docker exec kindlebuild64 bash -c "
  apt-get update -qq && apt-get install -y -qq \
    python3 make binutils meson ninja-build pkg-config zip curl file"
```

### 2.2. Install the koxtoolchain toolchain (first time)

```sh
docker exec kindlebuild64 bash -c '
  cd /root
  curl -fL --retry 3 -o kindlehf.tar.zst \
    "https://github.com/koreader/koxtoolchain/releases/download/2026.08/kindlehf.tar.zst"
  tar --zstd -xf kindlehf.tar.zst -C /root
  ls /root/x-tools/arm-kindlehf-linux-gnueabihf/'
```

You should see `meson-crosscompile.txt` inside.

### 2.3. Prepare the engine

Reuse a previously built engine (fastest):

```sh
docker cp build/stockfish-armv7 kindlebuild64:/root/stockfish-kindle
```

Or build Stockfish 15.1 armv7 classical yourself (no embedded NNUE — the
default net file is 108 MB):

```sh
docker exec kindlebuild64 bash -c '
  git clone --depth=1 --branch sf_15 https://github.com/official-stockfish/Stockfish.git /root/Stockfish
  cd /root/Stockfish/src
  sed -i "s|o\[\"Use NNUE\"\]              << Option(true, on_use_NNUE);|o[\"Use NNUE\"]              << Option(false, on_use_NNUE);|" ucioption.cpp
  export LDFLAGS="-static-libstdc++ -static-libgcc"
  make -j"$(nproc)" build ARCH=armv7 COMP=gcc EXTRACXXFLAGS="-DNNUE_EMBEDDING_OFF" \
    COMPCXX=/root/x-tools/arm-kindlehf-linux-gnueabihf/bin/arm-kindlehf-linux-gnueabihf-g++
  /root/x-tools/arm-kindlehf-linux-gnueabihf/bin/arm-kindlehf-linux-gnueabihf-strip stockfish
  install -m 0755 stockfish /root/stockfish-kindle'
```

### 2.4. Build the app

```sh
docker exec kindlebuild64 bash -c '
  TC=/root/x-tools/arm-kindlehf-linux-gnueabihf
  cd /work
  rm -rf builddir_kindlehf
  meson setup --cross-file $TC/meson-crosscompile.txt -Dengine=/root/stockfish-kindle builddir_kindlehf
  meson compile -C builddir_kindlehf
  $TC/bin/arm-kindlehf-linux-gnueabihf-strip builddir_kindlehf/kindlechess'
```

- Without `-Dengine=...` the binary still builds, but has no engine.
- The `unused parameter` warnings in `drawSettingsMain` are pre-existing;
  ignore them.

### 2.5. Verify the binary

```sh
docker exec kindlebuild64 bash -c '
  TC=/root/x-tools/arm-kindlehf-linux-gnueabihf
  B=/work/builddir_kindlehf/kindlechess
  $TC/bin/arm-kindlehf-linux-gnueabihf-readelf -h $B | grep -E "Class|Machine"
  # must print: ELF32 + ARM
  $TC/bin/arm-kindlehf-linux-gnueabihf-readelf -V $B | grep -oE "GLIBC_[0-9.]+" | sort -u
  # the highest must be GLIBC_2.17 or lower (the Kindle PW12 ships glibc 2.20)'
```

### 2.6. Package

```sh
docker exec kindlebuild64 bash -c '
  cd /work
  sh scripts/package-standalone.sh   # dist/kindlechess (single file) + documents.zip
  sh scripts/package-kual.sh         # dist/kindlechess-kual.zip'
```

Artifacts in `dist/`:

| File | Meaning |
| --- | --- |
| `kindlechess` | **Single file** to copy to the Kindle (`/mnt/us/Documents/`) — engine + 3 piece sets + opening book embedded |
| `kindlechess.sh` | Launcher fallback when `/mnt/us` is mounted noexec |
| `kindlechess-documents.zip` | Folder bundle (run `sh start.sh`) |
| `kindlechess-kual.zip` | KUAL bundle |

### 2.7. Smoke test the ARM binary (no Kindle needed)

An arm64 container (debian trixie) runs the real armhf binary through the
native compat layer:

```sh
docker run --rm --platform linux/arm64 -v "$PWD":/work --entrypoint bash \
  debian:trixie -c '
  dpkg --add-architecture armhf && apt-get update -qq
  apt-get install -y -qq libgtk2.0-0t64:armhf libgcc-s1:armhf xvfb imagemagick matchbox-window-manager
  Xvfb :99 -screen 0 1072x1448x24 & sleep 2
  DISPLAY=:99 matchbox-window-manager -use_titlebar no & sleep 2
  DISPLAY=:99 /work/dist/kindlechess & sleep 8
  DISPLAY=:99 import -window root /work/shot.png'
```

Also verify: `/tmp/kindlechess-stockfish` was extracted and
`kindlechess.sdr/data/save.txt` + `engine.log` were created next to the
binary.

---

## 3. One-step build (scripts/build-docker.sh)

`scripts/build-docker.sh` does everything (toolchain + SDK + Stockfish +
app) in one container. On Apple Silicon:

```sh
docker run --rm --platform linux/amd64 --privileged -v "$PWD":/work \
  -v kindlechess-cache:/cache -v kindlechess-root:/root \
  ubuntu:24.04 bash /work/scripts/build-docker.sh
```

- The `/cache` volume keeps the toolchain tar.zst + firmware SDK for fast
  reruns.
- The `/root` volume keeps the extracted toolchain + `/root/stockfish-kindle`.
- If a toolchain binary fails with `rosetta error: failed to open elf`, the
  `--platform linux/amd64` flag is missing (the container runs arm64).

---

## 4. Assets — embedded into the binary

All assets are embedded at build time by `scripts/gen-embedded-assets.py`
(a meson `custom_target` generates `src/embedded_assets.cpp` — this file is
not committed):

| Asset | Source | Note |
| --- | --- | --- |
| `stockfish` | `-Dengine=/root/stockfish-kindle` | extracted to `/tmp` at runtime |
| `pieces/default/*.png` | `Pieces/*.png` | the Classic set (line art) |
| `pieces/cburnett/*.png` | `Pieces/cburnett/*.png` | the **default** set, rendered from SVG |
| `pieces/custom/*.png` | `Pieces/custom/*.png` | the Detailed set |
| `data/aperturas.json` | `data/aperturas.json` | ECO opening book (80 entries) |
| `data/lessons.json` | `data/lessons.json` | training exercises (Vietnamese) |

Re-render the cburnett set from SVG (needs `pip install cairosvg`):

```sh
python3 scripts/render-piece-set.py --src Pieces/svg --out Pieces/cburnett --size 256
```

The SVG sources (`Pieces/svg/`, GPLv2+, Colin M. L. Burnett via the
kochess plugin) are committed to the repo; the PNGs are rendered and
committed, they are not rendered during the build.

---

## 5. Interactive simulator (manual testing on Docker)

Run the app in a container and **click it directly with the mouse** in a
browser — no Kindle needed, exact 1072x1448 (PW12) resolution, and the test
data lives inside the container:

```sh
sh scripts/interactive-sim.sh          # start (or restart) the app
sh scripts/interactive-sim.sh rebuild  # recompile after source changes
sh scripts/interactive-sim.sh shell    # bash inside the container
```

Open **http://localhost:7900** in the browser → press **Connect** → mouse
clicks act as taps. (Ports taken by another simulator? Run
`PORT_VNC=5901 PORT_WEB=7901 sh scripts/interactive-sim.sh`.) A VNC client
works too: `localhost:5900`.

- On Apple Silicon the container runs **native arm64** (fast); Intel hosts
  run amd64.
- The script installs **Ubuntu's Stockfish** into the container and points
  `KINDLECHESS_ENGINE` at it, so engine moves, hints and the evaluation
  line all work (stronger than the Kindle build — still limited by the Elo
  setting).
- Test data lives in `/root/kindlechess-home` inside the `kindlesim`
  container — delete the container to reset.
- App log: `docker exec kindlesim cat /root/sim/app.log`.
- Default zoom is 0.55; change with
  `SIM_SCALE=0.8 sh scripts/interactive-sim.sh` (or the noVNC sidebar →
  Scaling → Local scaling).

---

## 6. Common mistakes

1. **Forgetting `--platform linux/amd64`** on Mac Apple Silicon → the
   toolchain does not run (`rosetta error`). arm64 containers are only
   useful for the smoke-test step.
2. **`apt-get install` fails with "Unable to locate package"** → run
   `apt-get update` first in a freshly created container.
3. **`ERROR: File /root/stockfish-kindle does not exist`** → a new
   container/volume has no engine → `docker cp build/stockfish-armv7 ...`
   (section 2.3).
4. **Xvfb is not fullscreen** (small window, broken layout) → a window
   manager is missing; run `openbox` (native) or
   `matchbox-window-manager` (ARM) before starting the app.
5. **The `fs` module in meson** → unusable with meson 1.3; this repo uses
   `run_command(python, ...)` to filter existing files — do not change that.
