#!/bin/sh
# Runs on the build host.
set -e
export XPCTL_DIR=/var/lib/windows-xp
cd /root/webp-icl
SDK='C:\S60\devices\S60_5th_Edition_SDK_v1.0'
xpctl exec 'if not exist C:\work\webp mkdir C:\work\webp' >/dev/null
xpctl put src.pack 'C:\work\webp\src.pack'
sed 's/$/\r/' unpack.pl > unpack.crlf; xpctl put unpack.crlf 'C:\work\webp\unpack.pl'
sed 's/\r*$/\r/' guest.bat > guest.crlf; xpctl put guest.crlf 'C:\work\webp\guest.bat'
xpctl exec 'C:\work\webp\guest.bat'
mkdir -p out
rm -f out/webptest.exe out/webpcodec.dll out/webpcodec.rsc out/webpcodec.sis
xpctl get "$SDK\\epoc32\\release\\gcce\\urel\\webpcodec.dll" out/webpcodec.dll
xpctl get "$SDK\\epoc32\\release\\gcce\\urel\\webptest.exe" out/webptest.exe
xpctl get "$SDK\\epoc32\\data\\Z\\resource\\plugins\\webpcodec.rsc" out/webpcodec.rsc
xpctl get 'C:\work\webp\src\sis\webpcodec.sis' out/webpcodec.sis
