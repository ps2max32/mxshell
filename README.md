# MXSHELL2

The new shell of mx OS on the PS2, on libgl, in its own design language (Penumbra: focus is
light). It is the shell of mx OS (`mc0:/MXOS/MXSHELL.ELF`); the first shell is the branch `mxshell1`.
What is decided, what the OS still lacks and the order of the work: [PLAN.md](PLAN.md).

What it does now (PLAN.md, phase A):

- **Home**: sections, L1 and R1 go through them: Games, Apps and Settings.
  Each is a shelf, the lit tile with its caption; covers from `cover.t8`, else a tile with the
  title. The light follows the focus. A program's `game.ini` names its section with
  `section=apps` (without it: Games; `emulation` is shown in Apps until it has a section of its own), its place with `order=<n>`
  (by it first, 0 without, then by title); `elf=../<dir>/<file>` names a program in another
  directory of `PS2MAX/`.
- **Game hub** (triangle): the game as a slab, its details from `game.ini`, its size and
  place, its saves where `game.ini` names them (`saves=<directory>`).
- **Data versions** (`versions=<name>:<file>:<word>,...` in `game.ini`, maxsdk `docs/mx-os.md`
  "Packaging"; Quake 3's full game and demo): a version is there when its file in the data
  directory opens; `{version}` in `args=` and `setup_args=` is the chosen one's word. With two or
  more there and none chosen, Play asks which (left and right, cross plays it) and writes
  `<game>/.version`; the hub shows "Data" and its square (Version) switches to the next one.
- **Starting a game** (cross): the lit tile goes to the middle as a poster, the rest goes dark,
  a line under it fills, then black; the shell gives back its covers and beam racing's memory.
  The game starts beside the shell (`mx_proc_spawn`), which waits for the kernel's events: the
  home button in the game pauses it and brings the shell in front with the game's hub (Paused:
  cross Resume, square Close, the home button back to it); starting another game closes the
  paused one first. Back from the game the shelf comes out of the dark; a game that ended with
  a status other than 0 leaves a notification (a crash is the kernel's).
- **Settings** (the last section, its own screen: the pages in a list, L1 back to Apps): Video (kernel version 31, the system's
  settings of `<mx/screen.h>`: the mode as four cards, 1080 (60i, 50i, 24p, 25p, 30p), 720p (60, 50),
  480p/576p and 480i/576i/240p/288p, and under it the standard (720p50, 1080i50 and the 1080p modes
  have the kernel's own timing: not on PCSX2, and new on TVs, so their trial matters; 240p and 288p
  draw the shell on 224 or 256 lines, its text cramped); the output, component or RGB (480i, 576i,
  240p and 288p only); the TV's shape and overscan,
  with a test frame of the whole 704-pixel picture; how programs are shown, stretched to the
  mode or in one of their own; the modes this TV shows, a list to take one off; the shell's
  own picture: colour, dithering, the flicker filter. Without a setting the region's 480i or
  576i. A new mode or output stays only when kept within 15 s (`video.confirm`, and the mode
  goes into `video.allowed`); else the shell, or the kernel, puts the kept one back. L1 + L2 +
  R1 + R2 held in the first 30 s after the start sets the region's mode (the kernel's)), Network (kernel version 30: the status, link, speed, MAC, the DHCP lease; the address automatic (DHCP) or set by hand: left and right choose the mode, Manual shows the manual addresses kept last to edit, with Automatic the addresses in use; only Apply settings writes `net.mode`, `net.ip`, `net.mask`, `net.gw`, `net.dns`, which the kernel uses a second later),
  Storage (the kernel's devices with size, free space where known, games and the swap file;
  cross on one: ready to remove; the system folder (kernel version 47: a drive with a PS2MAX
  folder, cross keeps it as `system.root` with `shell.path` `MXSHELL/MXSHELL.ELF`, from the next
  start); where MXOS's swap file is (`<device>/PS2MAX/SWAP.SWP`), or none; games from the PC),
  Controllers (kernel version 28, `src/pads.c`: the pads connected, each with its player, kind,
  link, battery and light bar, cross opens its own page (state, light bar colour, motors,
  disconnect, forget); under them what is for all controllers: pairing over Bluetooth, the light
  bars' brightness, turning idle Bluetooth pads off, the paired pads not there),
  Date and time (kernel version 29: the date and time set, also in the PS2's clock; the zone,
  `time.zone`, and summer time, `time.dst`; the clock 24- or 12-hour, `clock.format`; the clock
  in the top bar when the time is known: not on PCSX2),
  System (the shell, the kernel's version, `SERVICES.CFG`).
- **Files** (`files/`, an app in Apps: `make files` makes `PS2MAX/files/` with `FILES.ELF` and its
  `game.ini`, for a device's `PS2MAX/`): the devices the kernel lists and the PC (host:);
  select (square), and from the actions (triangle) copy, cut, paste, rename, delete, a new folder,
  select all; names from an on-screen keyboard; long jobs with their progress, circle stops
  them. Until mxio can say what a directory entry is, rename and give free space, a folder is
  what opens as one, rename and move are a copy and a delete, and no free space is shown.
  Cross on an ELF starts it (Files waits). `make files-shot RUNNER=... FILES_ARGS="dev=host path=PS2MAX ops"` runs every
  action once in PCSX2.
- **Media** (`media/`, one app and one tile, `PS2MAX/media/PLAYER.ELF`, photos, videos and
  music in it; `make media`): a device's `Media/<kind>` folder
  first, any folder from there, L1 and R1 between the kinds, a preview of the chosen file at
  16:9. Photos (JPEG, PNG; not progressive JPEG) full screen, scaled down to fit 9 tiles of
  256 x 256, the most that fit GS memory beside 1080i's buffer; L1/R1 the folder's others.
  Videos (MPEG-1/2 with LPCM or MP2 sound, `<mx/movie.h>` on the IPU, up to 768 x 768) with a
  bar of where it is: cross pauses, L1/R1 10 s back or on. Music (WAV, MP2; MP3 listed, not
  played) in a thread of its own: it plays on while you browse or look at photos, the folder's
  next track after it, START shows Now playing (cross pause, L1/R1 previous and next, square
  stop). It ends with Media: until the OS can keep a program beside the shell and games.
  `tools/media-samples.sh build/pcsx2-test` downloads samples (Wikimedia Commons, Big Buck
  Bunny) and `make media-shot RUNNER=... MEDIA_ARGS="kind=video dev=host path=Media/Videos sel=1 open keys=rx"`
  plays one in PCSX2 (`keys=`: buttons a second apart).
- **Store** (`store/`, MXSTORE, a tile in Apps: `make store` makes `PS2MAX/mxstore/` (the store installs it as `MXSTORE/`) with
  `MXSTORE.ELF` and its `game.ini`): the programs of the signed index on GitHub Pages
  ([ps2max32/store](https://github.com/ps2max32/store), its format in `docs/index-format.md`
  there), a shelf per section (Games, Apps, System, Updates; emulators in Apps, as in the shell), a page per program (its
  wide picture, its cover, facts, screenshots: R2 shows one large), and installing, updating
  and removing on a USB drive or the hard disk (square: which). HTTPS by mbedTLS on the EE
  (`libs/mbedtls`), all network and file work on a thread of its own. An install writes the
  program's `game.ini` and cover from the index, so the store and the shelf show the same; a
  copy put there by hand is replaced only after asking. MXBOOT and MXKERNEL are shown, not yet
  installed by it. Tests: `base=host:<dir>/` reads a site from a directory, `dev=host`,
  `install=<id>`, `remove=<id>`, `open=<id>`, `shot=<frames>`; `store/Makefile` makes the
  network tests (`tlstest.elf`, `wget.elf`).
- **Notifications**: cards top right, from the kernel's ring (`<mx/notify.h>`: devices that come
  and go, the swap file, controllers, crashes, other programs) and the shell's own; the ones
  that came during a game when the shell is in front again. Urgent ones stay until a button or
  until the kernel says they are over; triangle on one with an action opens its page (Storage,
  Controllers). At the start each device the shell looked on gets a card with its games, and the swap file
  "Swap file in use" with its path and size (also each time it comes later); only the
  controllers and the network's state at the start get none (during the boot screen and 5 s
  after it; the tray shows the network).
  While MXOS has no swap file in use a card with the memory in use as a bar (amber from 85 %)
  comes for 4 s, and again each time one more MiB is in use, so the user sees memory run out; the kernel's own swap file cards ("in use",
  "no swap file") are not shown.
- **Devices**: the kernel (version 26) loads the storage drivers and lists the devices
  (`<mx/dev.h>`); when one comes or goes the shelf is filled again.
- **Tray** (top right, `src/tray.c`): a ring per pad in its light bar's colour with its player
  number and its battery as a bar under it (lamp while charging, orange when low); left of them
  the memory cards, USB drives, hard disk and SD card, the one with the swap file in the lamp's
  colour; left of them LAN, the network: the lamp's colour with a link and an address, dimmed
  without an address, faint without a cable, not there while the network is not started.
- **Game menu** (the home button in a game: the game's hub, paused): Resume, Controllers (the
  same page as Settings › Controllers; circle back to the menu, home into the game), Close.
- **Power-on**: a point of light, a horizon, the mark, then the shelf.

The games are where mxshell finds them, `<device>/PS2MAX/<game>/game.ini`
(`apps/mxshell/package-games.sh` makes them): on the devices the kernel lists but the memory
cards (USB `usb0:`, the internal HDD `ata0:`), and `host:` when Settings > Storage turns it on.
The shell needs kernel version 31. Its settings (`video.*`, `dev.host`) are in the kernel's
settings store (`<mx/setting.h>`), which the kernel writes to the memory card; the shell's test
arguments (`mode=`, `rgb16`, ...) only change them for that run.

## Build

The shell builds its own maxsdk (in its output directory) with a section per function and
variable, and libgl and itself the same, so the linker leaves out what is not used: the ELF is
0.89 MB (it stays in memory beside a game). `-Os` would make it smaller but slower: Home then
misses frames while the focus moves.

```
make              # build/apps/mxshell/MXOS/MXSHELL.ELF: an MXOS program (libmxk)
make standalone   # build/apps/mxshell-sa/mxshell.elf: libmx, for pictures on PCSX2
make shot         # that ELF on PCSX2 (RUNNER=...) with build/pcsx2-test/PS2MAX: host:mxshell.tga
                  # (ARGS="screen=hub", "screen=settings", "note", "right=<n>", "rgb16")
make fakegame     # tests/fakegame.c: a stand-in game that ends with the status it is given
                  # (args "0 home": runs 30 s and lets the home button through)
make home-test    # the home button on PCSX2 (RUNNER=..., HOME_KERNEL=<emulator kernel, MODULE_DIR=host:>):
                  # a stand-in game pressed home twice: hub (host:mxshell-home1.tga), Resume, Close
make files        # PS2MAX/files: FILES.ELF and its game.ini
make media        # PS2MAX/media: PLAYER.ELF, its game.ini and cover
make store        # PS2MAX/mxstore: MXSTORE.ELF and its game.ini
make package      # the store's packages: mxshell-, files-, media-, mxstore-ps2max.zip
make font         # font/font_<shape>.z and font.h from font/src
make usbcopy      # tools/usbcopy.c: files to and from the USB stick through the host link
```

Arguments (for tests): `dev=host`, `dev=hostonly`, `screen=home|hub|settings`, `ask` (with `screen=hub`: Play's version question), `sec=<n>` (the section, 0 Games, 1 Apps, 2 Settings), `right=<n>`,
`note`, `launch` (start the game in focus at once), `mode=<video.mode>` (one of 240p, 288p, 480i, 576i, 480p, 576p, 720p, 720p50, 1080i, 1080i50, 1080p24, 1080p25, 1080p30), `rgb16`,
`shot=<frames>` (the picture to
`host:mxshell.tga`, then the end marker), `end=<frames>` (the end marker after that many
frames), `stats` (libgl's counters on the screen and once a second in the log), `walk` (the
focus a tile on every 20 frames, there and back: Home's busiest frames), `switch=<mode>,...`
and `every=<frames>` (the modes one after the other), `refl=a|b|c` (three other looks of the
reflections, to compare), `vlist=1|2` (with `page=0`: Video's lists open), `overscan` (the
overscan test's picture to `host:overscan.tga`, with `page=0 pick=4 press=<frame>:x`), `room=vu` (the room's lights on VU1, `src/room.vsm`). The standalone
build reads them from `host:mxshell.txt`.

Measured on a PS2 in 1080i (`stats walk`): Home, Hub and Settings keep 60 fps (50 in PAL),
Home also while the focus moves, with about half a millisecond to spare then. The EE's work
is the room (the grid's points worked out once a row, against the lights that reach it, and
drawn as strips in one `mxgl_MultiDraw`; on VU1, `room=vu`, the GS passes took 7 ms instead of
2, as beam racing plays the stream three times a field), the tiles (their vertices as records, one
`mxgl_MultiDraw` a part) and the 2D layer.

To try the MXOS build on PCSX2, under the kernel built for it (`make -C apps/mxos emu`), with
the program and the games in `build/pcsx2-test`: `MXLOAD="host:mxshellk.elf dev=hostonly"` and
`PCSX2_EE=interp` for the runner.

## Video modes and drawing

Layout is in units that are square on the screen: 720 high, 1280 wide at 16:9 (1080i, 1.5
pixels a unit) and 960 wide at 4:3 (480i and 576i, whose pixels are not square: each axis has
its own scale). The 480 and 576 modes can be 16:9 too (Settings › Video ›
TV shape, `video.aspect`): anamorphic, 1280 units across the same 640 pixels. Text comes from
an atlas per shape of pixel (`font/font_hd.z`, `font_ntsc.z`, `font_ntscw.z` for NTSC at
16:9, ...; zlib, 1.3 MB in all packed to 0.33 MB, the mode's one unpacked when it is set), its
glyphs made for those pixels and drawn 1:1, filtered bilinearly (beam racing
draws the two fields half a line apart). Interlaced SD keeps its full vertical resolution:
each field draws its own lines of the same picture, for the television's deinterlacer to
weave; a softer picture against flicker is for a setting (libgl's deflicker, to come).

1080i is 16-bit colour (32 bits do not fit in GS memory at 1920 x 540 a field), which the
GS dithers and cuts to 5 bits: half a step darker for each translucent layer, so a soft light
that fades out would leave a dark ring. The background (the room: floor, the cone of light,
its pool, the shadows) and the tiles with their reflections are therefore worked out per
vertex on the EE and drawn opaque, once; opaque colours get the half step added.

The GS does not smooth a triangle's edges. Every rounded shape is drawn one way, as a surface
(`src/surface.c`, used by the shell, Files and Media): cards, notifications, dialogs,
highlighted rows, pills, buttons, rings and bars. Its rim goes from 1.5 pixels inside its
outline to nothing a pixel outside, blended, so its corners look right over anything (the room,
a tile, another card); only the rim is translucent on an opaque surface. A lit surface takes the
lamp's colour along its top edge, round the corners and fading out there, as the game tiles
do (`tile.c`, the same `lamp_edge`). Fading and sliding in keep the corners round.

Covers: `tools/mk-covers.py --boxart <dir> <out>` makes `cover.t8` (128 x 176, mxshell's)
and `coverhd.t8` (256 x 361, a DVD case) from box art you have (`<id>.png` or `.jpg`);
`game.ini` names them with `cover=` and `cover_hd=`. `usbcopy` puts them on the stick:
`usbcopy @host:<list>`, a line `<from> <to>` for each file.

The fonts are Inter Tight and JetBrains Mono (SIL Open Font License, in `font/src` with their
licences), made into the atlases by `tools/mk-font.py`.
