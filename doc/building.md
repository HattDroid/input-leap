# Building Quantum vKVM

The release packages are built by the GitHub Actions workflows in
`.github/workflows` (`release.yml` builds and tests everything when a version
tag is pushed). The steps below are what those workflows do, so they are known
to work.

## What you need

- CMake 3.21 or newer and a C++17 compiler
- Qt 6.2 or newer (Qt 5.9 or newer also works, but releases use Qt 6), with
  its Core, Widgets and Network modules and the Linguist tools
- OpenSSL 1.1.1 or newer
- Git, to fetch the submodules

On Linux and the BSDs also:

- `pkg-config`
- the X11 libraries: X11, Xext, Xi, Xtst, Xinerama, Xrandr, ICE and SM
- Avahi's `dns_sd` compatibility library

For Wayland support also `libei` 0.99.1 or newer, `libportal`, `xkbcommon`
and GLib/GIO.

## Linux

### Debian and Ubuntu

```sh
sudo apt install cmake g++ git ninja-build pkg-config \
    libavahi-compat-libdnssd-dev libssl-dev \
    libxinerama-dev libxrandr-dev libxtst-dev libxkbcommon-dev libice-dev libsm-dev libgl-dev \
    libglib2.0-dev qt6-base-dev qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools \
    libgtest-dev libgmock-dev
```

For Wayland also install `libei-dev libportal-dev`. Those are only recent
enough on Ubuntu 26.04 and Debian 13; the packages for Ubuntu 22.04 and 24.04
and Debian 12 are built for X11 only.

### Fedora and openSUSE

The build dependencies are the `BuildRequires` lines of
`dist/rpm/qvkvm.spec.in`:

```sh
# Fedora
sudo dnf install git ninja-build rpm-build \
    'pkgconfig(avahi-compat-libdns_sd)' cmake desktop-file-utils gcc-c++ \
    'pkgconfig(gmock)' 'pkgconfig(gtest)' 'pkgconfig(x11)' 'pkgconfig(xtst)' \
    'pkgconfig(xinerama)' 'pkgconfig(xrandr)' 'pkgconfig(ice)' 'pkgconfig(sm)' \
    'pkgconfig(openssl)' 'pkgconfig(Qt6Core)' 'pkgconfig(Qt6Widgets)' \
    'pkgconfig(Qt6Network)' 'pkgconfig(Qt6Linguist)' make \
    'pkgconfig(libei-1.0)' 'pkgconfig(libportal)'
```

On openSUSE use `sudo zypper install` with the same list, and `ninja`
instead of `ninja-build`.

### Building

```sh
git submodule update --init --recursive
cmake -B build -DCMAKE_BUILD_TYPE=Release   # add -DQVKVM_BUILD_LIBEI=ON for Wayland
cmake --build build --parallel
```

`scripts/clean_build.sh` does the same from a fresh build directory (a Debug
build unless `B_BUILD_TYPE` says otherwise). It uses Ninja when it's
installed.

The tests are built by default (`-DQVKVM_BUILD_TESTS=OFF` turns them off);
run them with `ctest --test-dir build`.

## Windows

What the release uses:

- Visual Studio 2022 (the "Desktop development with C++" workload)
- Qt 6.6 for MSVC 64-bit, from the Qt online installer
- OpenSSL, as installed on GitHub's Windows build machines
- the Bonjour SDK, for `dnssd.lib`: the release uses the
  [mDNSResponder build by nelsonjchen](https://github.com/nelsonjchen/mDNSResponder/releases/tag/v2019.05.08.1)
  (`x64_RelWithDebInfo.zip`); set `BONJOUR_SDK_HOME` to where it's unpacked
- Inno Setup 6, only to make the installer

```powershell
git submodule update --init --recursive
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release `
      -DDNSSD_LIB="$env:BONJOUR_SDK_HOME\Lib\x64\dnssd.lib" -DCMAKE_INSTALL_PREFIX=qvkvm-install
cmake --build build --config Release --target install
```

`scripts/clean_build.ps1` does the same from a fresh build directory, and
downloads and checks the Bonjour SDK itself.

## macOS

macOS builds, but hasn't been tested on a real Mac yet. What the release uses:

- Xcode command line tools
- Qt 6.8, from the Qt online installer
- Ninja
- OpenSSL built as a universal (Intel and Apple Silicon) library by
  `.github/scripts/build-openssl-macos.sh`

```sh
git submodule update --init --recursive
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DOpenSSL_ROOT=/path/to/openssl -DCMAKE_OSX_DEPLOYMENT_TARGET=12 \
      -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DQT_DEFAULT_MAJOR_VERSION=6
cmake --build build --parallel
```

## FreeBSD

The release workflow checks that it builds on FreeBSD, with these packages:

```sh
pkg install cmake-core pkgconf git avahi-libdns \
    libSM libXinerama libXrandr libXtst libxkbcommon \
    glib ninja qt6-base qt6-tools qt6-declarative
```

then the commands from [Building](#building) above. No FreeBSD package is
published.
