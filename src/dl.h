/* The downloader: the shell's second role (PLAN.md, phase C), a process
   beside the shell (MXSHELL.ELF downloader) that does all of the network
   and of the store's file work in a queue. The shell asks on its port
   (<mx/msg.h>), the downloader answers; what it found or finished it says
   by the kernel's notifications.

   The index itself goes through files: the downloader writes the checked
   index.ini and index.sig to <system folder>/.store/ (the covers in
   .store/img/<sha256>), and its sequence number in DL_INDEX's reply changes
   when it did, or when it read the devices' installs again. */
#ifndef MXSHELL_DL_H
#define MXSHELL_DL_H

#include <mx/types.h>

#define DL_PORT "mxdl"
#define DL_ARG "downloader" /* argv[1] of the downloader's process */

enum {
  DL_ADD = 1, /* id, what, dev: a job in the queue; reply: its number (> 0), or < 0 and why */
  DL_CANCEL,  /* job: out of the queue, or the one running stopped */
  DL_MOVE,    /* job, dir (-1 up, 1 down) in the waiting ones */
  DL_PAUSE,   /* dir 1 paused (the running one finishes its part), 0 going on */
  DL_QUEUE,   /* from: up to DL_QMAX jobs from the from-th */
  DL_INDEX,   /* the index's state */
  DL_CHECK,   /* the index again now (updates) */
  DL_DONE,    /* the jobs that ended last, the last first (struct dl_queue: phase
                 DL_P_DONE, _FAILED or _CANCELLED, done: mx_time's seconds then) */
  DL_GAME,    /* the shell: dir 1 a game runs (converting waits), 0 none */
  DL_PROGRESS, /* a converter (struct dl_progress), no reply wanted but 0 */
  DL_SPAWN,   /* the shell: a converter to start for the downloader? (struct dl_spawn) */
  DL_SPAWNED, /* the shell: job's converter is process dir (< 0: it did not start) */
  DL_CONVERTED, /* the shell: job's converter ended with status dir */
};

/* Until a process beside can start one (the kernel starts a program through
   the front), the shell starts the downloader's converters (mx_proc_spawn_bg)
   while it is in front and no game runs, ends one when a game starts or the
   job is cancelled (kill), and passes its end on (DL_CONVERTED). */
struct dl_spawn {
  s32 job;        /* > 0: start this one; 0 none */
  s32 kill;       /* > 0: end this job's converter */
  u32 argc, len;
  char dir[64];   /* its directory */
  char args[176]; /* argc words, each with its 0 */
};

/* Converting in the background (PLAN.md C7): an install's last step: the
   downloader starts the installed program's setup= program (game.ini) in
   its directory, with its setup_args= ({data}, {version}) and "bg=<job>":
   it works without a screen or the pads, says how far it is on the port
   DL_PORT with DL_PROGRESS messages, and ends with 0 (done or nothing to
   do), 1 (failed) or 2 (stopped). It is stopped (mx_proc_kill) while a game
   runs, and started again after it: what it made half is not used (its
   stamp is written last). */
struct dl_progress {
  u32 op;          /* DL_PROGRESS */
  s32 job;         /* its bg=<job> */
  u32 done, total; /* any unit: the bar is done / total */
  char what[48];   /* what it makes now: "Textures", "Sounds" */
};

/* what a job is */
/* what a job is. An install or data job is the whole of it, its steps
   one after the other: downloaded (a game installed: then the store's data
   for it, the demo), unpacked, converted (its setup= program; a data job's:
   the game's whose data it is); then the next job. While a game runs only
   downloading goes on: the other steps wait for its end */
enum {
  DL_W_INSTALL, /* the program: installed, or updated */
  DL_W_DATA,    /* a game's data (a data entry of the index) */
  DL_W_REMOVE,
  DL_W_CONVERT, /* its setup= program in the background, alone */
};

/* its phase (as the store's PH_*), and waiting */
enum { DL_P_WAIT = 100, DL_P_DOWNLOAD = 0, DL_P_CHECK, DL_P_UNPACK, DL_P_DONE, DL_P_FAILED, DL_P_CANCELLED,
       DL_P_CONVERT = 50 /* its setup= program runs (dl_item.id: what it makes, in rate's place: none) */ };

struct dl_req {
  u32 op;
  s32 job, dir, from;
  u8 what, pad[3];
  char dev[12]; /* "usb0:", "" the first one */
  char id[32];
};

struct dl_reply {
  s32 r;
  char why[60];
};

#define DL_QMAX 5
struct dl_item {
  s32 job;
  u8 what, phase; /* phase: its step (DL_P_DOWNLOAD, _UNPACK, _CONVERT), or DL_P_WAIT */
  u8 fresh;       /* an install, not an update */
  u8 held;        /* the step waits for a game's end */
  u32 done, total; /* the step's: bytes of the job's downloads, files or KB
                      (unpack), the converter's units; waiting: total the bytes
                      to download */
  u16 permille;   /* how far the whole job is (all its steps), in thousandths */
  u16 pad;
  u32 rate;       /* KB/s */
  char id[24];
};

struct dl_queue {
  u32 n;      /* jobs in the queue (the running one first) */
  u32 paused;
  u32 got;    /* of them in item */
  u32 done_seq; /* changes when a job ended */
  struct dl_item item[DL_QMAX];
};

enum { DL_IX_NONE, DL_IX_LOADING, DL_IX_READY, DL_IX_FAILED };
struct dl_index {
  u32 seq;   /* changes when the files in .store/ or the installs changed */
  s32 state; /* DL_IX_* */
  char base[48]; /* where .store/ is: "usb0:/PS2MAX" */
  char title[48], message[96];
};

/* the downloader's main (store/src/dl.c) */
int dl_main(int argc, char **argv);

/* the shell's side (src/dlc.c): the downloader started beside the shell,
   and its port */
void dlc_start(const char *self);
int dlc_ask(const struct dl_req *q, void *reply, u32 max); /* the reply's length, < 0 none */
int dlc_add(const char *id, int what, const char *dev, char *why, u32 n);
int dlc_queue(struct dl_queue *q); /* 0, or -1 */
int dlc_done(struct dl_queue *q);  /* DL_DONE's: 0, or -1 */
int dlc_op(int op, int job, int dir, char *why, u32 n); /* CANCEL, MOVE, PAUSE, CHECK: 0, or < 0 and why */
int dlc_index(struct dl_index *x); /* 0, or -1 */
void dlc_stop(void);               /* tests: the one this shell started ended */

#endif
