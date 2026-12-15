# Quantum vKVM

Quantum vKVM is an AI-maintained version of [InputLeap](https://github.com/input-leap/input-leap).
It aims to fix all of InputLeap's bugs and optimise everything it can, while
keeping it simple: one keyboard and mouse, several computers.

It works like a software KVM switch. Move the mouse off the edge of one screen
and it continues on the next computer, with the keyboard and clipboard
following it.

## Relationship to InputLeap

- Same network protocol and configuration file format, so it still talks to
  InputLeap peers.
- Its own names: the programs are `qvkvm` (GUI), `qvkvms` (server), `qvkvmc`
  (client) and `qvkvmd` (Windows service); settings and data live under
  `QuantumvKVM`. On first start it offers to import an InputLeap or Barrier
  setup (settings, certificate and trusted computers), and you can do it later
  from the menu. See [doc/importing-old-settings.md](doc/importing-old-settings.md).
  The Windows installer replaces the InputLeap service.
- What's different is the code: reliability fixes (clipboard, stuck modifier
  keys, drag and drop, disconnects, leaks, threading), lower memory and CPU use,
  and dead code removed.

The code is reviewed and changed with an AI assistant, and every build is tested
on real machines before it's marked good.

## Platforms

| Platform | Status |
| --- | --- |
| Windows 10 / 11 (64-bit) | Tested |
| Linux, X11 | Tested |
| Linux, Wayland (via `libei` / portal) | Supported; clipboard sharing not available |
| macOS | Code kept from InputLeap, not tested here |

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

`clean_build.sh` (Linux) and `clean_build.ps1` (Windows) do the same from a
fresh build directory. The GitHub Actions workflows build Windows installers
and Linux packages, and run the tests.

## Reporting bugs

Please open an issue on [the issue tracker](https://github.com/HattDroid/input-leap/issues)
and fill in the template. A log at DEBUG level or higher from both sides makes
problems much easier to fix.

## Licence and credits

Quantum vKVM is released under the GNU General Public License v2. See
[LICENSE](LICENSE).

It is built on the work of the InputLeap developers, the Debauchee Open Source
Group (barrier), Symless (Synergy), and Chris Schoeneman, Nick Bolton and
Volker Lanz.
