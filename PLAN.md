# MXSHELL2: implementation plan

A new shell for mx OS, written from scratch: not built on the first shell's code (branch `mxshell1`). It does on the
PS2 what the home screens of later consoles do (games, a menu over a running game, settings,
controllers, notifications), in one design language of its own, and shows what maxsdk's LLVM
toolchain (HLSL vertex programs on VU1) and libgl (3D) can do. Started 2026-11-13.

The design was settled on mockups first (not in this repository). This plan says what is decided, what the OS still lacks, and in which order it is built.

## Decided (2026-11-13)

| | |
|---|---|
| Design language | **Penumbra**: focus is light. One warm light follows the selection; the rest stays in half-shadow. Ink, graphite and warm white, and one accent (lamp, `#E9C98F`) that is only ever the light. Tiles are real geometry: thickness, a lit edge, a floor reflection. Motion: critically damped springs (focus 180 ms, layers 320 ms, launch and resume 400-560 ms), no bounce; a locked 60 fps (50 PAL), or the effect is cut. Monochrome pad glyphs. Inter Tight and JetBrains Mono (the mockups' fonts), an atlas per video mode drawn 1:1 |
| Home | **A, Shelf**: a row of tiles on a floor; the lit tile has a caption under it (title, last played, Resume / Options); sections Games, Apps, Files, Settings (L1/R1; 2026-12-06: Files a section of its own, Media in it; 2026-11-14, replacing Play, Library, Media, System; 2026-11-22: Media, one ELF, is an app in Apps, and Emulation is left out until there are emulators to show, `section=emulation` in Apps until then); a media player is its own ELF (2026-11-15: `media/`, PLAYER.ELF; music in a thread of Media's own until the OS can keep a program beside) |
| Game hub | the game as a 3D slab, its settings (video Auto, aspect, controls), its size |
| Menu over a running game | **Pedestal**: the game's last picture becomes the first, lit tile on the shelf; the rest of the row is the menu: Controllers, Notifications, Capture, Settings, Home. Square closes the game, the home button goes back to it. A tile opens a page on the same floor (Controllers: four slots P1-P4) |
| Settings | Video (the shell's mode is the system's and the most a game gets; games ask for Auto), Controllers, Network, Storage, Date and time, Notifications, System |
| Notifications | **Toast**: cards top right in the shell, the newest lit, older ones smaller and dimmer, about 4 s; urgent ones (battery empty) stay until a button. During a game: not shown for now (the game owns the GS); they wait and are shown when the shell comes in front, and in the Notifications tile. The same card drawn over the game is a later step |
| Sound | not adjustable: always 100 % on a PS2 |
| Power-on, transitions | a point of light, a horizon, MXOS, the shelf (3.4 s); launch: the tile opens into the game's first frame; home: the game's picture shrinks to the first tile; resume: the reverse |
| Video | Without a setting the console's own mode (PAL 640 x 512 or NTSC 640 x 448; 4:3 or 16:9, pixels not square; 32-bit by beam racing), which every television and cable shows; 1080i (16:9, 16-bit colour, beam racing) and the other modes by choice, the ones the console's output setting (RGB or component) cannot carry left out. Layout in square units (1280 or 960 x 720). Dithered 16-bit colour darkens translucent layers: the background and the tiles are worked out on the EE and drawn opaque. No depth test. Over a game: the game's kept picture + the shell's buffers |

## What the shell needs from the OS

What exists today, and what is missing, found in the code on 2026-11-13. Everything in this
section is kernel, maxsdk, mxpad or mxnet work: it is agreed with the mx OS work
(`libs/maxsdk/docs/mx-os-plan.md`) before it is built, and the interfaces below are proposals.
`mx-os-plan.md` step 3 (stable on the PS2) comes first; none of this starts before it, and the
shell's phase A (below) does not wait for any of it.

### O1. One settings store

Today: settings are spread over files (`IPCONFIG.DAT`, `SERVICES.CFG`, `SWAP.CFG`, `SHELL.CFG`,
`BTPADS.DAT`), and the pad's settings (`apps/mxos/ee/pad.c`, `.kept`) live in RAM until a reset.

- `mc0:/MXOS/SETTINGS.DAT`: text, one `key=value` a line, a version line first. Written
  safely: write `SETTINGS.NEW`, then rename over the old; at boot a left-over `.NEW` that
  reads complete wins.
- The kernel reads it at boot and keeps it. `mx_setting_get(key, buf, size)`,
  `mx_setting_set(key, value)` (the shell only; the kernel writes the file a few seconds after
  the last change, not on every step of a slider), and an event `MX_EVENT_SETTING` (which key)
  to every process that registered for events.
- Keys from the start: `video.mode`, `video.aspect`, `pad.swap_ports`, `pad.swap_xo`,
  `pad.idle_off`, `pad.<id>.colour`, `net.mode` (dhcp, manual), `net.ip`, `net.mask`, `net.gw`,
  `net.dns`, `net.name`, `time.zone`, `time.dst`, `notify.<kind>` (on, off).
- `IPCONFIG.DAT` is read once more if there is no `net.*` key yet, then no longer.

### O2. Events for the shell

Today: `proc_events` delivers `MX_EVENT_END` only. A message slot is 256 bytes and there are
4; an event finding them all taken is dropped.

- New kinds: `MX_EVENT_PAD` (slot, came, went, battery level changed, charging started or
  stopped), `MX_EVENT_DEVICE` (a device mounted or removed: `usb0`, `ata0`, `mc1`, ...),
  `MX_EVENT_NET` (link up or down, address got or lost), `MX_EVENT_SETTING` (O1).
- Events are hints: the shell reads the state again (O4, O5, O7) after one, and when it comes
  in front, so a dropped event loses nothing.

### O3. Notifications

- The kernel keeps the last 32 notifications in a ring (`kind`, `time`, `title`, `text`,
  `action`, `urgent`; about 128 bytes each, 4 KiB), so nothing depends on the shell running
  or being in front. The kernel adds its own (pads, devices, network, a program that crashed);
  any program can add one: `mx_notify(kind, title, text)`. The shell reads them
  (`mx_notify_read(after_id, ...)`) and marks them read.
- Not now: drawing a card over a game. That needs GS memory and the GIF while the game owns
  them (`mx-os-plan.md` step 5); it comes after step 5 as its own step.

### O4. Controllers

Today: `mxpad.irx` records (`common/include/mxpad.h`) give kind (DS3, DS4, DualSense), cable,
order of arrival and battery 0-10 (255: not known); a DualShock 2 comes through PADMAN;
`mx_pad_rumble` works on all; `MXPAD_PAIR` pairs over Bluetooth, and DS3, DS4 and DualSense
pair over USB; the light shows the player (`MXPAD_PLAYERS`).

- Charging: a flag in the record (`MXPAD_CHARGING`; the DS4 and DualSense report it, the
  record keeps only the level today).
- A pad's identity: its Bluetooth address (or a short hash of it) in the record's
  `reserved2`, so a pad's colour and name follow it.
- `MXPAD_DISCONNECT` (slot): ends the Bluetooth link; the DS3, DS4 and DualSense turn
  themselves off then. The kernel turns off a pad that sent nothing for `pad.idle_off`
  minutes.
- `MXPAD_LIST` and `MXPAD_FORGET`: the paired pads in `BTPADS.DAT`, and one taken out.
- Pairing progress (searching, found, paired, failed) for the screen.
- The light: the kernel applies `pad.<id>.colour` (or the player's colour) and a brightness.
- One call for the shell, `mx_pad_info(port, struct mx_pad_info *)`: kind, link (port, USB,
  Bluetooth), battery, charging, id, colour, for SIO2 pads too.
- Player assignment beyond swapping ports 1 and 2 ("make this pad P1"): the kernel's port
  order, from a setting.

### O5. Network

Today: the address comes from `IPCONFIG.DAT` at boot (else 192.168.1.10). mxnet is built with
DHCP and can read and set its config on the IOP; mxeth knows the link and its speed but only
prints them.

- `mx_net_status(struct mx_net_status *)`: link, speed, duplex, address, mask, gateway, DNS,
  DHCP lease left, MAC.
- `mx_net_config(const struct mx_net_config *)`: DHCP or manual, at run time; open
  connections of a running program are kept where the address does not change.
- Link up and down as `MX_EVENT_NET` (O2).
- The host link (mxlink) follows the address.

### O6. Time

Today: no clock call. The PS2 has a battery-backed clock in its CD/DVD controller, read on the
IOP through CDVDMAN.

- The kernel reads it at boot and keeps time with its timer: `mx_time()` (seconds, UTC) and
  `mx_localtime()` from `time.zone` and `time.dst`.
- Later: SNTP over the network (lwIP has a client), which also sets the CD/DVD clock.

### O7. Storage

Today: `mc0` (mxio), `ata0` (mxata), `usb0` (usbmass_bd).

- `mx_dev_list()`: name, label, size, free space; an `MX_EVENT_DEVICE` (O2) when one comes or
  goes; removing a USB drive safely (files closed, no write under way).

### O8. Graphics (maxsdk, libgl)

- `mx-os-plan.md` step 5 (the owner of the graphics path, the hand-over, home is the shell,
  the kept picture as a texture) is what the game menu stands on. 5a gives the system video
  mode and Auto.
- Normals for the focus light: libgl's vertex programs take `POSITION`, `TEXCOORD` and
  `COLOR` only. Either the shell's meshes carry the normal in `COLOR` (8 bits a component is
  enough for flat tiles), or libgl gets a `NORMAL` input. The light itself is written first as
  hand-written VSM and measured; HLSL comes after it performs (as with every new VU1 idea).
- Capture: read the kept picture's pages back (a GS to EE transfer) and write a PNG (zlib is
  in `libs/`). `mxgl_screenshot` exists for the shell's own frames.

## The shell, step by step

Decided 2026-11-13 (user): the OS parts come as late as possible. First everything the shell
can do with the OS as it is (phase A); what needs O1-O8 or step 5 comes after it (phase B).
Each step runs on the PS2 with a television (NTSC and PAL) before it counts as done.

### Phase A: with the OS as it is

| Step | What | With what exists today |
|---|---|---|
| A0 | The app: `apps/mxshell`, libmxk (`MX_TARGET=mxos`) and libgl; Penumbra as one header (colours, sizes, spring constants); the font atlas; a frame-time counter; a standalone build (`MX_TARGET=standalone`) for pictures on PCSX2 | – |
| A1 | Home Shelf: games from the devices (mxshell's `game.ini` and `cover.t8`, so `package-games.sh` keeps working), the focus light (on the EE first; VU1 later), the reflection, the springs, the caption, sections. Start a game (`mx_loader_launch`: the shell waits), back at its end; its textures given back while the game runs | `mx_loader_launch`, mxio, the storage drivers on `mc0:/MXOS` |
| A2 | Game hub: the slab, details from `game.ini`, the size of its directory | mxio |
| A3 | Settings, the parts that need no OS change: Video (the shell's own mode: NTSC, PAL, 480p as libgl offers them), Network (edits `IPCONFIG.DAT`: used at the next start of the kernel, which the page says), Storage (the devices the shell can open, their games), Controllers (which ports have a pad, rumble test), System (the shell's and the kernel's versions, `SERVICES.CFG`). Kept in the shell's own file, `mc0:/MXOS/MXSHELL2.CFG`, until O1 | mxio, `mx_pad_*`, `mx_pad_rumble` |
| A4 | Notifications as toasts, from what the shell sees itself: a pad came or went (`mx_pad_connected`), a device came or went (looked at every few seconds), a game ended with an error or a crash (`mx_crash_last`), a setting saved. Urgent ones stay; a history page | `mx_pad_*`, mxio, `mx_crash_last` |
| A5 | Power-on sequence, the launch move (the lit tile grows to the screen, then the game starts) and the return (the shelf comes back with the game's tile lit) | – |
| A6 | Measure and finish: GS pages and frame time against the budget, 480i flicker, PAL, 16:9; the focus light as hand-written VSM on VU1, then HLSL. Then MXSHELL2 replaces the first shell as `mc0:/MXOS/MXSHELL.ELF` (done 2026-11-14; the first shell is the branch `mxshell1`) | – |

Status 2026-11-13 (evening): A6 measured on the PS2 (1080i, `stats walk`): Home, Hub and
Settings at 60 fps (50 PAL) in every mode, Home also while the focus moves (half a millisecond
to spare then); GS memory: 1.3 of 1.9 MB of texture room with the covers. The room's light as
hand-written VSM on VU1 (`src/room.vsm`, `room=vu`) works (the same picture to a 16-bit
step) but costs more than it saves: beam racing plays the frame's stream once a strip, three
times a field, so VU1's work counts three times and the GS passes took 7 ms instead of 2
(passes came late). The EE keeps the light; VU1 waits for a pipelined program on fewer
points. 16:9 in the SD modes is a setting (anamorphic, atlases of their own). Interlaced SD
stays at full resolution; a flicker filter as a setting waits for libgl's deflicker (asked
for). The ELF is 0.89 MB (was 2.0: the font atlases packed with zlib, a section per
function). Beside a game the shell keeps 1.8 MB pinned (measured with tests/fakegame.c: 26.7
MB free for the game, 29.5 started alone; was 3.8 MB): its core run of 1 MiB (libgl's
texture table cut to 128 names, MXGL_MAX_TEXTURES) and what libgl keeps over mxgl_suspend
(the textures' texels in RAM, its objects). Open in A6: the flicker setting (libgl's
deflicker, asked for).

Status 2026-11-13 (later): 1080i the default, NTSC and PAL with their own pixel shapes, the
mockups' fonts and layout; launch and return checked again under the kernel in 1080i.

Status 2026-11-13: A0-A5 are built and run on PCSX2 (standalone, and under the kernel with
`PCSX2_EE=interp`: a game started, its end status shown, the shell back in 32-bit colour);
not yet on the PS2. Open in phase A: a device that comes or goes while the shell is on (now
only when it looks), mxshell's MX4SIO, A6.

Status 2026-11-15: the home button (kernel 25: pause, Resume, Close; the start of B5) and
Media (photos, videos, music) are built and tested on PCSX2. On kernel 26 the shell takes its
devices from the kernel (`<mx/dev.h>`: the kernel loads the storage drivers; the shelf fills
again when one comes or goes), shows the kernel's notifications (`<mx/notify.h>`) as cards
with their action, and Settings > Storage shows the devices, readies one for removal and sets
where MXOS's swap file is: B3's storage part and B4. Files and Media use the same list.
Nothing is kept for older kernels. Device hotplug needs the PS2 (PCSX2's IOP has no mxio).

### Phase B: with the OS parts

| Step | What | Needs |
|---|---|---|
| B1 | Settings store: `MXSHELL2.CFG` moves into the kernel's (done 2026-11-15, kernel 27: the shell keeps a copy and saves a changed key, a tried video mode only once confirmed; test arguments are never saved) | O1 |
| B2 | Controllers in full: kind, battery, charging, light colour, turn off, forget, pair (built 2026-11-15 on kernel 28; PCSX2 only so far) | O4 |
| B3 | Network status and settings at run time (built 2026-11-16 on kernel 30; PCSX2 only so far); Date and time (built 2026-11-16 on kernel 29, a clock in the top bar; PCSX2 has no time); Storage events (done, kernel 26) | O5, O6, O7 |
| B7 | Video in the system's settings: the mode, output, TV shape, overscan (test frame), programs stretched or native, the modes this TV shows; a change kept within 15 s or put back (built 2026-11-16 on kernel 31; PCSX2 only so far) | kernel 31 |
| B4 | Notifications from the kernel's ring (pads, devices, network, other programs) | O2, O3 |
| B5 | Game menu, Pedestal: the kept picture as the first tile, the menu tiles, the Controllers page, Capture, Close; notifications that came during the game appear when it opens | step 5 (5c), O8 |
| B6 | The home and resume moves as one camera move | step 5 (5d) |
| later | The notification card drawn over a running game | step 5, O3 |

## Phase C: one shell (decided 2026-12-03)

MXSHELL, MXSTORE, Files and Media become one program, MXSHELL.ELF, settled on mockups first
(three rounds, not in this repository).

### Decided

| | |
|---|---|
| One ELF, two roles | `MXSHELL.ELF` is the shell; `MXSHELL.ELF downloader` is the **downloader**, a process the shell starts beside itself at its start (`mx_proc_spawn_bg`, kernel version 59). One package, one version: they never disagree on the queue's messages |
| The downloader | does all of the network and of the store's file work: the index (checked against its signature), the covers, packages and game data (download, check, unpack, install), removing. A **queue** of jobs, one worked at a time; the shell sees it, cancels a job, moves one up or down. A job is a whole program, its steps one after the other: download (a game: then the store's data for it, the demo), unpack, convert; then the next job. One bar per job, counted once across its steps (unpacking and converting weighed against the download by two estimates in dl.c, `UNPACK_W`, `CONVERT_W`). While a game runs only downloading goes on (it gets the time the game leaves each frame); the other steps wait for its end. (Two queues, downloading beside unpacking and converting, were weighed and left: the USB drive is shared, and the gain small) |
| Updates | the downloader looks for them by itself: at its start and every 6 hours, and when the network comes up. An update of a program the user keeps up to date (the default) is put in the queue by itself; the others are a mark on their tile. mx OS's own (kernel, the shell) are in Settings > System |
| Converting | a game's data is converted for the PS2 (Quake 3's CONVERT, the `setup=` program) as the last step of its install job, in the background, by the downloader, without a screen of its own. It **waits while a game runs**; downloading goes on |
| The store: a tile on the shelves | the installed programs alone on the shelf; the last tile, **Store**, opens a shelf of the section's programs that the store has and are not installed (circle: back onto the tile). An installed one moves to the shelf. An update is a mark on its tile. (First woven into the shelves, dimmed after the installed ones: too mixed) |
| The game page: B | one page for a game, installed or not: the 3D slab, the button (Install, Queued, Downloading, Play when ready, Play, Resume), the progress, the facts (version, size, drive, data) and a description. In a game's states: not installed, queued, downloading, preparing, installed, update, running (Resume and Close) |
| Options (triangle) | Data (which of its data versions it plays: game.ini `versions=`), Version (keep it up to date: on or off), Converted data (convert again, remove), Delete (what the game wrote itself stays). (Saves, a game.ini `saves=` list to copy or delete, was built and removed: no game named its saves) Later: Move to another drive, Pictures, going back to the previous version |
| The queue | the shell's, not the store's: Settings > Queue (Now, Waiting, Done; cancel, pause, move), the tray's count. (2026-12-06: first a page with its tile in Apps, Downloads; moved into Settings and named Queue, as it installs and optimises too) |
| The home button in a game | the game stops at its frame; the shell shows the game's page (Resume, Close, Options); home again: back to the game. (A quick menu was built and removed: the game's page and the queue do its work) |
| Files | a section of the shell between Apps and Settings (Games, Apps, Files, Settings); a photo, a video or music opens in its viewer from there. (2026-12-06: Files and Media, first two pages with tiles in Apps, are one Files; Media's browsing by kind went) |

### The downloader's messages

A port of its own, `mxdl` (`<mx/msg.h>`: a request and its reply, 256 bytes each). The
shell asks, the downloader answers; nothing comes unasked but the kernel's notifications
(`mx_notify`: an install done or failed, an update found). The shell reads the queue a few
times a second while the Queue or a page with progress is open, and once a second else.

| Request | Reply |
|---|---|
| `ADD id dev what` (what: the program, a data version, an update) | the job's number, or why not |
| `CANCEL job`, `MOVE job up or down`, `PAUSE`, `RESUME` | 0 or why not |
| `QUEUE from` | up to 8 jobs from the from-th: number, id, what, phase, done and total, rate |
| `INDEX` | the index's state: its sequence number (changes when a newer index or the devices' installs were read), or why there is none |
| `CHECK` | look for updates now |

The index itself goes through a file, not through messages: the downloader writes the
checked `index.ini` and `index.sig` to `<system folder>/.store/`, with the covers in
`.store/img/<sha256>` as now; the shell reads them (and checks the signature again) when the
sequence number changes.

### Steps

| Step | What | Needs |
|---|---|---|
| C1 | The downloader: the store's worker (catalog, fetch, install, unpack, https) without screens, as `MXSHELL.ELF downloader`; its port and queue; the index to `.store/`; the shell starts it and shows the queue in a test line | kernel 59 |
| C2 | The store in the shelves (C) and the game page (B) with its states; Install, Cancel | C1 |
| C3 | The Downloads page, its tile in Apps, the tray's download count. Built: Downloads (Now, Waiting, Done; cancel, pause, move, the game's page; the downloader keeps the last 5 ended, `DL_DONE`), its tile in Apps (the queue in its caption), the tray's download sign with the count and the whole job's part | C1 |
| C4 | Looking for updates by itself; keep up to date per program; mx OS's updates in Settings > System. Built: the downloader checks at its start, every 6 hours (a thread asleep between) and at a new network address; an update of a program kept up to date (`store.<id>.auto` not `0`) goes into the queue, else a notification once a version and a mark (Home's caption, the page's Update button and Version fact); kind=system (the shell): Settings > System, the shell pinning its own pages first. A search again fills a list of its own and swaps it in at the end (the shelf and an open page stay) | C1 |
| C5 | Options: Data, Version, Converted data, Delete. Built (options.c, the page's triangle): Data chooses the version (moved from the page's square), Version switches `store.<id>.auto` and puts an update in Downloads, Converted data shows and removes what game.ini `converted=` names, Delete through the downloader (DL_W_REMOVE). The page's square: Update, Cancel (a job of the game's), Close (paused); the paused game's Controllers moved to the quick menu | C2 |
| C6 | Files and Media as pages of the shell. Built: files/files.c and media/media.c compiled into the shell with SHELL_PAGE (still their own ELFs without it, until C9), their tiles the shell's own in Apps (`builtin`; the old folders files/ and media/ are skipped); an ELF started from Files runs as a game does (`shell_run`), back to Files after it; leaving Media stops its music and a video. Open: their covers; the shell's ELF is 2.2 MB now (a game had 384 KB less free on PCSX2: to look at) | |
| C7 | Converting in the background: the converters (`setup=`) get a mode without a screen that says how far they are; the downloader starts them after a download and stops them while a game runs. Built on the downloader's side (src/dl.h: `bg=<job>`, DL_PROGRESS, DL_GAME; converting is an install's last step, a DL_W_CONVERT job only from Options; the shell says when a game runs; Downloads and the game page show Optimising for PS2 N%). Until the kernel can start a program from a process beside, the shell starts the converter for the downloader (DL_SPAWN, DL_SPAWNED, DL_CONVERTED) and ends it when a game starts; Options > Converted data: Make it now. The games' converters have bg mode (games session, local). Tested on PCSX2: waiting for a game and going on after it; a converter that fails. Open: mx_sleep_us in a process beside resets the PS2 with kernel 9e97e19 (reported to MXOS) | the games' converters |
| C8 | The home button in a game. Built: at the home button the shell takes the front (a79e9d1) and shows the game's page (cross Resume, square Close, triangle Options); home again: back into the game. A program started from Files too. (First built as a quick menu over the game's last picture, removed: the page and the Downloads tile in Apps do it) | kernel 64 (the shell the front's manager) |
| C9 | The store's catalogue and the move: MXSTORE, Files and Media leave the store, the shell's package replaces them, their folders are removed. Done (local, with the next release): the catalogue without files, media and mxstore; the shell builds one package; their ELFs, store.c and game.ini files gone; their old folders are tiles like any program, removed with Options > Delete (no special code) | C1-C6 |
| C10 | Simpler (2026-12-06): Downloads moved into Settings as Queue (it installs and optimises too); Files and Media one Files (Media's viewers opened from Files, its browsing by kind gone), a section between Apps and Settings; no tiles of the shell's own in Apps. Built, tested on PCSX2 | C3, C6 |

## Open points

- Play time per game needs O6 and a
  record the shell writes (in O1, or a file per game).
- The font: an open font with Latin accents (Inter Tight: SIL OFL), and the size of its atlas.
- 16:9 in SD (done for the shell, `video.aspect`): what a 4:3 game does.
- Whether mxshell's devices that need drivers loaded on demand (MX4SIO, `host:`) stay as they
  are in MXSHELL2.
