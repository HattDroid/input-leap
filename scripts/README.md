# Scripts

Helper scripts for building, uninstalling and cleaning up. Run them from the
top of the source tree, as shown below; the build scripts also work when
started from somewhere else.

| Script | Platform | What it does |
| --- | --- | --- |
| [`clean_build.sh`](clean_build.sh) | Linux, macOS | Fresh build in `build/` |
| [`clean_build.ps1`](clean_build.ps1) | Windows | Fresh build and Windows installer |
| [`linux-uninstaller.sh`](linux-uninstaller.sh) | Linux | Removes a Quantum vKVM installed from source |
| [`remove-old-inputleap-barrier.ps1`](remove-old-inputleap-barrier.ps1) | Windows | Removes what InputLeap and Barrier left behind |
| [`remove-old-inputleap-barrier.sh`](remove-old-inputleap-barrier.sh) | Linux | Removes what InputLeap and Barrier left behind |

## Building

### `clean_build.sh`

```sh
scripts/clean_build.sh
```

Updates the Git submodules, deletes the build folder and builds from scratch
with CMake (Ninja when it is installed). Settings through environment
variables:

- `B_BUILD_TYPE`: `Debug` (default) or `Release`
- `B_BUILD_DIR`: build folder, `build` by default
- `B_CMAKE_FLAGS`: extra CMake options, e.g. `-DQVKVM_BUILD_LIBEI=ON` for Wayland
- `B_CMAKE`: the CMake program to use

A `build_env.sh` at the top of the source tree, if there is one, is read first
for local settings. It is ignored by Git.

### `clean_build.ps1`

```powershell
powershell -ExecutionPolicy Bypass -File scripts\clean_build.ps1
```

Downloads the Bonjour SDK (checked against its known SHA-256), builds a
Release with Visual Studio 2019 or 2022 (any edition),
installs into `build\qvkvm-install` and makes the installer with Inno Setup.
It needs CMake, OpenSSL, Qt and Inno Setup; the comments at the top of the
script list how to install them. Settings through environment variables:
`B_BUILD_TYPE` (`Release` by default), `B_QT_MAJOR_VERSION` (`6` by default)
and `B_QT_ROOT` (found under `C:\Qt` by default).

## Uninstalling a source install

```sh
scripts/linux-uninstaller.sh [prefix]
```

Removes the files `cmake --install` put in place. Give the same prefix that
was used for the install; it is `/usr/local` by default. Settings,
certificates and trusted computers in `~/.config/QuantumvKVM` are kept, and
files that belong to a distribution package are skipped (remove those with the
package manager). It lists the files and asks before removing them, using
`sudo` when the files need it.

## Removing old InputLeap and Barrier installs

Once you have [imported your old settings](../doc/importing-old-settings.md),
these scripts remove what InputLeap and Barrier left behind. Quantum vKVM is
not touched.

They are careful by default: run without options, they only **list** what they
found. Check the list, then run them again with `-Apply` / `--apply` to delete.

### Windows

From a PowerShell opened as administrator:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\remove-old-inputleap-barrier.ps1
powershell -ExecutionPolicy Bypass -File scripts\remove-old-inputleap-barrier.ps1 -Apply
```

It removes:

- the `InputLeap` and `Barrier` services, and their running programs
- their firewall rules
- Barrier's entry in the list of installed programs, after running its own
  uninstaller
- the registry keys `HKCU\Software\InputLeap`, `HKCU\Software\Debauchee`,
  `HKLM\SOFTWARE\InputLeap` and `HKLM\SOFTWARE\Barrier`
- autostart entries that start them
- their folders in Program Files, `%LOCALAPPDATA%`, `%APPDATA%` and
  `%ProgramData%`
- their shortcuts in the Start menu, the Startup folder and on the desktop

Quantum vKVM's installer shares its ID with InputLeap's, so that entry in the
list of installed programs is never removed. A Program Files folder that holds
`qvkvm.exe` (an early Quantum vKVM that was installed into InputLeap's folder)
is skipped; reinstall Quantum vKVM to move it, then run the script again.

### Linux

As your normal user, not with `sudo`:

```sh
bash scripts/remove-old-inputleap-barrier.sh
bash scripts/remove-old-inputleap-barrier.sh --apply
```

It removes:

- the running `input-leap*` and `barrier*` programs
- the `input-leap` and `barrier` packages (apt, dnf, zypper, Flatpak or Snap)
- their programs, menu entries, icons and manual pages under `/usr/local`
- `~/.config/InputLeap`, `~/.config/barrier`, `~/.config/Debauchee`,
  `~/.local/share/InputLeap`, `~/.local/share/barrier` and the Flatpak data
  folders
- autostart entries that start them

It asks for `sudo` only to remove a package or a file under `/usr/local`.

Configuration files you saved yourself, such as a `barrier.sgc`, are not
deleted by either script.
