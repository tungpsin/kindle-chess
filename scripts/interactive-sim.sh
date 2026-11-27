#!/bin/bash
# Interactive KindleChess simulator inside Docker.
#
#   sh scripts/interactive-sim.sh            # start (or restart) the app
#   sh scripts/interactive-sim.sh rebuild    # recompile after source changes
#   sh scripts/interactive-sim.sh shell      # bash inside the container
#
# Then open http://localhost:7900 in a browser and press "Connect".
# The window is 1072x1448 — the exact Kindle Paperwhite 12 screen — and you
# can click/tap the app directly with the mouse. Game data persists in the
# container (/root/kindlechess-home) across restarts.
#
# On Apple Silicon the container runs natively (linux/arm64, fast); on Intel
# hosts it runs under linux/amd64.
set +e

NAME="${SIM_NAME:-kindlesim}"
# Overridable in case another simulator already uses these ports, e.g.
#   PORT_VNC=5901 PORT_WEB=7901 sh scripts/interactive-sim.sh
PORT_VNC="${PORT_VNC:-5900}"
PORT_WEB="${PORT_WEB:-7900}"
HOST_DIR="$(cd "$(dirname "$0")/.." && pwd)"
CMD="${1:-run}"
# Zoom of the simulated screen in the browser (1 = full Kindle size).
# Override: SIM_SCALE=0.8 sh scripts/interactive-sim.sh
SCALE="${SIM_SCALE:-0.55}"

case "$(uname -m)" in
  arm64|aarch64) PLAT="linux/arm64" ;;
  *)             PLAT="linux/amd64" ;;
esac

ensure_container() {
  if ! docker inspect "$NAME" >/dev/null 2>&1; then
    echo "Creating container $NAME ($PLAT)..."
    docker run -d --name "$NAME" --platform "$PLAT" \
      -p 127.0.0.1:$PORT_VNC:5900 -p 127.0.0.1:$PORT_WEB:7900 \
      -v "$HOST_DIR:/work" \
      ubuntu:24.04 sleep infinity >/dev/null
  fi
  docker start "$NAME" >/dev/null 2>&1 || true
}

install_deps() {
  docker exec "$NAME" bash -c '
    export DEBIAN_FRONTEND=noninteractive
    need=0
    dpkg -s libgtk2.0-dev >/dev/null 2>&1 || need=1
    if [ "$need" = 1 ]; then
      for i in 1 2 3; do apt-get update -qq 2>/dev/null && break; sleep 5; done
      apt-get install -y -qq --no-install-recommends \
        build-essential libgtk2.0-dev libgtk2.0-0 meson ninja-build python3 \
        xvfb x11vnc novnc websockify openbox imagemagick xdotool \
        libgtk2.0-bin >/dev/null
    fi
    # Engine for the simulator (cheap if already installed)
    dpkg -s stockfish >/dev/null 2>&1 || \
      apt-get install -y -qq --no-install-recommends stockfish >/dev/null
    mkdir -p /root/sim /root/kindlechess-home
  '
}

build_app() {
  docker exec "$NAME" bash -c '
    cd /work
    meson setup builddir_sim >/dev/null 2>&1 || true
    if meson compile -C builddir_sim >/tmp/build.log 2>&1; then
      echo "build OK"
    else
      grep -E "error" /tmp/build.log | head -5
      echo "BUILD FAILED"
    fi
  '
}

launch() {
  docker exec -e SIM_SCALE="$SCALE" "$NAME" bash -c '
    cd /work
    pkill -x kindlechess 2>/dev/null
    pkill -x x11vnc 2>/dev/null; pkill -x websockify 2>/dev/null
    pkill -x openbox 2>/dev/null; pkill -x Xvfb 2>/dev/null
    sleep 1
    rm -f /tmp/.X99-lock; rm -rf /tmp/.X11-unix
    mkdir -p /tmp/.X11-unix; chmod 1777 /tmp/.X11-unix
    Xvfb :99 -screen 0 1072x1448x24 >/dev/null 2>&1 &
    sleep 1
    DISPLAY=:99 openbox >/dev/null 2>&1 &
    sleep 1
    export DISPLAY=:99
    export KINDLECHESS_HOME=/root/kindlechess-home
    unset KINDLECHESS_TEST_OPEN
    # A native Stockfish (Ubuntu package) so the engine plays in the simulator.
    SF="$(command -v stockfish || true)"
    [ -z "$SF" ] && [ -x /usr/games/stockfish ] && SF=/usr/games/stockfish
    if [ -n "$SF" ]; then
      export KINDLECHESS_ENGINE="$SF"
      echo "engine: $SF"
    else
      echo "warning: no stockfish found; engine disabled"
    fi
    ./builddir_sim/kindlechess >/root/sim/app.log 2>&1 &
    sleep 2
    # Serve a scaled framebuffer so the tall Kindle screen fits the browser.
    x11vnc -display :99 -forever -shared -nopw -quiet -scale "${SIM_SCALE:-0.55}" >/root/sim/vnc.log 2>&1 &
    websockify --web /usr/share/novnc 7900 localhost:5900 >/root/sim/ws.log 2>&1 &
    sleep 1
    echo "simulator up"
  '
}

case "$CMD" in
  rebuild) ensure_container; install_deps; build_app; launch ;;
  shell)   ensure_container; install_deps >/dev/null; docker exec -it "$NAME" bash ;;
  *)       ensure_container; install_deps; build_app; launch ;;
esac

echo
echo "=== KindleChess interactive simulator ==="
echo "  Browser : http://localhost:$PORT_WEB   (press Connect)"
echo "  VNC     : localhost:$PORT_VNC (no password)"
echo "  Zoom    : $SCALE  -> change with  SIM_SCALE=0.8 sh scripts/interactive-sim.sh"
echo "            (or in noVNC: left sidebar gear > Scaling > Local scaling)"
echo "  App logs: docker exec $NAME cat /root/sim/app.log"
echo "  Recompile after editing sources: sh scripts/interactive-sim.sh rebuild"
