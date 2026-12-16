# Importing settings from InputLeap or Barrier

Quantum vKVM keeps its own settings and never changes another program's files
on its own. It can import an InputLeap or Barrier install when you choose to:

- **On first start**, if one is found, it asks whether to import it.
- **Any time later**, from the main menu: *Import from InputLeap or Barrier...*
  Quantum vKVM restarts to do the import.

An import copies:

- the GUI settings: screen name, server or client mode, server address, server
  layout, hotkeys, and the other options;
- the SSL certificate, so computers that already trust this one keep trusting it;
- the trusted fingerprints, meaning the servers and clients you already accepted.

It **replaces** the current Quantum vKVM settings, certificate and trusted
fingerprints.

## Backup

Before an import changes anything, the old settings and folders are packed into
a small zip file:

- Linux: `~/.config/QuantumvKVM/Backups/<InputLeap|Barrier>-backup-<date>-<time>.zip`
- Windows: `%LOCALAPPDATA%\QuantumvKVM\Backups\...`
- macOS: `~/Library/Application Support/QuantumvKVM/Backups/...`

It holds:

- `settings.ini`: a copy of the settings, also from the Windows registry;
- `folder1/`, `folder2/` and so on: the old folders, without log files;
- `locations.txt`: where each part came from.

If the backup can't be written, nothing is imported or deleted. The message
after the import shows where the backup was saved.

If you tick *Delete the old files and settings after importing them*, a warning
lists exactly what will be deleted, and you must confirm it. The old files are
deleted only if the whole import worked. After that, the old program, if still
installed, starts with no settings, a new certificate and no trusted computers.
Only the backup can bring them back.

## What it looks for

`~` is your home folder. On Linux, `$XDG_CONFIG_HOME` (default `~/.config`) and
`$XDG_DATA_HOME` (default `~/.local/share`) are used when they are set.

### InputLeap

| System | Settings | Folder (certificate, fingerprints) |
| --- | --- | --- |
| Linux | `~/.config/InputLeap/InputLeap.conf` | `~/.config/InputLeap/` and, from versions before 3.0, `~/.local/share/InputLeap/` |
| Windows | Registry `HKEY_CURRENT_USER\Software\InputLeap\InputLeap` | `%LOCALAPPDATA%\InputLeap\` |
| macOS | `~/Library/Preferences/com.InputLeap.InputLeap.plist` | `~/Library/Application Support/InputLeap/` |

### Barrier

| System | Settings | Folder (certificate, fingerprints) |
| --- | --- | --- |
| Linux | `~/.config/Debauchee/Barrier.conf` | `~/.local/share/barrier/` and `~/.config/barrier/` |
| Windows | Registry `HKEY_CURRENT_USER\Software\Debauchee\Barrier` | `%LOCALAPPDATA%\Barrier\` |
| macOS | `~/Library/Preferences/com.Debauchee.Barrier.plist` | `~/Library/Application Support/barrier/` |

### Inside each folder

- `SSL/InputLeap.pem` (InputLeap) or `SSL/Barrier.pem` (Barrier): the certificate
- `SSL/Fingerprints/Local.txt`: this computer's own fingerprint
- `SSL/Fingerprints/TrustedServers.txt`: servers this client accepted
- `SSL/Fingerprints/TrustedClients.txt`: clients this server accepted

Deleting removes each **whole folder** listed above, including anything else in
it, such as log files. On Linux this also covers InputLeap's settings file.
Settings are removed from the registry on Windows, or the settings file is
deleted on Linux and macOS.

## What it never imports or deletes

- A server configuration file you saved yourself (*Use existing configuration*).
  The import keeps pointing to it where it is.
- Windows service data in `%PROGRAMDATA%\InputLeap\` and `%PROGRAMDATA%\Barrier\`.
- Log files you placed elsewhere.

## Where Quantum vKVM keeps its own

Everything is in one folder:

| System | Folder |
| --- | --- |
| Linux | `~/.config/QuantumvKVM/` |
| Windows | `%LOCALAPPDATA%\QuantumvKVM\` |
| macOS | `~/Library/Application Support/QuantumvKVM/` |

The portable Windows version uses its own folder, next to `qvkvm.exe`, instead.

It contains:

- `QuantumvKVM.conf`: all settings. It's a plain text file, and on Windows it
  replaces the registry. The server (`qvkvms`) and client (`qvkvmc`) read
  their settings from it too: the GUI starts them with `--settings`, not with
  the settings on the command line.
- `server.conf`: the server layout, in the server's own format, written by
  the GUI each time it starts the server (unless you chose your own
  configuration file).
- `SSL/QuantumvKVM.pem`: the certificate.
- `SSL/Fingerprints/`: `Local.txt`, `TrustedServers.txt`, `TrustedClients.txt`.
- `qvkvm.log`: the default log file, when logging to a file is on.
- `Backups/`: zip backups made by imports.
- `ScreenSaverPassword-<computer>-<account>.restore` (Windows), only while a
  client has the screen saver password turned off: if the client is killed
  instead of quitting, its next start turns the password back on. It holds no
  password, only how Windows stores that setting.

On Windows the background service also keeps its own settings (which program
it starts and for which profile folder, whether it runs elevated, its log level
and log file) in
`%PROGRAMDATA%\QuantumvKVM\service.conf`, next to its log `qvkvmd.log`. That
folder can only be changed by administrators, because the service starts
whatever command is written there. Quantum vKVM stores nothing in the registry.

## Removing the old installs

After importing, the scripts in [`scripts/`](../scripts/README.md) remove what
InputLeap and Barrier left on Windows and Linux. They only list what they found
unless you run them with `-Apply` / `--apply`.
