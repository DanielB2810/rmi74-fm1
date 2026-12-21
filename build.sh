#!/bin/sh
# Fetch fm1-base (with felucca-bsp) at a pinned commit and build app/.
#   sh build.sh                  dev package: app/build/rmi74.fwsc
#   sh build.sh --release 0.1    release package: app/build/rmi74-0.1.fwsc
#   sh build.sh --host           simulator (needs only cc, Python 3.11+, Pillow)
set -e
cd "$(dirname "$0")"
BASE_COMMIT=290bd39f75600e425d662f7c448562bc080bf5a1
[ -d fm1-base/.git ] || git clone -q https://github.com/charlesvestal/fm1-base fm1-base
git -C fm1-base checkout -q "$BASE_COMMIT"
git -C fm1-base submodule update -q --init --recursive
python3 fm1-base/tools/build.py app "$@"
