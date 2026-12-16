#!/bin/bash
# Builds one OpenSSL for both Intel and Apple Silicon Macs into $OPENSSL_DIR.
# Used by the macOS jobs of builds.yml and release.yml, which share the
# result through the cache "macos-openssl-universal-<version>-<macOS>": a
# cache saved by a master build is also found by the release of every tag.
#   OPENSSL_VERSION  version to build, e.g. 3.5.10
#   OPENSSL_SHA256   SHA-256 of its source archive, as OpenSSL publishes it
#   OPENSSL_DIR      where to install it
#   MIN_MACOS        oldest macOS it runs on, e.g. 12
set -euo pipefail

work=$(mktemp -d)
cd "$work"
curl -fsSLO "https://github.com/openssl/openssl/releases/download/openssl-$OPENSSL_VERSION/openssl-$OPENSSL_VERSION.tar.gz"
echo "$OPENSSL_SHA256  openssl-$OPENSSL_VERSION.tar.gz" | shasum -a 256 -c
tar -xf "openssl-$OPENSSL_VERSION.tar.gz"

# the compiler gets both architectures whenever OpenSSL asks for x86_64
cat > cc_universal <<'CC'
#!/bin/bash
if [[ $* == *-arch\ x86_64* ]] && ! [[ $* == *-arch\ arm64* ]]; then
  exec cc -arch arm64 "$@"
else
  exec cc "$@"
fi
CC
chmod +x cc_universal

cd "openssl-$OPENSSL_VERSION"
MACOSX_DEPLOYMENT_TARGET=$MIN_MACOS CC="$work/cc_universal" \
  ./Configure no-asm no-tests darwin64-x86_64-cc --prefix="$OPENSSL_DIR"
make -j"$(sysctl -n hw.ncpu)"
make install_sw
