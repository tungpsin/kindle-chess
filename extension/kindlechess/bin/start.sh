#!/bin/sh
# KUAL entry point. KUAL is optional; the standalone launcher lives in
# ../start.sh and can be run directly from a shell.
HERE="$(cd "$(dirname "$0")/.." && pwd)"
exec "$HERE/start.sh"
