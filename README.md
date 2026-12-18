# Quantum vKVM

Quantum vKVM is an AI-coded and human-maintained version of [InputLeap](https://github.com/input-leap/input-leap).
It aims to fix all of InputLeap's bugs and optimise everything it can, while
keeping it simple: one keyboard and mouse, several computers, zero bug.

It works like a software KVM switch. Move the mouse off the edge of one screen, or press a shortcut
and it continues on the next computer, with the keyboard and clipboard
following it.

## Relationship to InputLeap

- Same network protocol and configuration file format, so it still talks to
  InputLeap peers.
- Its own names: the programs are `qvkvm` (GUI), `qvkvms` (server), `qvkvmc`
  (client) and `qvkvmd` (Windows service); settings and data live under
  `QuantumvKVM`. On first start it offers to import an InputLeap or Barrier
  setup (settings, certificate and trusted computers), and you can also do it later
  from the menu. See [doc/importing-old-settings.md](doc/importing-old-settings.md).
- The Windows installer replaces the InputLeap service.

### Why not Deskflow?

[Deskflow](https://github.com/deskflow/deskflow) is the other active descendant
of Synergy, and a good choice if you run recent systems. It follows new
releases of Qt and other libraries closely, so it often needs a newer
distribution, or a newer toolchain than the distribution ships, to build and
run.

In practice, Deskflow can't be built from the packages of older but
still-supported releases in wide use: it requires Qt 6.7, CMake 3.24 and
C++20, while Ubuntu 22.04 ships Qt 6.2 and CMake 3.22, and Ubuntu 24.04 and
Debian 12 ship Qt 6.4.

Quantum vKVM goes the other way: it builds with the compilers and libraries
that long-term-support systems already ship, with no extra repositories or
hand-built dependencies, so it runs on the machines people already have.
Packages for Ubuntu 22.04 and 24.04 and Debian 12 are published with every
release.

## What's fixed compared to InputLeap

Over 240 changes so far. The ones you are most likely to notice:

**Clipboard**
- Copy and paste no longer breaks or hangs when another program holds the clipboard on
  Windows, or when an X11 program doesn't answer, or for the countless other reasons
  why it broke before.
- Images are shared between Windows and Linux (as PNG or BMP), and the two sides agree
  on which image formats they can both use.
- Non-ASCII text (accents, non-latin alphabets) is no longer lost on Linux.
- Large clipboards and images arrive whole on X11 (INCR transfers, chunking,
  64-bit properties, BMP headers and palettes were all broken before).
- Windows uses the modern clipboard listener instead of the fragile viewer
  chain, and no longer doubles line ends or chokes on odd HTML and bitmaps.

**Keyboard and mouse**
- Modifier keys (Shift, Ctrl, Alt, Win) no longer get stuck on Windows.
- AltGr, the compose table, Unicode keys and keyboard-layout changes work
  correctly on X11.
- Diagonal scrolling isn't dropped, switching at the bottom edge works, and the
  cursor starts in the right place.
- Hotkeys survive a configuration reload.

**Connection and reliability**
- Computers reconnect after sleep: the server no longer stays stopped when it
  wakes up, and a connection that died during sleep is noticed and remade
  instead of hanging forever.
- The server keeps trying to listen after a failed bind instead of giving up.
- Disconnects, half-finished TLS handshakes and broken messages are handled
  cleanly instead of hanging or crashing.
- Dozens of crashes, deadlocks, race conditions and memory leaks fixed across
  the server, client, sockets, threads and event queue.

**Windows service**
- Start, Stop and Quit really start and stop the service and its programs.
- The Elevate settings ("Never", "As needed", "Always") behave as described.
- The keyboard hooks come back after the lock screen or a desktop switch.
- The firewall rule follows the server program, so a changed port works.

**Settings**
- No settings on command lines and nothing in the registry: everything is in
  one `QuantumvKVM.conf` in your profile folder, next to the server layout,
  certificate and trusted computers. The Windows service keeps its few
  settings in an administrator-only file in `%ProgramData%\QuantumvKVM`.
- Import from InputLeap or Barrier, with a backup made first.

**Performance**
- Less CPU when idle (no more waking every 25 ms on X11) and less copying of
  clipboard data, logs and network buffers.

**GUI**
- Fixes to the server layout grid, hotkey and action editing, the log window,
  cancelling dialogs, and Stop while connecting.

The full list is in the [commit history](https://github.com/HattDroid/quantum-vkvm/commits/master).
Every change since InputLeap, grouped with its commit ids: [doc/changes-from-inputleap.md](doc/changes-from-inputleap.md).

## Versions

Quantum vKVM releases start at **4.0.0**. Versions 3.0.3 and earlier are
InputLeap (and Barrier before it); see
[doc/release_notes/index.md](doc/release_notes/index.md).

Downloads are on the [releases page](https://github.com/HattDroid/quantum-vkvm/releases):
a Windows installer and a portable Windows zip, packages for Ubuntu, Debian, Fedora and openSUSE,
and an untested macOS disk image.

## Platforms

| Platform | Status |
| --- | --- |
| Windows 10 / 11 (64-bit) | Tested and improved from InputLeap |
| Linux, X11 | Tested and improved from InputLeap |
| Linux, Wayland (via `libei` / portal) | Supported; clipboard sharing not available |
| macOS | Fixed and improved like the others, builds on every change; untested on a real Mac |

### Help wanted: macOS and Wayland

Quantum vKVM is tested on Windows and on Linux with X11 only. **Contributors and
maintainers are needed for macOS and for Wayland**: people who can build,
test and fix it there. On macOS the code got the same fixes as the other
systems (clipboard images and Unicode text, hotkeys, modifiers, leaks) and it
builds, but it is currently not tested on the Mac platform yet. On Wayland, input sharing works
but clipboard sharing still has to be written (through the desktop's clipboard
portal or the data-control protocol).
If you can help, please open an issue or a pull request.

## Usage

1. Install and run Quantum vKVM on every computer that will share the keyboard
   and mouse.
2. On the computer with the keyboard and mouse, choose **Server**.
3. Click **Configure server** and drag a screen onto the grid for each client.
   Each screen name must exactly match (case-sensitive) the name shown in that
   client's window.
4. On each client, choose **Client**, enter the server's IP address (or use
   auto configuration), and click **Start**.

The status line on each machine shows when it's running and connected.

- Scroll Lock on the server keeps the mouse on the current screen.
- To start with a saved configuration from the command line, use
  `qvkvms --config <path>`.
- To start the server or client from the command line with the GUI's
  settings, use `qvkvms --settings` or `qvkvmc --settings`. Options given as
  well override the settings.
- Example configurations are in [`doc/`](doc/).

### Portable Windows version

`Quantum_vKVM-X.Y.Z-windows-x64_portable.zip` runs without installing: unzip it
into any folder you can write to (a USB stick, your documents, not
`Program Files`) and start `qvkvm.exe`.

The `portable` file next to `qvkvm.exe` is what makes it portable. All its
files stay in that folder: `QuantumvKVM.conf`, the server layout
(`server.conf`), the certificate and trusted computers (`SSL\`) and the log.
Nothing is written to `%LOCALAPPDATA%`, `%ProgramData%` or the registry. Delete
the `portable` file to use the normal folders instead, like the installed
version.

Compared with the installer:
- There is no Windows service: the server or client runs as you, started by
  the window. So it can't control the sign-in and lock screens, or windows of
  programs running as administrator, and the Elevate setting isn't shown.
- No firewall rule is added: when you start a server, Windows may ask to
  allow `qvkvms.exe`, which needs an administrator.

## Building

You need CMake 3.21 or newer, a C++17 compiler, Qt 6 (or Qt 5), and OpenSSL.
On Linux you also need the X11 development libraries (Xtst, Xinerama, Xrandr,
ICE, SM) and Avahi's `dns_sd` compatibility library. For Wayland you also need
`libei` and `libportal`.

```sh
git submodule update --init --recursive
cmake -B build -DCMAKE_BUILD_TYPE=Release   # add -DQVKVM_BUILD_LIBEI=ON for Wayland
cmake --build build --parallel
```

`scripts/clean_build.sh` (Linux) and `scripts/clean_build.ps1` (Windows) do
the same from a fresh build directory. The GitHub Actions workflows build
Windows installers and Linux packages, and run the tests.

The [`scripts`](scripts/README.md) folder also has an uninstaller for source
installs on Linux, and scripts that remove what InputLeap and Barrier left
behind once you've imported their settings.

## Reporting bugs

Please open an issue on [the issue tracker](https://github.com/HattDroid/quantum-vkvm/issues)
and fill in the template. A log at DEBUG level or higher from both sides makes
problems much easier to fix.

## Licence and credits

Quantum vKVM is released under the GNU General Public License v2. See
[LICENSE](LICENSE).

It is built on the work of the InputLeap developers, the Debauchee Open Source
Group (barrier), Symless (Synergy), and Chris Schoeneman, Nick Bolton and
Volker Lanz.
