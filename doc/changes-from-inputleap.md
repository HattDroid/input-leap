# Changes from InputLeap

Quantum vKVM started from InputLeap at commit `34a34fb2` (28 November 2025, "Merge pull request #2288 from prahal/fix-il-ei-reconnect").
This lists every commit made since then, up to `52e19d0a` (17 December 2026), grouped by what it was for. Each group starts with a short summary,
followed by its commits, oldest first. The commit ids are short hashes on the `master` branch.

Nothing here has been tested on a Mac yet. Windows and Linux (X11) are tested by hand; Wayland, Fedora, openSUSE and FreeBSD are built but not tested.

## Contents

- [Quantum vKVM: name, settings and import](#quantum-vkvm-name-settings-and-import) (13)
- [Clipboard: images and shared behaviour](#clipboard-images-and-shared-behaviour) (18)
- [Clipboard on Windows](#clipboard-on-windows) (15)
- [Clipboard on X11 (Linux and BSD)](#clipboard-on-x11-linux-and-bsd) (15)
- [Keyboard and stuck keys](#keyboard-and-stuck-keys) (30)
- [Mouse, scrolling and screen switching](#mouse-scrolling-and-screen-switching) (8)
- [Windows service and elevation](#windows-service-and-elevation) (19)
- [Screen savers](#screen-savers) (10)
- [Drag and drop](#drag-and-drop) (15)
- [Network, sockets and protocol](#network-sockets-and-protocol) (34)
- [Security](#security) (17)
- [Speed and memory](#speed-and-memory) (13)
- [Threads and crashes](#threads-and-crashes) (18)
- [Server](#server) (23)
- [Client](#client) (4)
- [Wayland (libei and portals)](#wayland-libei-and-portals) (9)
- [X11 screen](#x11-screen) (4)
- [GUI](#gui) (33)
- [Logging and the tray](#logging-and-the-tray) (14)
- [macOS](#macos) (4)
- [Installers, packages and scripts](#installers-packages-and-scripts) (12)
- [Builds and releases](#builds-and-releases) (28)
- [Documentation](#documentation) (14)
- [Tests](#tests) (8)
- [Code cleanup](#code-cleanup) (12)

## Quantum vKVM: name, settings and import

The project is renamed Quantum vKVM (programs qvkvm, qvkvms, qvkvmc, qvkvmd). All settings live in one file in the profile folder on every system, and the server and client read them from that file instead of the command line. The Windows service keeps its settings in a locked file, not the registry. InputLeap or Barrier settings are imported only when you ask for it, and the old ones are backed up first. The network protocol still says hello as Barrier, so InputLeap and Barrier computers can still connect.

- `6eb18e07` client: Windows resources still named the product Barrier
- `59ef379f` Rename the project to Quantum vKVM
- `dafecdab` Back up the old settings before importing them
- `3ca550de` gui: keep all settings in one file in the profile folder
- `2cb8a6be` win32: keep the service settings in a locked file, not the registry
- `0e0083f0` Read the settings from the settings file, not the command line
- `0cb0fa48` Windows installer: install into its own Quantum vKVM folder
- `38a232c0` Import: don't let one unreadable file stop the backup
- `3253d6d8` Quantum vKVM 4.0.0
- `e164f1c9` macOS: add the app bundle template lost in the rename
- `62a6154e` macOS: bundle identifier io.github.hattdroid.qvkvm
- `c16a51ac` Windows service: only the real profile folder in commands
- `9f9fcd2b` Settings file: combine escaped surrogate pairs

## Clipboard: images and shared behaviour

Images are copied between Windows, Linux and macOS as PNG, and the screens agree on an image format both sides understand. A clipboard is sent once and held once instead of being copied several times on the way. Sizes are checked when clipboard data is unpacked.

- `dce883ba` Clipboard: share images as PNG between Windows and Linux
- `2858f46b` Server: read the primary clipboard before leaving the primary screen
- `040eed8e` Clipboard: negotiate image formats between screens
- `5ea74dee` Clipboard: send the single Windows clipboard once
- `268a0340` Server: only mirror the selection when its data matches
- `debdbbd8` Clipboard: simplify the branch's changes
- `77b3785b` Server: keep a single clipboard's data once
- `8794860c` Clipboard: don't copy and marshall data that is already at hand
- `b4199493` Server: keep a clipboard received from a client once
- `55acb8ec` Clipboard: check sizes when unmarshalling, free formats while marshalling
- `e31f6778` ServerProxy: one no-op reply per batch, don't keep two copies of the clipboard
- `50846b68` Clipboard transfers: one keep alive per 512 KiB instead of per chunk
- `f963e3e3` Clipboard: move data that is added and no longer needed
- `aee52918` ClipboardChunk: reserve the announced size, refuse more than it
- `acb3323a` ClipboardChunk: keep the expected size per connection
- `426dd3fd` Server: reset options on reload, take clipboard data only from its owner
- `2663a12d` Fix clipboard tests: keep the 289-byte test text unchanged
- `5eb25c8c` macOS clipboard: images as PNG, Unicode text and HTML, one clipboard

## Clipboard on Windows

Windows uses the clipboard format listener instead of the old viewer chain, which a single misbehaving program could break. An unresponsive program that owns the clipboard no longer blocks switching screens, and how long to wait for it can be set. Text no longer gets double line ends, and broken or upside-down bitmaps and oversized PNGs are handled.

- `c0ab0423` Windows: use clipboard format listener instead of clipboard viewer chain
- `fa7514a8` Windows: one clipboard, no image decoding, less clipboard work
- `1fc699f1` Windows: keep the most recently changed X11 clipboard
- `a886755e` Windows: never block on unresponsive clipboard owners
- `ab8f08de` Windows: read PNG from the clipboard again
- `4b9940b5` Windows: make the wait for the clipboard owner configurable
- `ae65f3b9` Windows server: read the clipboard in the background
- `fab42a91` Windows: wait briefly for the clipboard before writing to it
- `f3b76126` Windows clipboard text: unlock empty text, don't double CRLF line ends
- `dd2854d5` Windows clipboard HTML: don't throw on a fragment offset past the end
- `04a1d690` Windows clipboard bitmap: handle top-down and broken images
- `dceb3f5d` Windows clipboard: wait a moment for a clipboard that just changed
- `e87da64d` MSWindowsClipboardPNGConverter: decode rows straight into the bitmap
- `edcaa355` Windows clipboard bitmap: bounds checks, bitfield masks, timeout clamp
- `b28890af` Windows clipboard PNG: no more than 1 GiB decoded

## Clipboard on X11 (Linux and BSD)

Large transfers (INCR) are chunked correctly. 32-bit properties are read whole on 64-bit systems. Non-ASCII text survives the STRING and text/plain formats. Transfers no longer block forever, and image/bmp keeps its palette and header.

- `7a946db6` X11: wait longer for clipboard targets the owner advertised
- `d1fbb482` X11 clipboard: wait on the connection, don't block forever mid-transfer
- `cd0c3f34` X11 clipboard BMP: correct pixel offset, don't throw on a bad one
- `6fd1f962` X11 clipboard: send the INCR size, fix property chunking and MULTIPLE
- `87a16208` X11: read all of a format 32 property on 64-bit systems
- `94f72023` X11 clipboard: move converted data into the reply
- `9aa1e015` XWindowsClipboard: convert received data once, check Motif item size
- `befa74c4` X11 image clipboard converters: refuse data shorter than the header
- `08083313` XWindowsScreen: drop a destroyed requestor's replies in every clipboard
- `2771ccc9` Document that XWindowsClipboardAnyBitmapConverter is unused
- `fe7c58c9` X11 clipboard: keep the palette, masks and full header of image/bmp
- `66c3ad0e` X11: fix INCR chunks of 16-bit replies, Next/Prev Group crash, stuck grab window
- `0ed75ea7` x11 clipboard: STRING and text/plain lost every non-ASCII character
- `3f95ae65` X11 clipboard: remove the unused any-bitmap converter, fix comments
- `071ceaf6` XWindowsClipboard: Motif format list, size cap, freed cache, zeroed notify

## Keyboard and stuck keys

Fixes for stuck modifier keys on Windows, where the hook's key state never resynced and a held modifier's auto-repeat was dropped. Characters outside the Basic Multilingual Plane (emoji) work. The X11 key map is rebuilt when the layout changes. Compose and AltGr fixes, and Korean and Japanese keys. Command, Option and the Windows key mean the same in hotkeys on every system.

- `6d9ad4d1` KeyState: mask the server's key id on release too
- `40dfb065` KeyState: don't wrap the repeat count around in fakeKeys()
- `642f16d1` KeyState: mask polled key buttons like every other index
- `49d76d84` KeyMap: no division by zero without groups, no group out of range
- `b1676332` XKBUtil: map Unicode keysyms to their character
- `3cc73f2d` MSWindowsKeyState: guard the layout group, keep non-BMP characters
- `bcf9a2f4` XWindowsKeyState: fix AltGr sensitivity test, check the keyboard mapping
- `44e870a4` MSWindowsScreen: send the guessed button of a key event without one
- `5ee8057c` KeyMap: log the group of a command key at DEBUG1
- `b9b8b255` XWindowsKeyState: size the X modifier table for the non-XKB mapping
- `c5484cf9` X11: rebuild the key map on XkbMapNotify too
- `38302253` KeyState: fix asciicircum and Adiaeresis in the compose table
- `3c70d415` inputleap: keep mapKey within the keymap's groups; logging wrapper forwards clipboard threading
- `05bdfa08` X11: use the key map's group wrapping for relative group changes
- `9880e1b7` win32: the hook's key state never resynced, leaving modifiers stuck
- `1507f1d2` win: only drop the autorepeat of a held modifier
- `cff07bab` Initialize the key tables and pass the barrier id as a guint
- `aa7c7a8a` macOS keyboard: layout leaks, unknown modifier keys, emoji
- `059296d0` Hotkeys: Command, Option and the Windows key mean the same everywhere
- `19703edc` macOS server: hotkeys with caps lock on, and only once
- `dc501248` macOS client: a modifier stays down while either of its keys is
- `80ab953b` macOS server: send characters outside the BMP as surrogates again
- `df643ae0` Windows: the Kana/Hangul key (VK_KANA) is Kana again
- `745242e4` macOS client: log a key that cannot be posted
- `84cd240c` MSWindowsKeyState: keyboard layout list in a vector
- `278f6bbd` MSWindowsHook: atomic shared state, Alt+numpad check
- `5127e40a` XWindowsKeyState: check the modifier map, keysym table in a vector
- `7f7374c6` XKBUtil: keysym table internal and read-only; XWindowsImpl leftover casts
- `cfcc22d5` X11: filtered key releases matched any key; unused clipboard atoms
- `ca6478bc` Key escapes: hex digits only; unused parameters

## Mouse, scrolling and screen switching

Diagonal scrolls are no longer dropped, on X11 or Windows. Switching at the bottom edge of a client works, and so do negative screen positions. On a client, the cursor starts at a sensible position.

- `9edf6e93` Server: fix waiting to switch at the bottom edge of a client screen
- `a211bb1e` XWindowsScreen: don't drop diagonal scrolls
- `d017e206` MSWindowsDesks: don't hang on an undelivered message, nor use a random cursor position
- `e5a6d487` MSWindowsScreen: set MouseKeys only while showing the cursor with it
- `c4bc0a68` Server and client: initial cursor position, stale timer and screen error handlers
- `c752fa5a` macOS screen: no input tap on clients, small wheel steps, leaks
- `6f49d912` macOS client: a double click is two clicks of the same button
- `efd2bcc6` MSWindowsDesks: diagonal scroll, negative positions, screen saver query

## Windows service and elevation

Stop and Quit really stop the server or client and the service, and Start starts them. Elevate set to "Never" never elevates, and "As needed" elevates only at the login and lock screens. The service runs only Quantum vKVM's own programs with the GUI's arguments, writes the user's log file with the user's rights, and closes its handles and threads properly.

- `33274bca` Windows service: make Elevate "Never" never elevate
- `726868c0` Windows service: really stop the server or client on Stop
- `8bec43f5` Windows service: elevate "as needed" only at the login and lock screen
- `858d604c` Windows: Stop and Quit also stop the service, Start starts it
- `1b1070ec` Windows service: close handles, stop the old process without polling
- `2a7755a0` ArchDaemonWindows: report a failed service delete, close service handles
- `05c5a349` IPC: send the elevate flag of commands, fix a start-up race of the log thread
- `351ffc0f` Windows service: close the Parameters registry key, don't close null keys
- `dd611c46` Keep the service log going when a command has no --log
- `a1f2fdbb` win: initialize the service state
- `afff3577` win: let the service watchdog threads end before deleting them
- `bb27a205` Windows service: notice a stop during its waits
- `4b235c92` Windows service: run only Quantum vKVM's own programs; user log files with user rights
- `35ac6a2a` Windows service: only the GUI's arguments; restore elevate as needed
- `4865e0ff` Fix the Windows build: service helpers before their first use
- `4b47ea32` Windows service: the server or client inherits only its output pipe
- `6f84a75b` MSWindowsWatchdog: command race, launch error, output without the service
- `f433fda2` Windows: service status, winsock start, name lookups
- `7a8e249b` Windows service: settings failures, stale log file, exit tidying

## Screen savers

Turning the screen saver off and back on no longer loses its saved settings or its password option, even when the client was killed. The X11 screen saver no longer watches the wrong window or reads unset values.

- `dfcd1f93` Windows: install the hooks again after a desktop switch
- `a04de6e5` XWindowsScreenSaver: read the right window, forget destroyed ones
- `d60ac12f` MSWindowsScreenSaver: let the desktop watcher be stopped
- `5b16b335` X11 screen saver: don't read uninitialized DPMS state when the query fails
- `c56b1579` win: keep the saved screen saver setting when deactivating it
- `c41b0746` macOS: screen saver process lookup, media key and drag leaks
- `5c6a737f` Windows: a killed client's screen saver password is turned back on
- `14eff8f8` Windows: the screen saver password note belongs to one computer and account
- `bf6028b5` MSWindowsScreenSaver: remove the unused process watcher, init the state reads
- `da6bebad` Screen savers: a second disable keeps the settings to restore; zeroed X events

## Drag and drop

Dropped files stay in the drop folder and never replace an existing file. File names with non-ASCII characters work, and one file is sent at a time. Threads are joined and freed. Nothing from memory is sent by mistake, and file data is ignored when drag and drop is off.

- `2a669ab7` Server: don't leak a copy of the drag-and-drop file list
- `2fe464e5` Drag and drop: keep received files in the drop directory, parse every file
- `1bb12b0c` MSWindowsDropTarget: read dropped file names where DROPFILES says
- `56e06506` Drag and drop: give the file-send thread its own copy of the file name
- `3d42c5a5` drag and drop: file names with non-ASCII characters
- `cd7fccf7` win: clean up drag and drop when the screen fails to open
- `1e19e202` Free the drag and drop threads and send one file at a time
- `14523b4e` Dropped files: never replace an existing file; Windows-safe names
- `07c3e6c6` MSWindowsScreen: drag send thread lifetime, button state, local key release
- `e293fb6c` MSWindowsDropTarget: check the dropped file data before reading it
- `6a1a3284` macOS: one dragged file, remove unused code; portal header cleanup
- `ea01f46f` Drag and drop: no heap contents sent, no crash on unreadable file
- `26bcafdd` File data is dropped when drag and drop is off
- `8d3c4406` Server: a disconnected client isn't deleted under the drag thread
- `9a693bdb` Client: drag information without a server connection is dropped

## Network, sockets and protocol

The server keeps retrying to listen after a bind failure, so computers reconnect after sleep. Data is sent right away instead of through another thread. A truncated or invalid message is treated as an error instead of being read past its end, and any socket read error disconnects. Several deadlocks and stalls in the socket multiplexer and name lookups are fixed.

- `d31b9073` Server: keep retrying to listen after any bind failure
- `b5ce6130` Sockets: send right away instead of through the multiplexer thread
- `31da4fe9` TLS: wait for what the handshake needs instead of sleeping
- `1e650f32` Unix sockets: don't allocate the poll list on every wakeup
- `265e0122` SocketMultiplexer: don't block forever on a lost unblock request
- `049c93c0` ClientListener: free connections whose secure accept failed
- `f3ba4c19` Sockets: don't take a read that would block for a disconnection
- `e19eb1c3` ServerProxy: treat a truncated message as a protocol error
- `67079938` IpcClientProxy: stop at an invalid message, disconnect once
- `8f7a310d` FingerprintDatabase: accept CRLF line ends and trailing blanks
- `3fb5424e` IpcServerProxy: stop at an invalid message
- `f2604df8` TCPSocket, SecureSocket: read 16 KiB at a time
- `09a2b43e` FileChunk: refuse more data than announced
- `7bc6bda8` Listen sockets: keep listening when accepting a connection fails
- `4498b487` ProtocolUtil: size a string argument as one argument
- `88bdbc27` ServerProxy: drop an incomplete option pair from the server
- `6ebead81` ArchNetworkBSD: report a hung up socket from poll
- `ee63bb91` ServerProxy: range check modifier mappings from the server
- `e6d296e5` NetworkAddress: compare unresolved addresses without dereferencing them
- `411d7e16` SecureSocket: ready only after the server check, failed context
- `1f754a33` IpcClient: disconnecting after a failed connect
- `97211816` Zeroconf: keep the socket descriptor whole
- `100b4781` ClientListener: don't crash when the listen socket can't be created
- `72d25450` Listen socket: don't deadlock the socket multiplexer on a poll error
- `657c0e9c` Unix: report name resolution errors by their getaddrinfo() code
- `85b239fd` Winsock: allocate resolved addresses the way they are freed, fix IPv6 any check
- `0e126a58` IPC: parse messages only once they have fully arrived
- `1cc2d72a` ArchNetworkBSD: drain the unblock pipe properly, create it only for its own thread
- `4cf01eab` net: report certificate generation failures; load the client certificate once per handshake
- `d1987dc1` Disconnect on any socket read error
- `0070d5a1` Oversized messages: stop buffering, client disconnects
- `58b1deca` Network: a key that failed to generate is freed; OpenSSL cleanup
- `60d7936e` Threads and name lookups: no null thread, no stalled sockets
- `124a11af` Windows: unblock events closed and freed properly

## Security

TLS 1.2 minimum. The private key and certificate files are readable only by their owner from the moment they are created. Connections that don't finish the handshake are dropped, at most 64 can wait for it, and client names are checked. Files and clipboard data from the other computer have size limits. Windows DLLs load from System32 only, and sockets and pipes aren't inherited by other programs. The GUI trusts a fingerprint or connection state only from its own log lines. Bonjour is downloaded from Apple's own page over HTTPS.

- `0194ae5c` SecureUtils: create the certificate file readable by its owner only
- `994a439a` GUI: send users to Apple's Bonjour download page instead of fetching an MSI over http
- `0409f1fc` TLS 1.2 minimum, private key file owner-only from creation, IPC log race
- `61fda56a` Server: drop connections that don't complete the handshake; strict port parsing
- `f31c7f3b` Windows: socket poll past 63 sockets; bounded buffers
- `db688687` Server: at most 64 connections waiting for the secure handshake
- `45ba7f04` Limit the size of files and clipboard data from the other computer
- `4afb1a5e` Windows: load sas.dll, ws2_32.dll and kernel32.dll from System32 only
- `83917d26` Profile folders: ignore relative XDG paths; delete only full paths
- `8677da08` Server: refuse client names that aren't printable or are over 255 bytes
- `af8d3da9` GUI: add a client found by zeroconf only with a valid screen name
- `86dea7d7` Unix: sockets and pipes are close-on-exec
- `15aecf0a` Windows: sockets and the read end of the output pipe aren't inherited
- `1d693fcd` GUI: take the peer fingerprint only from its own log line
- `ad006d91` GUI: connection state only from lines that start with its messages
- `bba3a83a` GUI: the certificate file is made readable by its owner only
- `9ba5b6eb` GUI: import backup owner-only, fingerprint folder failure handled

## Speed and memory

Faster event queue, socket buffers and message formatting. Filtered log messages cost nothing. On X11, the program sleeps until something happens instead of waking every 25 ms.

- `9435fe49` StreamBuffer: keep the bytes in one contiguous buffer
- `ecd2fd12` SocketMultiplexer: replace the hand-made locks with a mutex
- `74c916c4` EventQueue: store pending events in a vector instead of a map
- `de40fac5` ProtocolUtil: format messages on the stack, read strings in place
- `6259eb53` EventQueue: run timers under load, look up handlers once, fix a race
- `2f578dc5` Log: skip filtered messages before evaluating their arguments
- `c3dd39a4` X11: sleep until something happens instead of waking every 25 ms
- `00371607` EventQueue: fix the build
- `9719430b` this_thread_sleep: yield on zero, keep sub-millisecond timeouts
- `de5f675d` MSWindowsEventQueueBuffer: round wait timeouts up
- `630ef9de` EiEventQueueBuffer: round the wait timeout up
- `8d56c0b3` Unicode: stop at the last code point, append ASCII directly
- `3a7ac038` MSWindowsHook: post the hook's debug messages only when they're logged

## Threads and crashes

Thread reference counts are changed under a lock, exiting threads no longer race, and a signal without a handler no longer deadlocks. Various leaks and double locks are fixed.

- `37c4eddf` ArchMultithreadPosix: wake thread waits when the thread exits
- `79dadc07` PlatformScreenLoggingWrapper: actually leave the screen
- `3f3b4e9b` DataDirectories: don't fail on old profile copy errors, empty XDG vars
- `01ece65e` ArchSystemWindows: close the settings registry key after use
- `aff1ca8f` ArchMultithreadPosix: change thread ref counts under the lock
- `c780b240` ClipboardChunk, FileChunk: use (std::min) to avoid the Windows min macro
- `c27db54f` ArchMultithreadPosix: finish an exiting thread under the lock
- `6c3bd919` ArchMultithreadWindows: thread references under the lock, exit as on Unix
- `cb92fa00` ArchMiscWindows: clear the busy state for real, close process snapshots
- `ba46e480` ArchTaskBarWindows: change the receiver tables under their lock
- `6ee0499e` Task bar receivers: make lock() lock
- `a3601242` Log buffer: read it under a lock
- `cf0e7b0e` Unix: don't deadlock the signal thread on SIGINT/SIGTERM without a handler
- `5ca94eee` Windows: don't take the thread mutex twice in raiseSignal()
- `10389fbb` Windows: lock the dialog list shared with the task bar thread
- `227f1872` base: finally's moved-from action must not run
- `f07a4116` unix: free the thread object and unblock pipe of polling threads
- `84fc70f2` Free the app objects on every way out of runInner

## Server

Restarting after waking from sleep, a client that disconnects during a switch, and unsupported protocol versions no longer cause problems. Reloading the configuration keeps the listen address and takes the new hotkeys. A screen's own options override the global ones. Configuration errors are reported instead of being read as nonsense.

- `021e378b` Server config: write clipboardSharingSize as a number
- `e80f563d` Server: restart after waking up while still stopping for sleep
- `2e66b450` Server: drop a pending switch to a client that disconnects
- `af283888` Config, KeyMap: pass characters to ctype functions as unsigned char
- `160e2ff5` Config: accept a UTF-8 byte order mark, refuse an empty integer
- `fea8cedc` ImmuneKeysReader: accept Windows line ends and long lines
- `75c8e9ce` Server: don't crash on a client with an unsupported protocol version
- `52e71a57` Client/server apps: remove event handlers for the targets they were added for
- `7fd23a4c` Server: stop looking for a neighbor at a loop of unconnected screens
- `314fdcac` Server: take the hotkeys of a reloaded configuration
- `d5a646c7` ServerApp: keep the listen address on reload, refuse a reload without us
- `4ba10ef3` Key screen lists without a closing colon, known folder buffer on failure
- `a3c3913f` Server: drop a failed new client's proxy handlers, odd option lists
- `f12dbaeb` Server: tell a client why it's being disconnected again
- `a5daf552` Screen::setOptions: don't read past an odd-length options list
- `d374c480` Config: fix removeScreen's alias loop and an option error message
- `3fd554de` X11/Windows screens: don't read past an odd-length options list
- `3f6b37a0` Config: read back \u keys with 5 or 6 hex digits
- `9615c7f0` Initialize the expected file size and the client listener pointer
- `0f343633` server: ignore a repeated client accept instead of throwing
- `41e9d7c1` server: let a screen's own options override the global ones
- `457d9f09` Server app: screen handlers go with a screen that failed to start
- `a5f568bc` Server config: out-of-range numbers are errors

## Client

The server's options are read as pairs and its clipboard limit is applied. A client whose start fails is cleaned up. On macOS, the client no longer crashes while waiting for the event loop.

- `d94e8b96` Client: read the server's options as pairs, apply its clipboard limit
- `387279b3` Client: reset clipboard options on the server's reset; drop the secure-connected handler
- `4caaa81e` client: tear the client down with its screen when starting fails
- `4a62edec` macOS apps: no crash waiting for the event loop; client app tidying

## Wayland (libei and portals)

Reports the real screen size, reconnects properly, gives each hotkey its own id, and builds without the InputCapture portal.

- `8fcd8506` EiScreen: release scroll remainders with delete, also on removal
- `840ab1b7` PortalRemoteDesktop: free the previous restore token on reconnect
- `cfd1237d` EiKeyState: don't compile the keymap after a failed read
- `5e70485f` libei: give each hotkey its own id
- `8af83889` EiScreen: reconnect to EIS after the event loop, not inside it
- `9d1900a9` EiScreen: build without libportal InputCapture support
- `ff3786d0` ei: report the real screen size and reconnect the socket backend
- `743e89ee` libei: clean up a failed screen setup, close-on-exec pipe, null checks
- `3303d5f1` Portals: no use of a session that doesn't exist yet, close-on-exec socket

## X11 screen

Checks on X calls that can fail, a failed screen open undone completely, and no leaks from other extensions' events.

- `2c97328e` XWindowsScreen: free the data of other extensions' generic events
- `5cb18a14` x11: undo a failed screen open completely
- `2581a224` XWindowsEventQueueBuffer: close-on-exec pipe, checked creation, zeroed event
- `d82cb3e9` XWindowsScreen: checks on X calls that can fail, cursor freed, zeroed warp event

## GUI

One server or client process at a time, and Stop means stopped, also while connecting. Hotkey and action editing fixed, cancelling the server configuration no longer saves it, and the grid stays within range. Log lines are kept whole. Bonjour detection works on Qt 6, settings are saved at logout, there is a portable Windows mode, and the Wayland notice actually appears.

- `5f80fd4d` Windows GUI: fix Bonjour service detection in Qt6 builds
- `a938ce0c` GUI: make the Auto config checkbox control Bonjour in server mode too
- `00bf43d0` GUI: keep log lines whole, don't compile regexes per line
- `e7aba9a6` GUI: don't block on log messages from the service
- `dfdafa5f` GUI zeroconf: fix the environment variable on Windows, socket teardown
- `62291778` GUI AppConfig: keep the log level name in the table
- `9848d86f` GUI ServerConfig: stay inside the screen grid
- `36a2b161` GUI Screen: keep the modifier mapping of a screen moved in the grid
- `ef9eb836` GUI Action: keep name table indexes in range
- `fec62572` GUI KeySequence: escape keys with a meaning in the config file
- `8f1de857` GUI ActionDialog: don't crash on an action type without a button
- `5c703951` GUI ScreenSettingsDialog: check aliases before clearing the screen
- `ab13e83e` GUI SettingsDialog: enable the log file name when logging to a file
- `602c7108` GUI ScreenSetupView: don't add a screen on cancel, stay inside the grid
- `b2ce85ea` GUI: write the server config once per start, don't leave it behind
- `f0d5f096` GUI: log window line ends, drop source check
- `c66b2f06` GUI: read the language list decompressed, close command input
- `c5428637` GUI: load translations by name, which decompresses them
- `48fdbdf5` GUI KeySequence: escape the comma too
- `83088560` GUI: remove a hotkey without the list and hotkeys disagreeing
- `6d72a4e0` GUI: one core process at a time, stop means stopped
- `6b3181b8` GUI and Winsock: screen name check on Qt 6, Ctrl+arrow redraw, small leaks
- `77ab07d7` GUI: don't delete the core process from inside its own signal
- `01472bab` GUI: remove unused CommandProcess and QUtility helpers
- `5a7ad322` gui: fix hotkey and action editing, Stop while connecting
- `4be920cb` gui: cancelling the server config dialog saved the cancelled edits
- `732773a5` GUI: check that the language list opens
- `a4b884a3` Windows: a portable zip that keeps everything in its own folder
- `7fc39b12` GUI: fix the Windows build of the portable mode
- `b3fe4878` Windows: the portable window stops the server and client cleanly
- `36e5d293` GUI: settings saved at logout, IPC lengths bounded
- `70126f17` GUI: grid options on Qt 6, settings kept in range, dead members
- `230500a5` GUI: show the Wayland notice

## Logging and the tray

No 5 s stall or lost lines in the service log. Fatal errors use the right priority in the event log and syslog. Error text is right on Windows and in UTF-8, and log and certificate files are opened by their UTF-8 names. The tray status is correct.

- `98d46951` IpcLogOutputter: no 5 s stall on close, no lost log lines
- `fd27b10c` FileLogOutputter: keep the log file open
- `254fef2a` Fatal errors as errors in the event log, a fake EIS socket that failed
- `068024e4` Fatal errors at critical priority in syslog, a failed Bonjour download
- `fc2db79f` Error messages from errno without the unsafe strerror()
- `377645ed` Windows: fix log format mismatches, a snapshot handle leak and an uninitialized scan code
- `79580575` Windows tray: refresh the open status window when the status changes
- `69b3e386` Log: accepted secure socket once; event queue wait message says 10 sec
- `4611abff` client, server: drop the tray menu's Show Log item
- `bbff5cf1` Open the log, certificate and immune keys files by their UTF-8 names
- `9ed70130` win: check the current log level in the tray menu
- `e7e71bcc` Windows text in error boxes and logs; logger and string fixes
- `1661758c` System log: messages keep the program's name
- `8d44f317` Windows tray: status in UTF-8, log copy when the clipboard is busy

## macOS

Built and fixed alongside the rest (see also clipboard, keyboard and mouse above), but not yet tested on a real Mac.

- `58e4f5dc` macOS: only pass --sysroot when CMAKE_OSX_SYSROOT is set
- `ba8f4484` macOS: remove map_scroll_wheel_to_osx, unused since the wheel remainder
- `caba95f4` macOS daemon: report a failed restart instead of exiting as done
- `792873d1` macOS screen and key state fixes

## Installers, packages and scripts

The Windows installer installs into its own folder, allows the server program through the firewall, and stops a running copy before installing. It no longer downloads a runtime over plain HTTP, and the installer and portable zip are about 17 MB smaller together (unused Qt parts left out). Debian, RPM and macOS packaging is up to date, the build and cleanup scripts are fixed, and the unused WiX installer is removed.

- `bcb88c9f` Add uninstaller.sh for source installs on Linux
- `e63627ac` Remove the unused WiX installer
- `ac73b070` Installer: allow the server program through the firewall, not just port 24800
- `63d7caa7` Move the helper scripts into scripts/, add the old-install cleanup scripts
- `0ffafefa` Rename scripts/uninstaller.sh to linux-uninstaller.sh
- `e0f639d6` Windows installer: stop the running copy quickly before installing
- `d8a1a0cd` Version: correct text everywhere, and a commit no longer rebuilds everything
- `ef228ab7` Windows installer: no runtime download over plain HTTP; smaller package
- `ea4ee967` Debian package and release guide brought up to date
- `178c8294` Packaging and docs: macOS bundle, RPM, appdata, launchd examples
- `a1075dd1` Scripts: safer and working build and cleanup scripts
- `90f128af` Version only in the files that show it on Unix too; small library cleanups

## Builds and releases

Pushing a version tag builds Windows, Debian, Ubuntu, Fedora, openSUSE, macOS and FreeBSD and publishes the release. Files not yet tested on a real machine are marked _UNTESTED. Downloads are checked, third-party actions are pinned, and each pushed commit is built once.

- `3138eff1` CI: add a Windows and Linux only release workflow for this branch
- `7671d70d` CI: split into manual-only Windows and Linux release workflows
- `1dc92264` CI: drop jobs that cannot succeed from the manual workflows
- `dd013232` CI: add manual Windows and Linux release workflows [skip ci]
- `b4138e57` Fix the Windows build: don't use std::min/std::max in ArgParser
- `a5150d2d` CI: publish a GitHub release when a version tag is pushed
- `6ab058de` CI: one Release workflow for all packages, fix the test builds
- `b0a6d5da` Build with newer libei and OpenSSL
- `084e64a2` Release: mark untested files with _UNTESTED
- `53b5fc29` Release: a pushed tag replaces the files and notes of its release
- `47190223` Release: "replace" option to rebuild a release by hand
- `cc332af6` CI: actions/checkout v5, which runs on Node.js 24
- `092130d5` Release: Windows zip and Ubuntu 22.04/26.04 are tested, untested files last
- `2deda2ac` CI: build macOS on Intel Macs
- `8a1223b8` CI: FreeBSD X11 package names are capitalised
- `6377a88d` CI: error reports include the linker's undefined symbols
- `142f772e` CI: faster macOS and FreeBSD builds, Windows test report, Debian tested
- `8b702eb4` CI: actions on Node.js 24
- `6e23cb3b` CI: macOS releases reuse OpenSSL from master, OpenSSL 3.5 LTS
- `c1bdcf1e` Release: files named Quantum_vKVM-<version>[_UNTESTED]-<system>-<arch>
- `fa9a2d4f` CI: retry when the Debian and Ubuntu mirrors fail
- `b55d81bb` CI: Linux images from mirrors, not Docker Hub
- `3e4b069e` CI: retry the whole Debian and Ubuntu install, show why it failed
- `e8c9b5e0` CI: retry the Fedora and openSUSE installs, show why they failed
- `f3fe302b` CI: a commit pushed with its release tag is built once
- `3089b562` CI: check downloads, pin third-party actions, read-only token
- `967b2b7d` Fix the Windows build: printf check in String.h
- `52e19d0a` CI: one run per pushed commit

## Documentation

README, man pages and example configurations brought in line with what the programs do.

- `4880d8d8` doc: example configs the server refused to load
- `a5965c4e` README: drop the FAQ entry suggesting a serverhostname option
- `65296ac6` doc: man pages out of step with --help
- `7bc6ee44` README: list the main fixes compared to InputLeap
- `c9ac58c1` Update README.md
- `2f9a55b2` README: ask for macOS and Wayland contributors and maintainers
- `601088ca` Update README.md
- `84d22871` Update README.md
- `e659239c` RELEASING.md: explain the _UNTESTED file names
- `d96d0717` RELEASING.md: how to mark a file as tested
- `9c632e55` README: why not Deskflow
- `7ae4566d` README: computers reconnect after sleep
- `03064e91` README: macOS got the same fixes, builds, untested on a Mac
- `7c854caf` README: macOS is not tested yet

## Tests

Tests fixed and kept in step with the code. Tests that were disabled and no longer compiled have been removed.

- `ba31a08c` integtests: don't read past argv when --lock-file has no value
- `efffb0ac` Tests: no file-wide using namespace qvkvm
- `0f97a425` GUI tests: check QTemporaryFile::open's result
- `059aad6c` GUI tests: the Windows/Super key is written as Super
- `0525571e` GUI tests: settings in an INI file, not the Windows registry
- `eba2b749` Tests: --daemon is refused on Windows
- `f71baec0` GUI build and tests: stale file reference, initialised test fields
- `b9b1d24d` tests: drop disabled tests and unused mocks

## Code cleanup

Dead code and declarations without definitions removed, and small parsing fixes.

- `4113ea3c` String: fix sprintf losing a character, parse sizes and case safely
- `1a3df2be` ArgParser: don't step past the end removing a trailing argument
- `fa2352ef` ArgParser: --drop-dir without a value, client --help, empty quoted args
- `b47fbb6e` XBase: include <cstring>; drop unreachable return in HTML converter
- `4d231f55` Guard two uninitialized/null reads
- `96f7ce33` MSWindowsScreen: remove dead code
- `8ff8095f` MSWindowsSession: build the process name list only for the debug log
- `b1f655c6` Windows platform headers: remove declarations without definitions
- `f7007776` EiScreen, OSXScreen: remove declarations without definitions
- `87991ea8` Screen: comment matches the code
- `995dbb00` Argument parser tidying
- `c5bd8531` Drop an event type nothing sends or handles
