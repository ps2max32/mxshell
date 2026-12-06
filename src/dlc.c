/* The shell's side of the downloader (dl.h): its process started beside
   the shell, and the questions to it on its port. */
#include <mx/msg.h>
#include <mx/mx.h>
#include <mx/proc.h>
#include <string.h>

#include "dl.h"

static int port = -1, started;
char dlc_args[96]; /* more arguments for it (tests: base=, dev=host) */

void dlc_start(const char *self) {
  if (mx_port_find(DL_PORT) > 0)
    return; /* one from before (the shell started again) */
  static char args[256];
  u32 n = 0;
  int argc = 0;
  mx_snprintf(args, sizeof args, "%s", self);
  n = (u32)strlen(args) + 1, argc++;
  mx_snprintf(args + n, sizeof args - n, "%s", DL_ARG);
  n += (u32)strlen(args + n) + 1, argc++;
  for (const char *s = dlc_args; *s && n < sizeof args - 2;) {
    while (*s == ' ')
      s++;
    if (!*s)
      break;
    while (*s && *s != ' ' && n < sizeof args - 2)
      args[n++] = *s++;
    args[n++] = 0, argc++;
  }
  int id = mx_proc_spawn_bg(0, argc, args, n, 0);
  started = id > 0 ? id : 0;
  mx_printf("mxshell: the downloader: process %d\n", id);
}

int dlc_ask(const struct dl_req *q, void *reply, u32 max) {
  for (int tries = 0; tries < 2; tries++) {
    if (port <= 0)
      port = mx_port_find(DL_PORT);
    if (port <= 0)
      return -1;
    int r = mx_msg_send(port, q, sizeof *q, reply, max);
    if (r >= 0)
      return r;
    port = -1; /* it went: once more with its port found again */
  }
  return -1;
}

int dlc_add(const char *id, int what, const char *dev, char *why, u32 n) {
  struct dl_req q;
  memset(&q, 0, sizeof q);
  q.op = DL_ADD, q.what = (u8)what;
  mx_snprintf(q.id, sizeof q.id, "%s", id);
  mx_snprintf(q.dev, sizeof q.dev, "%s", dev ? dev : "");
  struct dl_reply r;
  if (dlc_ask(&q, &r, sizeof r) < (int)sizeof r.r) {
    mx_snprintf(why, n, "The downloader does not answer");
    return -1;
  }
  mx_snprintf(why, n, "%s", r.why);
  return r.r;
}

int dlc_queue(struct dl_queue *x) {
  struct dl_req q;
  memset(&q, 0, sizeof q);
  q.op = DL_QUEUE;
  memset(x, 0, sizeof *x);
  return dlc_ask(&q, x, sizeof *x) >= 16 ? 0 : -1;
}

int dlc_done(struct dl_queue *x) {
  struct dl_req q;
  memset(&q, 0, sizeof q);
  q.op = DL_DONE;
  memset(x, 0, sizeof *x);
  return dlc_ask(&q, x, sizeof *x) >= 16 ? 0 : -1;
}

int dlc_op(int op, int job, int dir, char *why, u32 n) {
  struct dl_req q;
  memset(&q, 0, sizeof q);
  q.op = (u32)op, q.job = job, q.dir = dir;
  struct dl_reply r;
  if (dlc_ask(&q, &r, sizeof r) < (int)sizeof r.r) {
    mx_snprintf(why, n, "The downloader does not answer");
    return -1;
  }
  mx_snprintf(why, n, "%s", r.why);
  return r.r;
}

int dlc_index(struct dl_index *x) {
  struct dl_req q;
  memset(&q, 0, sizeof q);
  q.op = DL_INDEX;
  memset(x, 0, sizeof *x);
  return dlc_ask(&q, x, sizeof *x) >= 8 ? 0 : -1;
}

/* tests: the downloader this shell started ended */
void dlc_stop(void) {
  if (started && mx_proc_kill(started, 0) == 0)
    mx_proc_wait(started, 0, 0);
  started = 0;
}
