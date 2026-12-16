#!/bin/bash
# brace expansion below: bash, not sh (dash on Debian and Ubuntu)
ICNS_BASE=../dist/macos/bundle/QuantumvKVM.app/Contents/Resources
if ! which magick >/dev/null 2>&1; then
    echo "Need ImageMagick for this"
    exit 10
fi
cd "$(dirname "$0")" || exit $?
if [ ! -r qvkvm.png ]; then
    echo "Use inkscape (or another vector graphics editor) to create qvkvm.png from io.github.hattdroid.qvkvm.svg first"
    exit 10
fi
rm -rf work || exit $?
mkdir -p work || exit $?
for s in 16 24 32 48 64 128 256 512 1024; do
    magick convert qvkvm.png -resize "${s}x${s}" -depth 8 "work/${s}.png" || exit $?
done
# windows icon
magick convert work/{16,24,32,48,64,128}.png qvkvm.png qvkvm.ico || exit $?
# macos icon
png2icns "$ICNS_BASE/QuantumvKVM.icns" work/{16,32,256,512,1024}.png || exit $?
rm -rf work
echo Done
