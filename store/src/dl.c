/* The downloader: the shell's second role (src/dl.h, PLAN.md phase C). The
   store's worker (fetch.c, install.c, unpack.c) without screens, in a
   process of its own beside the shell: a queue of jobs, one worked at a
   time on the worker thread; the main thread answers the shell on the port
   DL_PORT and takes the kernel's events there (devices, the network).

   A job is a whole program, one step after the other: its archive
   downloaded (a game's: then the store's data for it, the demo), unpacked
   (both), its setup= program run (converting: a process the shell starts);
   only then the next job. While a game runs only downloading goes on: the
   other steps wait for its end.

   Updates (C4): the index again at the start, every 6 hours and when the
   network comes up; a program with a newer version than the one installed
   is put in the queue by itself while the user keeps it up to date (the
   setting store.<id>.auto: not "0", the default), else the kernel's
   notification says so, once a version. mx OS's own (kind=system: the
   shell) only that notification: they are updated from Settings > System.

   Arguments after DL_ARG (tests, as the store's): base=<url or dir/>,
   dev=host, dev=hostonly, every=<seconds> (the check's period). */
#include <mx/kernel.h>
#include <mx/msg.h>
#include <mx/mx.h>
#include <mx/net.h>
#include <mx/notify.h>
#include <mx/proc.h>
#include <mx/setting.h>
#include <mx/thread.h>
#include <mx/time.h>
#include <stdlib.h>
#include <string.h>

#include "dl.h"
#include "store.h"

#define QMAX 16
/* a job's steps, in this order; the ones it does not have are skipped */
enum { S_FETCH, S_FETCH_DATA, S_INSTALL, S_INSTALL_DATA, S_CONVERT, S_REMOVE, S_END };
struct qjob {
  int num, what, dev, update;
  int data; /* a game installed: the store's data for it (its entry), in the same job; -1 none */
  int step;
  char id[24];
};
static struct qjob q[QMAX]; /* q[0] runs when running */
static int nq, running, paused, next_num = 1;
static u32 done_seq, index_seq;
static int want_index = 1, want_scan;
static int internal; /* the job running is the index (J_INDEX) or a scan (J_SCAN), else 0 */
static int lock = -1;
static char keep_dir[64];
static int kept; /* the index written to a drive's .store/ (else again when one comes) */
/* converting (C7): the setup= program running beside, its job's progress;
   a game runs: converting waits */
static int conv_proc, conv_done, conv_total, game_runs, conv_kill;
static int conv_silent; /* ended for saying nothing: not made, at its next start */
static s64 conv_heard; /* mx_time when the converter was last heard of */
#define CONV_SILENT 60  /* seconds without a word: not one for the background */
/* the converter the shell is to start (DL_SPAWN), until it says it did */
static struct dl_spawn conv_want;
/* the jobs that ended last, the last first (DL_DONE) */
static struct dl_item ended[DL_QMAX];
static int nended;
/* the updates told of already: id and version, a few */
#define TOLD_MAX 16
static struct {
  char id[24], version[24];
} told[TOLD_MAX];
static int ntold;
static u32 every = 6u * 3600u; /* seconds between two checks */
static u32 net_ip;             /* the address seen last: a new one, a check */

static int entry_of(const char *id) {
  for (int i = 0; i < nentries; i++)
    if (!strcmp(entries[i].id, id))
      return i;
  return -1;
}

static int convert_start(int e, int dev, int num);
static int conv_target(const struct qjob *j);
static void finish(int phase, const char *why);

static int has_step(const struct qjob *j, int s) {
  switch (s) {
  case S_FETCH:
  case S_INSTALL: return j->what == DL_W_INSTALL || j->what == DL_W_DATA;
  case S_FETCH_DATA:
  case S_INSTALL_DATA: return j->data >= 0;
  case S_CONVERT: return j->what != DL_W_REMOVE;
  case S_REMOVE: return j->what == DL_W_REMOVE;
  }
  return 0;
}
static void step_next(struct qjob *j) {
  do
    j->step++;
  while (j->step < S_END && !has_step(j, j->step));
}
static void job_init(struct qjob *j, int what, int dev, const char *id) {
  memset(j, 0, sizeof *j);
  j->num = next_num++, j->what = what, j->dev = dev, j->data = -1, j->step = -1;
  mx_snprintf(j->id, sizeof j->id, "%s", id);
  step_next(j);
}

/* the next thing for the worker: the index, the devices' installs, else
   the first of the queue. Under the lock; the worker is free */
static void kick(void) {
  if (worker_busy() || running)
    return;
  if (want_index) {
    want_index = 0;
    if (nsdevs) {
      mx_snprintf(keep_dir, sizeof keep_dir, "%s/.store", sdevs[0].base);
      index_keep = keep_dir;
    }
    internal = J_INDEX;
    mx_printf("dl: the index from %s\n", site_base);
    worker_job(J_INDEX, 0, 0, 0);
    return;
  }
  if (index_state != IX_READY)
    return;
  if (want_scan) {
    want_scan = 0;
    internal = J_SCAN;
    worker_job(J_SCAN, 0, 0, 0);
    return;
  }
  if (paused || !nq)
    return;
  struct qjob *j = &q[0];
  /* while a game runs only downloading: the rest waits for its end */
  if (game_runs && j->step != S_FETCH && j->step != S_FETCH_DATA)
    return;
  int e = entry_of(j->id);
  if (e < 0 || j->dev >= nsdevs) {
    /* gone from a newer index, or its device went */
    memmove(q, q + 1, (u32)(nq - 1) * sizeof *q), nq--;
    done_seq++;
    kick();
    return;
  }
  running = 1;
  switch (j->step) {
  case S_FETCH: worker_job(J_FETCH, e, j->dev, 0); return;
  case S_FETCH_DATA: worker_job(J_FETCH, j->data, j->dev, 0); return;
  case S_INSTALL: worker_job(J_INSTALL, e, j->dev, 0); return;
  case S_INSTALL_DATA: worker_job(J_INSTALL, j->data, j->dev, 0); return;
  case S_REMOVE: worker_job(J_REMOVE, e, j->dev, 0); return;
  }
  /* S_CONVERT: the game's setup= program, when it has one and its data */
  int c = conv_target(j);
  if (c < 0 || convert_start(c, entries[c].on_dev, j->num) < 0) {
    running = 0;
    finish(DL_P_DONE, 0);
    kick();
  }
}

/* the covers of the index in .store/img, so the shell finds them there */
static void covers_keep(void) {
  for (int i = 0; i < nentries; i++) {
    if (!entries[i].cover.path)
      continue;
    u32 n;
    u8 *b = pic_bytes(&entries[i].cover, COVER_BYTES, &n);
    free(b);
  }
}

static int queued(const char *id) {
  for (int i = 0; i < nq; i++)
    if (!strcmp(q[i].id, id))
      return 1;
  return 0;
}

/* the user keeps program id up to date (store.<id>.auto, on by default) */
static int auto_on(const char *id) {
  char k[MX_SETTING_KEY], v[8];
  mx_snprintf(k, sizeof k, "store.%s.auto", id);
  return mx_setting_get(k, v, sizeof v) < 0 || strcmp(v, "0");
}

/* the updates in a new index: into the queue, or told of. Under the lock */
static void updates(void) {
  for (int i = 0; i < nentries; i++) {
    const struct entry *e = &entries[i];
    if (e->kind == K_DATA || e->on_dev < 0 || !e->on_version[0] || !e->version)
      continue;
    if (!e->partial && !strcmp(e->on_version, e->version))
      continue;
    if (queued(e->id))
      continue;
    if (e->kind != K_SYSTEM && auto_on(e->id) && nq < QMAX && e->on_dev < nsdevs && sdevs[e->on_dev].writable) {
      struct qjob *j = &q[nq++];
      job_init(j, DL_W_INSTALL, e->on_dev, e->id);
      j->update = 1;
      mx_printf("dl: job %d: update %s %s to %s\n", j->num, e->id, e->on_version, e->version);
      continue;
    }
    int k = 0;
    while (k < ntold && (strcmp(told[k].id, e->id) || strcmp(told[k].version, e->version)))
      k++;
    if (k < ntold)
      continue;
    if (ntold == TOLD_MAX)
      memmove(told, told + 1, (TOLD_MAX - 1) * sizeof *told), ntold--;
    mx_snprintf(told[ntold].id, sizeof told[ntold].id, "%s", e->id);
    mx_snprintf(told[ntold].version, sizeof told[ntold].version, "%s", e->version);
    ntold++;
    char title[MX_NOTIFY_TITLE], text[64];
    mx_snprintf(title, sizeof title, "%s %s", e->title ? e->title : e->id, e->version);
    mx_snprintf(text, sizeof text, "%s", e->kind == K_SYSTEM ? "An update: Settings > System" : "An update: on its page");
    mx_notify(MX_NOTIFY_PROGRAM, 0, title, text);
    mx_printf("dl: update of %s there: %s to %s\n", e->id, e->on_version, e->version);
  }
}

/* the check every so often: its own thread, asleep between them */
static void check_thread(void *arg) {
  (void)arg;
  for (;;) {
    for (u32 s = 0; s < every; s += 10)
      mx_sleep_us(10000000);
    mx_sema_wait(lock);
    mx_printf("dl: looking for updates\n");
    want_index = 1;
    kick();
    mx_sema_signal(lock);
  }
}

/* ---- converting (C7) ---- */

/* the installed game.ini's keys a converter needs (the index has the
   catalogue's, the package brings these) */
static struct {
  char setup[32], args[96], data[64], versions[160];
} gi;
static int gi_read(const struct entry *en, int dev) {
  char p[160];
  memset(&gi, 0, sizeof gi);
  install_path(p, sizeof p, dev, en->id, "game.ini");
  int fd = mx_fio_open(p, MX_FIO_RDONLY);
  if (fd < 0)
    return -1;
  static char b[2048];
  int n = mx_fio_read(fd, b, sizeof b - 1);
  mx_fio_close(fd);
  b[n > 0 ? n : 0] = 0;
  for (char *l = b; *l;) {
    char *e = strchr(l, '\n');
    if (e)
      *e = 0;
    char *cr = strchr(l, '\r');
    if (cr)
      *cr = 0;
    if (!strncmp(l, "setup=", 6))
      mx_snprintf(gi.setup, sizeof gi.setup, "%s", l + 6);
    else if (!strncmp(l, "setup_args=", 11))
      mx_snprintf(gi.args, sizeof gi.args, "%s", l + 11);
    else if (!strncmp(l, "data=", 5))
      mx_snprintf(gi.data, sizeof gi.data, "%s", l + 5);
    else if (!strncmp(l, "versions=", 9))
      mx_snprintf(gi.versions, sizeof gi.versions, "%s", l + 9);
    l = e ? e + 1 : l + strlen(l);
  }
  return gi.setup[0] ? 0 : -1;
}

/* the version word for {version}: <game>/.version, else the first of
   versions= whose file is in the data directory, else the first */
static void version_word(const struct entry *en, int dev, const char *data, char *out, u32 n) {
  out[0] = 0;
  const char *vs = gi.versions[0] ? gi.versions : 0;
  if (!vs)
    return;
  char p[160], w[24];
  install_path(p, sizeof p, dev, en->id, ".version");
  int fd = mx_fio_open(p, MX_FIO_RDONLY);
  if (fd >= 0) {
    int r = mx_fio_read(fd, w, sizeof w - 1);
    mx_fio_close(fd);
    w[r > 0 ? r : 0] = 0;
    for (int k = 0; w[k]; k++)
      if (w[k] == '\r' || w[k] == '\n' || w[k] == ' ')
        w[k] = 0;
    if (w[0]) {
      mx_snprintf(out, n, "%s", w);
      return;
    }
  }
  /* name:file:word,... */
  char list[256], first[24] = "";
  mx_snprintf(list, sizeof list, "%s", vs);
  for (char *s = list; s && *s;) {
    char *next = strchr(s, ',');
    if (next)
      *next++ = 0;
    char *f = strchr(s, ':'), *wd = f ? strchr(f + 1, ':') : 0;
    if (f && wd) {
      *wd++ = 0;
      if (!first[0])
        mx_snprintf(first, sizeof first, "%s", wd);
      char game[160];
      install_path(game, sizeof game, dev, en->id, 0);
      mx_snprintf(p, sizeof p, "%s/%s/%s", game, data, f + 1);
      int h = mx_fio_open(p, MX_FIO_RDONLY);
      if (h >= 0) {
        mx_fio_close(h);
        mx_snprintf(out, n, "%s", wd);
        return;
      }
    }
    s = next;
  }
  mx_snprintf(out, n, "%s", first);
}

/* its setup= program beside, in its directory: 0, or -1 */
static int convert_start(int e, int dev, int num) {
  const struct entry *en = &entries[e];
  if (gi_read(en, dev) < 0)
    return -1;
  const char *setup = gi.setup, *sargs = gi.args[0] ? gi.args : 0;
  const char *data = gi.data[0] ? gi.data : ".";
  char ver[24];
  version_word(en, dev, data, ver, sizeof ver);
  static char dir[160], args[320];
  install_path(dir, sizeof dir, dev, en->id, "");
  int n = mx_snprintf(args, sizeof args, "%s%s", dir, setup) + 1, argc = 1;
  /* setup_args=, {data} and {version} in place, then bg=<job> */
  for (const char *s = sargs ? sargs : ""; *s && n < (int)sizeof args - 40;) {
    while (*s == ' ')
      s++;
    if (!*s)
      break;
    while (*s && *s != ' ' && n < (int)sizeof args - 40) {
      if (!strncmp(s, "{data}", 6))
        n += mx_snprintf(args + n, sizeof args - (u32)n, "%s", data), s += 6;
      else if (!strncmp(s, "{version}", 9))
        n += mx_snprintf(args + n, sizeof args - (u32)n, "%s", ver), s += 9;
      else
        args[n++] = *s++;
    }
    args[n++] = 0, argc++;
  }
  n += mx_snprintf(args + n, sizeof args - (u32)n, "bg=%d", num) + 1, argc++;
  conv_done = conv_total = 0, conv_proc = 0, conv_kill = 0;
  if ((u32)n > sizeof conv_want.args || strlen(dir) >= sizeof conv_want.dir)
    return -1;
  /* the shell starts it (struct dl_spawn) */
  memset(&conv_want, 0, sizeof conv_want);
  conv_want.job = num, conv_want.argc = (u32)argc, conv_want.len = (u32)n;
  memcpy(conv_want.args, args, (u32)n);
  mx_snprintf(conv_want.dir, sizeof conv_want.dir, "%s", dir);
  mx_printf("dl: job %d: convert %s (%s in %s), the shell starts it\n", num, en->id, setup, dir);
  return 0;
}

/* the game a job's S_CONVERT converts: the program installed, or the game
   whose data was installed, when it has a setup= program and its data is
   there; -1 none */
static int conv_target(const struct qjob *j) {
  int d = entry_of(j->id);
  for (int i = 0; d >= 0 && i < nentries; i++) {
    const struct entry *en = &entries[i];
    int mine = i == d;
    for (int v = 0; !mine && v < en->nvers; v++)
      mine = en->vers[v].data == d;
    if (!mine || en->kind == K_DATA || en->on_dev < 0 || gi_read(en, en->on_dev) < 0)
      continue;
    if (en->needs && en->needs[0] && !needs_there(en, en->on_dev))
      continue;
    return i;
  }
  return -1;
}

/* a job that did not end well: its archives in .store/ removed */
static void archives_drop(const struct qjob *j) {
  if (j->what != DL_W_INSTALL && j->what != DL_W_DATA)
    return;
  int e = entry_of(j->id);
  char p[128];
  if (e >= 0 && j->dev < nsdevs)
    archive_path(p, sizeof p, &entries[e], j->dev), mx_fio_remove(p);
  if (j->data >= 0 && j->dev < nsdevs)
    archive_path(p, sizeof p, &entries[j->data], j->dev), mx_fio_remove(p);
}

/* q[0] ends (DL_P_DONE, _FAILED or _CANCELLED; why: its notification's
   text): out of the queue, told, and in ended[]. Under the lock, the
   worker free */
static void finish(int phase, const char *why) {
  struct qjob j = q[0];
  memmove(q, q + 1, (u32)(nq - 1) * sizeof *q), nq--;
  done_seq++;
  index_seq++; /* what is on the drives changed */
  if (phase != DL_P_DONE)
    archives_drop(&j);
  int e = entry_of(j.id);
  const char *t = e >= 0 && entries[e].title ? entries[e].title : j.id;
  char title[MX_NOTIFY_TITLE];
  title[0] = 0;
  if (phase == DL_P_DONE && j.what == DL_W_CONVERT) {
    if (why)
      mx_snprintf(title, sizeof title, "%s", t);
  } else if (phase == DL_P_DONE)
    mx_snprintf(title, sizeof title, "%s %s", t,
                j.what == DL_W_REMOVE ? "removed" : j.update ? "updated"
                : e >= 0 && entries[e].kind == K_GAME ? "is ready to play" : "installed");
  else if (phase == DL_P_FAILED && (j.step == S_FETCH_DATA || j.step == S_INSTALL_DATA))
    mx_snprintf(title, sizeof title, "%s: its data not installed", t);
  else if (phase == DL_P_FAILED)
    mx_snprintf(title, sizeof title, "%s not %s", t, j.what == DL_W_REMOVE ? "removed" : j.what == DL_W_CONVERT ? "converted"
                : j.update ? "updated" : "installed");
  if (title[0])
    mx_notify(MX_NOTIFY_PROGRAM, 0, title, why ? why : e >= 0 && entries[e].version ? entries[e].version : "");
  memmove(ended + 1, ended, (DL_QMAX - 1) * sizeof *ended);
  memset(&ended[0], 0, sizeof ended[0]);
  ended[0].job = j.num, ended[0].what = (u8)j.what, ended[0].phase = (u8)phase;
  ended[0].done = (u32)mx_time();
  mx_snprintf(ended[0].id, sizeof ended[0].id, "%s", j.id);
  if (nended < DL_QMAX)
    nended++;
  mx_printf("dl: job %d %s: %s %s\n", j.num, j.id,
            phase == DL_P_DONE ? "done" : phase == DL_P_CANCELLED ? "cancelled" : "FAILED", why ? why : "");
}

/* the converter ended (its MX_EVENT_END), or was stopped for a game */
static void convert_end(int status, int stopped) {
  struct qjob j = q[0];
  if (conv_silent)
    status = 1, conv_silent = 0;
  running = 0, conv_proc = 0, conv_kill = 0;
  if (stopped) {
    /* waits for the game's end */
    mx_printf("dl: job %d %s: converting waits for the game\n", j.num, j.id);
    return;
  }
  mx_printf("dl: job %d %s: converted, status %d\n", j.num, j.id, status);
  /* an install is done however its converter ended: the game makes what
     is missing at its next start */
  const char *later = status ? "Its data is made at its next start" : 0;
  if (j.what == DL_W_CONVERT)
    finish(status == 0 ? DL_P_DONE : status == 2 ? DL_P_CANCELLED : DL_P_FAILED, status == 2 ? 0 : later);
  else
    finish(DL_P_DONE, later);
}

/* after each job, on the worker's thread */
static void done(void) {
  mx_sema_wait(lock);
  if (running) {
    /* a step of q[0] */
    running = 0;
    if (job.phase == PH_DONE) {
      if (q[0].step >= S_INSTALL)
        index_seq++; /* the installs changed */
      step_next(&q[0]);
      if (q[0].step == S_END)
        finish(DL_P_DONE, 0);
      else
        mx_printf("dl: job %d %s: step %d next\n", q[0].num, q[0].id, q[0].step);
    } else
      finish(job.phase == PH_CANCELLED ? DL_P_CANCELLED : DL_P_FAILED, job.message);
  } else if (internal == J_INDEX) {
    internal = 0;
    for (int i = 0; i < nentries; i++)
      covers[i].state = PIC_NONE; /* the worker makes no textures here */
    if (index_state == IX_READY) {
      int keep = index_keep != 0;
      index_keep = 0;
      kept |= keep;
      if (keep) {
        mx_sema_signal(lock);
        covers_keep();
        mx_sema_wait(lock);
      }
      updates();
      index_seq++;
    }
  } else if (internal == J_SCAN) {
    internal = 0;
    index_seq++;
  }
  kick();
  mx_sema_signal(lock);
}

/* how far a job is, in thousandths: one count across its steps, each
   step weighed by the bytes it handles, unpacking UNPACK_W and converting
   CONVERT_W times as much as downloading (estimates). A game counts with
   a converter until it shows to have none (the package says it); then
   the count moves forward */
#define UNPACK_W 1
#define CONVERT_W 2
static u32 job_permille(const struct qjob *j, int run) {
  if (j->what == DL_W_CONVERT || j->what == DL_W_REMOVE) {
    u32 n = j->what == DL_W_CONVERT ? (u32)conv_total : job.nfiles;
    u32 k = j->what == DL_W_CONVERT ? (u32)conv_done : job.files;
    return run && n ? (u32)((u64)(k < n ? k : n) * 1000 / n) : 0;
  }
  int e = entry_of(j->id);
  u64 a = e >= 0 ? entries[e].size : 0, b = j->data >= 0 ? entries[j->data].size : 0;
  int conv = j->step == S_CONVERT || (j->step < S_CONVERT && (j->what == DL_W_DATA || (e >= 0 && entries[e].kind == K_GAME)));
  u64 w[S_END] = {a, b, a * UNPACK_W, b * UNPACK_W, conv ? (a + b) * CONVERT_W : 0, 0};
  u64 all = 0, at = 0;
  for (int s = 0; s < S_END; s++)
    if (has_step(j, s)) {
      all += w[s];
      if (s < j->step)
        at += w[s];
    }
  if (run && j->step < S_END) {
    u32 k = 0, n = 0;
    if (j->step <= S_FETCH_DATA)
      k = job.done, n = job.total;
    else if (j->step == S_CONVERT)
      k = (u32)conv_done, n = (u32)conv_total;
    else
      k = job.files, n = job.nfiles;
    if (n)
      at += w[j->step] * (k < n ? k : n) / n;
  }
  return all ? (u32)(at * 1000 / all) : 0;
}

static void reply_r(int m, int r, const char *why) {
  struct dl_reply x;
  memset(&x, 0, sizeof x);
  x.r = r;
  mx_snprintf(x.why, sizeof x.why, "%s", why ? why : "");
  mx_msg_reply(m, &x, sizeof x);
}

static void request(int m, const struct dl_req *r) {
  switch (r->op) {
  case DL_ADD: {
    if (index_state != IX_READY)
      return reply_r(m, -1, "The store's index is not there yet");
    int e = entry_of(r->id);
    if (e < 0)
      return reply_r(m, -1, "Not in the store");
    int dev = r->dev[0] ? sdev_find(r->dev) : (nsdevs ? 0 : -1);
    if (r->what != DL_W_INSTALL && r->what != DL_W_DATA && r->what != DL_W_REMOVE && r->what != DL_W_CONVERT)
      return reply_r(m, -1, "Not a job");
    if (r->what == DL_W_CONVERT && (entries[e].on_dev < 0 || gi_read(&entries[e], entries[e].on_dev) < 0))
      return reply_r(m, -1, "Nothing to convert");
    if (r->what == DL_W_REMOVE || r->what == DL_W_CONVERT)
      dev = entries[e].on_dev;
    if (dev < 0)
      return reply_r(m, -1, r->what == DL_W_REMOVE || r->what == DL_W_CONVERT ? "Not installed" : "No drive to install to");
    if (r->what != DL_W_REMOVE && !sdevs[dev].writable)
      return reply_r(m, -1, "The drive cannot be written");
    for (int i = 0; i < nq; i++)
      if (!strcmp(q[i].id, r->id) || q[i].data == e)
        return reply_r(m, q[i].num, "In the queue already");
    if (nq == QMAX)
      return reply_r(m, -1, "The queue is full");
    struct qjob *j = &q[nq++];
    job_init(j, r->what, dev, r->id);
    if (r->what == DL_W_INSTALL && entries[e].on_dev >= 0 && entries[e].on_version[0])
      j->update = 1;
    mx_printf("dl: job %d: %s %s to %s\n", j->num,
              r->what == DL_W_REMOVE ? "remove" : r->what == DL_W_CONVERT ? "convert" : "install", j->id,
              sdevs[dev].root);
    /* a game installed (not updated) without its data there: the data the
       store has for it (its first version that a data entry brings, the
       demo) in the same job, so that it plays when the job is done; the
       user's own copy (needs= there) is kept */
    if (r->what == DL_W_INSTALL && !j->update && entries[e].needs && entries[e].needs[0] &&
        !needs_there(&entries[e], dev))
      for (int v = 0; v < entries[e].nvers; v++) {
        int d = entries[e].vers[v].data;
        if (d < 0)
          continue;
        if (!queued(entries[d].id) && !needs_there(&entries[d], dev)) {
          j->data = d;
          mx_printf("dl: job %d: with its data %s\n", j->num, entries[d].id);
        }
        break;
      }
    reply_r(m, j->num, 0);
    kick();
    return;
  }
  case DL_CANCEL:
    for (int i = 0; i < nq; i++)
      if (q[i].num == r->job) {
        if (i == 0 && running && q[0].step == S_CONVERT) {
          if (conv_proc > 0)
            conv_kill = q[0].num; /* the shell ends it; its end takes it out */
          else
            conv_want.job = 0, convert_end(2, 0), kick();
        } else if (i == 0 && running)
          job.cancel = 1; /* done() takes it out */
        else if (i == 0 && q[0].step != S_FETCH && q[0].step != S_CONVERT) {
          /* between its steps (waiting for a game's end) */
          finish(DL_P_CANCELLED, 0);
          kick();
        } else {
          memmove(q + i, q + i + 1, (u32)(nq - i - 1) * sizeof *q), nq--;
          done_seq++;
        }
        return reply_r(m, 0, 0);
      }
    return reply_r(m, -1, "Not in the queue");
  case DL_MOVE:
    for (int i = running; i < nq; i++)
      if (q[i].num == r->job) {
        int k = i + (r->dir < 0 ? -1 : 1);
        if (k < running || k >= nq)
          return reply_r(m, -1, "At the end already");
        struct qjob t = q[i];
        q[i] = q[k], q[k] = t;
        return reply_r(m, 0, 0);
      }
    return reply_r(m, -1, "Not waiting in the queue");
  case DL_PAUSE:
    paused = r->dir != 0;
    reply_r(m, 0, 0);
    kick();
    return;
  case DL_GAME:
    game_runs = r->dir != 0;
    /* a game: the shell ends the converter itself (its end is ignored
       then); the job waits for the game's end, first again */
    if (game_runs && running && q[0].step == S_CONVERT)
      conv_want.job = 0, convert_end(0, 1);
    reply_r(m, 0, 0);
    kick();
    return;
  case DL_SPAWN: {
    /* a converter that says nothing (one older than the background's
       messages, that waits for a screen it does not get): ended; the game
       makes its data at its next start */
    if (conv_proc > 0 && !conv_kill && running && nq && q[0].step == S_CONVERT &&
        mx_time() - conv_heard > CONV_SILENT) {
      conv_kill = q[0].num, conv_silent = 1;
      mx_printf("dl: job %d %s: its converter says nothing: ended\n", q[0].num, q[0].id);
    }
    struct dl_spawn x = conv_want;
    if (game_runs)
      x.job = 0;
    x.kill = conv_kill;
    mx_msg_reply(m, &x, sizeof x);
    return;
  }
  case DL_SPAWNED:
    if (running && nq && q[0].num == r->job) {
      conv_want.job = 0;
      conv_proc = r->dir, conv_heard = mx_time();
      mx_printf("dl: job %d: its converter is process %d\n", r->job, r->dir);
      if (r->dir <= 0)
        convert_end(1, 0), kick();
    }
    reply_r(m, 0, 0);
    return;
  case DL_CONVERTED:
    if (running && nq && q[0].num == r->job && q[0].step == S_CONVERT) {
      /* ended for a game: it waits for the game's end, first again */
      convert_end(r->dir, 0);
      kick();
    }
    reply_r(m, 0, 0);
    return;
  case DL_PROGRESS: {
    const struct dl_progress *p = (const struct dl_progress *)r;
    if (running && nq && q[0].num == p->job)
      conv_done = (int)p->done, conv_total = (int)p->total, conv_heard = mx_time();
    reply_r(m, 0, 0);
    return;
  }
  case DL_CHECK:
    want_index = 1;
    reply_r(m, 0, 0);
    kick();
    return;
  case DL_QUEUE: {
    struct dl_queue x;
    memset(&x, 0, sizeof x);
    x.n = (u32)nq, x.paused = (u32)paused, x.done_seq = done_seq;
    for (int i = r->from; i < nq && x.got < DL_QMAX; i++) {
      struct dl_item *it = &x.item[x.got++];
      const struct qjob *j = &q[i];
      int e = entry_of(j->id);
      it->job = j->num, it->what = (u8)j->what, it->fresh = (u8)!j->update;
      mx_snprintf(it->id, sizeof it->id, "%s", j->id);
      it->permille = (u16)job_permille(j, i == 0 && running);
      u32 a = e >= 0 && j->what != DL_W_CONVERT && j->what != DL_W_REMOVE ? entries[e].size : 0;
      u32 b = j->data >= 0 ? entries[j->data].size : 0;
      if (i > 0 || (j->step == S_FETCH && !running)) {
        it->phase = DL_P_WAIT, it->total = a + b;
        continue;
      }
      /* q[0]: its step; held: it waits for a game's end */
      it->held = (u8)(!running && game_runs);
      if (j->step <= S_FETCH_DATA) {
        it->phase = DL_P_DOWNLOAD, it->total = a + b, it->rate = running ? job.rate : 0;
        it->done = (j->step == S_FETCH_DATA ? a : 0) + (running ? job.done : 0);
      } else if (j->step == S_CONVERT) {
        it->phase = DL_P_CONVERT;
        it->done = running ? (u32)conv_done : 0, it->total = running ? (u32)conv_total : 0;
      } else {
        it->phase = DL_P_UNPACK;
        it->done = running ? job.files : 0, it->total = running ? job.nfiles : 0;
      }
    }
    mx_msg_reply(m, &x, sizeof x);
    return;
  }
  case DL_DONE: {
    struct dl_queue x;
    memset(&x, 0, sizeof x);
    x.n = x.got = (u32)nended, x.done_seq = done_seq;
    memcpy(x.item, ended, sizeof ended);
    mx_msg_reply(m, &x, sizeof x);
    return;
  }
  case DL_INDEX: {
    struct dl_index x;
    memset(&x, 0, sizeof x);
    x.seq = index_seq;
    x.state = index_state == IX_READY ? DL_IX_READY : index_state == IX_FAILED ? DL_IX_FAILED
              : index_state == IX_LOADING ? DL_IX_LOADING : DL_IX_NONE;
    mx_snprintf(x.base, sizeof x.base, "%s", nsdevs ? sdevs[0].base : "");
    mx_snprintf(x.title, sizeof x.title, "%s", index_title);
    mx_snprintf(x.message, sizeof x.message, "%s", index_message);
    mx_msg_reply(m, &x, sizeof x);
    return;
  }
  }
  reply_r(m, -1, "Not a request");
}

static void event(const struct mx_event *ev) {
  if (ev->type == MX_EVENT_DEVICE) {
    if (sdevs_refresh()) {
      want_scan = 1;
      if (index_state != IX_READY || (!kept && nsdevs))
        want_index = 1;
    }
  } else if (ev->type == MX_EVENT_NET) {
    /* an address, new: the index again (it failed, or updates) */
    struct mx_net_status n;
    if (mx_net_status(&n) == 0) {
      if (n.ip && n.ip != net_ip)
        want_index = 1;
      net_ip = n.ip;
    }
  }
  kick();
}

int dl_main(int argc, char **argv) {
  for (int i = 2; i < argc; i++) {
    const char *a = argv[i];
    if (!strncmp(a, "base=", 5))
      mx_snprintf(site_base, sizeof site_base, "%s", a + 5);
    else if (!strcmp(a, "dev=host"))
      sdev_with_host = 1;
    else if (!strcmp(a, "dev=hostonly"))
      sdev_with_host = sdev_host_only = 1;
    else if (!strncmp(a, "every=", 6) && atoi(a + 6) > 0)
      every = (u32)atoi(a + 6);
  }
  int port = mx_port_create(DL_PORT);
  if (port < 0) {
    mx_printf("dl: another downloader runs\n");
    return 1;
  }
  mx_proc_events(port);
  mx_proc_event_mask(MX_EVENT_BIT(MX_EVENT_DEVICE) | MX_EVENT_BIT(MX_EVENT_NET));
  lock = mx_sema_create(1, 1);
  sdevs_refresh();
  mx_printf("dl: the site %s, %d drives, the first %s\n", site_base, nsdevs, nsdevs ? sdevs[0].base : "none");
  for (int i = 0; i < nsdevs; i++)
    mx_printf("dl: drive %s (%s)%s\n", sdevs[i].root, sdevs[i].base, sdevs[i].writable ? "" : ", not writable");
  worker_done = done;
  worker_start();
  {
    struct mx_net_status n;
    if (mx_net_status(&n) == 0)
      net_ip = n.ip;
    static u8 cstack[4096] MX_ALIGNED(16) MX_IRQ_BSS;
    mx_thread_start(check_thread, 0, cstack, sizeof cstack, mx_thread_prio(mx_thread_self()) + 2);
  }
  mx_sema_wait(lock);
  kick();
  mx_sema_signal(lock);
  for (;;) {
    union {
      struct dl_req r;
      struct mx_event e;
      u8 b[MX_MSG_MAX];
    } u;
    struct mx_msg info;
    int m = mx_msg_receive(port, &u, sizeof u, &info);
    if (m < 0)
      return 1;
    mx_sema_wait(lock);
    if (info.from == 0) {
      mx_msg_reply(m, 0, 0);
      event(&u.e);
    } else
      request(m, &u.r);
    mx_sema_signal(lock);
  }
}
