#!/bin/sh
# Builds the plugin and its SIS file in the Windows XP guest of the build host, into build/.
set -e
cd "$(dirname "$0")/.."
HOST=${WEBP_BUILD_HOST:?Set WEBP_BUILD_HOST to user@host of the build host}
mkdir -p build
python3 tools/pack.py . build/src.pack src group compat libwebp sis tests
scp -q -o BatchMode=yes build/src.pack tools/unpack.pl tools/guest.bat tools/remote-build.sh "$HOST:/root/webp-icl/"
ssh -o BatchMode=yes "$HOST" 'sh /root/webp-icl/remote-build.sh'
scp -q -o BatchMode=yes "$HOST:/root/webp-icl/out/*" build/
