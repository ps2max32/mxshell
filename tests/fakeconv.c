/* A stand-in for a game's setup= program in the background (PLAN.md C7,
   src/dl.h): with bg=<job> it says how far it is on the downloader's port,
   20 steps of 0.2 s, then ends with 0 (or the status of fail=<n>). */
#include <mx/debug.h>
#include <mx/msg.h>
#include <mx/thread.h>
#include <stdlib.h>
#include <string.h>

#include "../src/dl.h"

int main(int argc, char **argv) {
  int job = 0, fail = 0, nomsg = 0, nosleep = 0;
  for (int i = 1; i < argc; i++) {
    if (!strncmp(argv[i], "bg=", 3))
      job = atoi(argv[i] + 3);
    else if (!strncmp(argv[i], "fail=", 5))
      fail = atoi(argv[i] + 5);
    else if (!strcmp(argv[i], "nomsg")) /* tests: no progress messages */
      nomsg = 1;
    else if (!strcmp(argv[i], "nosleep")) /* tests: a busy step instead of a sleep */
      nosleep = 1;
    mx_printf("fakeconv: argv[%d] %s\n", i, argv[i]);
  }
  int port = mx_port_find(DL_PORT);
  for (int s = 1; s <= 20; s++) {
    if (nosleep)
      for (volatile int k = 0; k < 2000000; k++)
        ;
    else
      mx_sleep_us(200000);
    struct dl_progress p;
    memset(&p, 0, sizeof p);
    p.op = DL_PROGRESS, p.job = job, p.done = (u32)s, p.total = 20;
    mx_snprintf(p.what, sizeof p.what, "Textures");
    char r[64];
    if (port > 0 && !nomsg)
      mx_msg_send(port, &p, sizeof p, r, sizeof r);
  }
  mx_printf("fakeconv: done, status %d\n", fail);
  return fail;
}
