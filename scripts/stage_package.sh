#!/bin/sh
# scripts/stage_package.sh FOLDER: lay out the release zip of v32opt in FOLDER (a new one), from what is built in bin/. Run it from the top of the
# sources. The release workflow and scripts/release-build.sh use it. The layout is that of the v32tools folder (/usr/local/Vircon32/v32tools, or
# C:\Program Files\Vircon32\v32tools), which the tools share:
#     v32opt[.exe], v32prof.py, v32srcmark.py, LICENSE
#     docs/v32opt/             README*.md, USAGE*.md, doc/*.md, and the manual page in each language
set -eu
[ $# = 1 ] && [ -f inc/v32opt.h ] || { echo "usage: scripts/stage_package.sh FOLDER (from the top of the sources)" >&2; exit 2; }
[ ! -e "$1" ] || { echo "stage_package: $1 exists already" >&2; exit 1; }
fail() { echo "stage_package: $*" >&2; exit 1; }
PKG=$1
DOCS=$PKG/docs/v32opt
mkdir -p "$DOCS/doc"
cp bin/v32opt* scripts/v32prof.py scripts/v32srcmark.py LICENSE "$PKG/"
cp README*.md man/*.1 "$DOCS/"
for f in USAGE*.md; do [ ! -f "$f" ] || cp "$f" "$DOCS/"; done
for f in doc/*.md; do [ ! -f "$f" ] || cp "$f" "$DOCS/doc/"; done
