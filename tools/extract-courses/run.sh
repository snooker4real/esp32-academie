#!/bin/sh
# Extrait les leçons FR d'esp-labs-web (lecture seule) vers site/content/courses-src.json
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$HERE/../../site/content
sg docker -c "docker run --rm -v $HOME/apps/esp-labs-web/src:/src:ro -v $HERE:/work -v $OUT:/out -w /work node:24-alpine sh -c 'npm i --no-save --silent esbuild@0.25 >/dev/null 2>&1 && npx esbuild extract.ts --bundle --platform=node --format=esm --outfile=/tmp/x.mjs --alias:@=/src --log-level=error && node /tmp/x.mjs'"
