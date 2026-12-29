#!/usr/bin/env sh
set -eu
cd "$(dirname "$0")"
case "${1:-pawn}" in
  nexus) config=configs/nexus-demo.cfg ;;
  pawn) config=configs/pawn-demo.cfg ;;
  lua) config=configs/lua-bundled-linux.cfg ;;
  dual) config=configs/dual-linux.cfg ;;
  core) config=configs/server.cfg ;;
  compat) config=configs/compat-demo.cfg ;;
  bridge) config=configs/bridge-demo.cfg ;;
  *) printf 'Usage: %s [nexus|pawn|lua|dual|core|compat|bridge]\n' "$0" >&2; exit 1 ;;
esac
if [ "$#" -gt 0 ]; then shift; fi
exec ./release/linux-x86_64/nexus-mp --config "$config" "$@"
