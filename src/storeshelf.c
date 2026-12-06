/* The store in the shelves (PLAN.md phase C, C2): the programs of the
   store's index that are not installed go on their section's shelf after
   the installed ones, dimmed; their page has Install. The index is the
   downloader's (dl.h): the checked index.ini and index.sig it keeps in
   <system folder>/.store/, read again here (and checked again) when its
   sequence number changes; the covers are in .store/img/<sha256>. */
#define GL_GLEXT_PROTOTYPES 1
#include <GL/gl.h>
#include <mx/mx.h>
#include <mx/sif.h>
#include <mx/proc.h>
#include <mx/thread.h>
#include <mx/vm.h>
#include <stdlib.h>
#include <string.h>

#include "dl.h"
#include "pn.h"
#include "store.h"

static u32 seen_seq = ~0u;
static char base[48];
static char *ini; /* the entries point into it */
static int loaded;
static struct dl_queue queue, ended;
static struct dl_index ix_last;
/* the downloader's converter, started by the shell for it (src/dl.h,
   struct dl_spawn): its job and process */
static int conv_job, conv_id;
static volatile int conv_ended = -1; /* its end's status, from the event thread */
static int game_on;
static void conv_step(void);
static int ix_known;
static u32 queue_at, ended_seq = ~0u;
static int watching; /* the Downloads page or the quick menu open: the queue more often */

static char *file_read(const char *path, u32 max, u32 *n) {
  int fd = mx_fio_open(path, MX_FIO_RDONLY);
  if (fd < 0)
    return 0;
  char *b = malloc(max + 1);
  int r = b ? mx_fio_read(fd, b, max) : -1;
  mx_fio_close(fd);
  if (r <= 0) {
    free(b);
    return 0;
  }
  b[r] = 0;
  *n = (u32)r;
  return b;
}

/* the downloader's index, read and checked: 0, or -1 (the shelf keeps
   what it had) */
static int index_load(void) {
  char p[96];
  u32 n, sn;
  mx_snprintf(p, sizeof p, "%s/.store/index.sig", base);
  char *sig = file_read(p, 128, &sn);
  mx_snprintf(p, sizeof p, "%s/.store/index.ini", base);
  char *b = sig ? file_read(p, INDEX_MAX, &n) : 0;
  if (!b) {
    free(sig);
    return -1;
  }
  int r = catalog_load(b, n, (const u8 *)sig, sn);
  free(sig);
  if (r < 0) {
    mx_printf("mxshell: the store's index: %s\n", catalog_error);
    free(b);
    loaded = 0;
    return -1;
  }
  free(ini);
  ini = b, loaded = 1;
  mx_printf("mxshell: the store's index of %s: %d programs\n", index_generated, nentries);
  return 0;
}

static void hex(const u8 *h, char *out) {
  static const char d[] = "0123456789abcdef";
  for (int i = 0; i < 32; i++)
    out[2 * i] = d[h[i] >> 4], out[2 * i + 1] = d[h[i] & 15];
  out[64] = 0;
}

static const struct entry *entry_of(const char *id) {
  for (int e = 0; loaded && e < nentries; e++)
    if (!strcmp(entries[e].id, id))
      return &entries[e];
  return 0;
}

void store_shelf_merge(void) {
  /* the store's tiles of before out (they are at the end) */
  int keep = ngames;
  while (keep > 0 && games[keep - 1].store)
    keep--;
  /* the installed ones with a newer version in the index (one installed by
     the store has its version in its game.ini; by hand: none) */
  for (int i = 0; i < keep; i++) {
    const struct entry *en = entry_of(games[i].dir);
    games[i].upd = en && en->kind != K_DATA && en->version && games[i].version[0] &&
                   strcmp(games[i].version, en->version);
    mx_snprintf(games[i].upd_version, sizeof games[i].upd_version, "%s", games[i].upd ? en->version : "");
  }
  for (int i = keep; i < ngames; i++)
    if (games[i].tex) {
      GLuint t = (GLuint)games[i].tex;
      glDeleteTextures(1, &t);
    }
  ngames = keep;
  if (!loaded)
    return;
  /* the device of the system folder: where the covers are */
  int dev = 0;
  for (int d = 0; d < ngdevs; d++)
    if (!strncmp(base, gdevs[d].root, strlen(gdevs[d].root)))
      dev = d;
  for (int e = 0; e < nentries; e++) {
    const struct entry *en = &entries[e];
    if (en->kind == K_DATA || en->kind == K_SYSTEM)
      continue;
    int there = 0;
    for (int i = 0; i < keep && !there; i++)
      there = !strcmp(games[i].dir, en->id);
    if (there)
      continue;
    struct game g;
    memset(&g, 0, sizeof g);
    g.store = 1;
    mx_snprintf(g.dir, sizeof g.dir, "%s", en->id);
    mx_snprintf(g.title, sizeof g.title, "%s", en->title ? en->title : en->id);
    mx_snprintf(g.year, sizeof g.year, "%s", en->year ? en->year : "");
    mx_snprintf(g.type, sizeof g.type, "%s", en->type ? en->type : "");
    mx_snprintf(g.desc, sizeof g.desc, "%s", en->description ? en->description : "");
    mx_snprintf(g.version, sizeof g.version, "%s", en->version ? en->version : "");
    if (en->cover.path) {
      char h[65];
      hex(en->cover.sha, h);
      mx_snprintf(g.cover_hd, sizeof g.cover_hd, "../.store/img/%s", h);
    }
    /* with the store's data for it (the demo), which its install brings
       when the game's own is not there */
    u32 bytes = en->size;
    for (int v = 0; v < en->nvers; v++)
      if (en->vers[v].data >= 0) {
        bytes += entries[en->vers[v].data].size;
        break;
      }
    g.size_kb = (bytes + 1023) / 1024;
    g.order = (u8)en->order;
    g.sec = en->section && (!strcmp(en->section, "apps") || !strcmp(en->section, "emulation")) ? SEC_APPS : SEC_GAMES;
    g.base = en->base;
    games_add(&g, dev);
  }
}

/* tests: the downloader's index waited for and read before the first
   search (PCSX2's interpreter gives the downloader little time beside the
   shell's frames) */
void store_shelf_wait(void) {
  struct dl_index x;
  while (dlc_index(&x) || x.state == DL_IX_NONE || x.state == DL_IX_LOADING)
    mx_sleep_us(250000);
  mx_printf("mxshell: the downloader's index: state %d, %s %s\n", x.state, x.title, x.message);
  if (x.state != DL_IX_READY)
    return;
  seen_seq = x.seq;
  mx_snprintf(base, sizeof base, "%s", x.base);
  index_load();
}

void store_shelf_step(void) {
  /* the index's number once a second; the queue more often while it has
     something */
  if (ticks % 60 == 7) {
    struct dl_index x;
    int r = dlc_index(&x);
    /* what goes wrong said once: the downloader not there (after 15 s),
       the index not loaded (its title and why) */
    static int told_none, told_failed;
    if (r < 0 && !told_none && ticks > 900) {
      told_none = 1;
      toast(N_WARN, "The store", "Its downloader is not running", 0);
      mx_printf("mxshell: the downloader does not answer\n");
    }
    if (r == 0) {
      ix_last = x, ix_known = 1;
      if (x.state == DL_IX_FAILED && !told_failed) {
        told_failed = 1;
        toast(N_WARN, x.title[0] ? x.title : "The store", x.message, 0);
        mx_printf("mxshell: the store's index: %s: %s\n", x.title, x.message);
      }
      if (x.state == DL_IX_READY)
        told_failed = 0;
    }
    if (r == 0 && x.state == DL_IX_READY && x.seq != seen_seq) {
      seen_seq = x.seq;
      mx_snprintf(base, sizeof base, "%s", x.base);
      /* the installs changed too: the shelves again, the store's after */
      if (index_load() == 0)
        games_search();
    }
  }
  if (ticks - queue_at >= (watching ? 6u : queue.n ? 15u : 60u)) {
    queue_at = ticks;
    if (queue.n || conv_id || conv_ended != -1)
      conv_step();
    u32 was_n = queue.n, was_done = queue.done_seq;
    if (dlc_queue(&queue))
      memset(&queue, 0, sizeof queue);
    if (queue.n != was_n || queue.done_seq != was_done)
      shell_changed(); /* the tray's count, a tile's state */
    /* the ended ones when a job ended */
    if (queue.done_seq != ended_seq && dlc_done(&ended) == 0)
      ended_seq = queue.done_seq;
  }
  watching = 0;
}

/* the store's state in words (Settings > System) */
void store_index_text(char *s, u32 n) {
  if (!ix_known)
    mx_snprintf(s, n, "The downloader is not running");
  else if (ix_last.state == DL_IX_READY)
    mx_snprintf(s, n, "%d programs in the store%s", loaded ? nentries : 0, loaded ? "" : " (not read)");
  else if (ix_last.state == DL_IX_FAILED)
    mx_snprintf(s, n, "%s: %s", ix_last.title, ix_last.message);
  else
    mx_snprintf(s, n, "Loading the store's index");
}

const struct dl_queue *store_queue(void) { return &queue; }
const struct dl_queue *store_ended(void) { return &ended; }
void store_watch(void) { watching = 1; }
void store_poll_now(void) { queue_at = 0; }

int store_game_of(const char *id) {
  int found = -1;
  for (int i = 0; i < ngames; i++)
    if (!strcmp(games[i].dir, id) && (found < 0 || !games[i].store))
      found = i; /* the installed one first */
  return found;
}

const char *store_title(const char *id) {
  int g = store_game_of(id);
  if (g >= 0)
    return games[g].title;
  /* not on a shelf (game data): the index's title */
  for (int e = 0; loaded && e < nentries; e++)
    if (!strcmp(entries[e].id, id) && entries[e].title)
      return entries[e].title;
  return id;
}

int store_data(const char *game, int k, const char **id, const char **name, const char **file) {
  const struct entry *en = entry_of(game);
  for (int v = 0; en && v < en->nvers; v++)
    if (en->vers[v].data >= 0 && k-- == 0) {
      *id = entries[en->vers[v].data].id, *name = en->vers[v].name, *file = en->vers[v].file;
      return 1;
    }
  return 0;
}

/* how far a job is, from 0 to 1 across all its steps (the downloader
   counts it) */
float store_item_frac(const struct dl_item *it) {
  return it->phase == DL_P_WAIT ? 0 : (float)it->permille / 1000.0f;
}

int store_installing(const char *id) {
  for (u32 i = 0; i < queue.got; i++)
    if (!strcmp(queue.item[i].id, id) && queue.item[i].what == DL_W_INSTALL && queue.item[i].fresh)
      return 1;
  return 0;
}

const char *store_job_state(const char *id, float *pct) {
  static char s[40];
  *pct = -1;
  for (u32 i = 0; i < queue.got; i++) {
    const struct dl_item *it = &queue.item[i];
    if (strcmp(it->id, id))
      continue;
    if (it->phase == DL_P_WAIT) {
      mx_snprintf(s, sizeof s, "Queued: %s", i == 1 ? "2nd" : i == 2 ? "3rd" : "next");
      if (i > 2)
        mx_snprintf(s, sizeof s, "Queued: %uth", i + 1);
      return s;
    }
    *pct = store_item_frac(it);
    u32 n = (u32)(*pct * 100);
    if (it->held)
      mx_snprintf(s, sizeof s, "Paused while you play");
    else if (it->phase == DL_P_DOWNLOAD)
      mx_snprintf(s, sizeof s, "Downloading %u%%", n);
    else if (it->phase == DL_P_CONVERT)
      mx_snprintf(s, sizeof s, "Optimising for PS2 %u%%", n);
    else
      mx_snprintf(s, sizeof s, "Installing %u%%", n);
    return s;
  }
  return 0;
}

int store_install(int g) {
  char why[60];
  int r = dlc_add(games[g].dir, DL_W_INSTALL, 0, why, sizeof why);
  if (r <= 0) {
    toast(N_WARN, games[g].title, why, 0);
    return -1;
  }
  toast(N_INFO, games[g].title, "In Downloads", 0);
  queue_at = 0; /* the queue at the next frame */
  memset(&queue, 0, sizeof queue);
  return 0;
}

int store_busy(void) { return queue.n != 0; }


/* a game runs (1) or none (0): the downloader's converting waits meanwhile */
void store_game_runs(int on) {
  char why[60];
  game_on = on;
  if (on && conv_id > 0) {
    mx_printf("mxshell: the converter (job %d) ended for the game\n", conv_job);
    mx_proc_kill(conv_id, 2);
  }
  dlc_op(DL_GAME, 0, on, why, sizeof why);
}

/* main.c's event thread: a process ended; 1 when it was the converter */
int store_proc_ended(int proc, int status) {
  if (proc <= 0 || proc != conv_id)
    return 0;
  conv_ended = status;
  return 1;
}

static void conv_step(void) {
  char why[60];
  if (conv_ended != -1) {
    int st = conv_ended;
    conv_ended = -1;
    struct dl_req q;
    memset(&q, 0, sizeof q);
    q.op = DL_CONVERTED, q.job = conv_job, q.dir = st;
    struct dl_reply r;
    dlc_ask(&q, &r, sizeof r);
    mx_printf("mxshell: the converter (job %d) ended with %d\n", conv_job, st);
    conv_job = conv_id = 0;
  }
  struct dl_req q;
  memset(&q, 0, sizeof q);
  q.op = DL_SPAWN;
  struct dl_spawn x;
  memset(&x, 0, sizeof x);
  if (dlc_ask(&q, &x, sizeof x) < (int)sizeof x)
    return;
  if (x.kill > 0 && x.kill == conv_job && conv_id > 0)
    mx_proc_kill(conv_id, 2);
  if (x.job > 0 && !conv_id && !game_on) {
    int id = mx_proc_spawn_bg(x.dir, (int)x.argc, x.args, x.len, 0);
    mx_printf("mxshell: the downloader's converter (job %d) in %s: process %d\n", x.job, x.dir, id);
    conv_job = x.job, conv_id = id > 0 ? id : 0;
    memset(&q, 0, sizeof q);
    q.op = DL_SPAWNED, q.job = x.job, q.dir = id;
    struct dl_reply r;
    dlc_ask(&q, &r, sizeof r);
    (void)why;
  }
}

/* the downloader has work: the index not there yet, or jobs */
int store_wants_time(void) {
  return queue.n != 0 || !ix_known || ix_last.state == DL_IX_LOADING || ix_last.state == DL_IX_NONE;
}

/* ---- updates (C4) ---- */

int store_update(int g) {
  char why[60];
  int r = dlc_add(games[g].dir, DL_W_INSTALL, game_root(g), why, sizeof why);
  if (r <= 0) {
    toast(N_WARN, games[g].title, why, 0);
    return -1;
  }
  toast(N_INFO, games[g].title, "Its update is in Downloads", 0);
  queue_at = 0;
  return 0;
}

int store_cancel(const char *id) {
  for (u32 i = 0; i < queue.got; i++)
    if (!strcmp(queue.item[i].id, id)) {
      char why[60];
      int r = dlc_op(DL_CANCEL, queue.item[i].job, 0, why, sizeof why);
      if (r < 0)
        toast(N_WARN, store_title(id), why, 0);
      else
        toast(N_INFO, store_title(id), "Taken out of Downloads", 0);
      queue_at = 0;
      return r;
    }
  return -1;
}

void store_check(void) {
  char why[60];
  if (dlc_op(DL_CHECK, 0, 0, why, sizeof why) < 0)
    toast(N_WARN, "Updates", why, 0);
  else
    toast(N_INFO, "Looking for updates", "A note comes when there is one", 0);
}

const char *shell_self;

/* the shell's folder: argv[0] up to its last slash */
static void shell_dir(char *out, u32 n) {
  mx_snprintf(out, n, "%s", shell_self ? shell_self : "");
  char *s = strrchr(out, '/');
  if (s)
    *s = 0;
  else
    out[0] = 0;
}

int store_shell_versions(char *have, u32 hn, char *want, u32 wn) {
  have[0] = want[0] = 0;
  char p[96];
  shell_dir(p, sizeof p);
  if (p[0]) {
    mx_snprintf(p + strlen(p), sizeof p - strlen(p), "/game.ini");
    u32 n;
    char *b = file_read(p, 2048, &n);
    for (char *l = b; l && *l;) {
      char *e = strchr(l, '\n');
      if (e)
        *e = 0;
      if (!strncmp(l, "version=", 8)) {
        mx_snprintf(have, hn, "%s", l + 8);
        char *cr = strchr(have, '\r');
        if (cr)
          *cr = 0;
      }
      l = e ? e + 1 : l + strlen(l);
    }
    free(b);
  }
  const struct entry *en = entry_of("mxshell");
  if (en && en->version)
    mx_snprintf(want, wn, "%s", en->version);
  return have[0] && want[0] && strcmp(have, want);
}

/* the shell's update writes MXSHELL.ELF while the shell runs from it: its
   pages are made resident first (as the downloader's own, install.c), the
   new one runs from the next start */
extern char __text_start[], __bss_start[];
int store_shell_update(void) {
  static int pinned;
  if (!pinned && mx_vm_active())
    pinned = mx_vm_pin(__text_start, (u32)(__bss_start - __text_start), 0) == 0;
  mx_printf("mxshell: its own pages %s\n", pinned ? "pinned" : "not pinned");
  char root[16], why[60];
  mx_snprintf(root, sizeof root, "%s", shell_self ? shell_self : "");
  char *c = strchr(root, ':');
  if (c)
    c[1] = 0;
  else
    root[0] = 0;
  int r = dlc_add("mxshell", DL_W_INSTALL, root, why, sizeof why);
  if (r <= 0) {
    toast(N_WARN, "MXSHELL", why, 0);
    return -1;
  }
  toast(N_INFO, "MXSHELL", "In Downloads: used from the next start", 0);
  queue_at = 0;
  return 0;
}
