/* MXSHELL2: Downloads (PLAN.md phase C, C3), the shell's, not the store's.
   The work is the downloader's (dl.h), a process beside the shell; this is
   its queue on the screen: a page of its own (Now, Waiting, Done: cancel,
   pause, move, the game's page), and the quick menu, SELECT on any screen
   of the shell: a card with the queue, then Controllers, Network and
   Storage (Notifications, Media and Power come later). The tray shows the
   count while there are jobs. */
#include <mx/debug.h>
#include <mx/pad.h>
#include <mx/time.h>
#include <string.h>

#include "dl.h"
#include "pn.h"

static int back_to = SCR_HOME; /* the screen circle goes back to */
static int sel;                /* the row chosen */

/* ---- what a job is, in words ---- */

static const char *what_name(int w) {
  return w == DL_W_DATA ? "Game data" : w == DL_W_REMOVE ? "Remove" : w == DL_W_CONVERT ? "Optimise for PS2" : "Install";
}

static void mb(char *s, u32 n, u32 bytes) {
  if (bytes >= 1024u * 1024u)
    mx_snprintf(s, n, "%u.%u MB", bytes / (1024u * 1024u), bytes % (1024u * 1024u) * 10u / (1024u * 1024u));
  else
    mx_snprintf(s, n, "%u KB", (bytes + 1023) / 1024);
}

static void rate_text(char *s, u32 n, u32 kbs) {
  if (kbs >= 1024)
    mx_snprintf(s, n, "%u.%u MB/s", kbs / 1024, kbs % 1024 * 10 / 1024);
  else
    mx_snprintf(s, n, "%u KB/s", kbs);
}

static const char *nth(int i) {
  static char s[8];
  if (i == 0)
    return "1st";
  if (i == 1)
    return "2nd";
  if (i == 2)
    return "3rd";
  mx_snprintf(s, sizeof s, "%dth", i + 1);
  return s;
}

/* the running job: its step in words, the bar's part (the whole job's),
   the detail under the bar and at the right */
static float job_words(const struct dl_item *it, char *phase, char *detail, char *right, u32 n) {
  float k = store_item_frac(it);
  right[0] = detail[0] = 0;
  if (it->held)
    mx_snprintf(phase, n, "Paused while you play");
  else
    switch (it->phase) {
    case DL_P_DOWNLOAD: {
      char a[16], b[16], r[16];
      mb(a, sizeof a, it->done), mb(b, sizeof b, it->total), rate_text(r, sizeof r, it->rate);
      mx_snprintf(phase, n, "Downloading");
      mx_snprintf(detail, n, it->rate ? "%s of %s" DOT "%s" : "%s of %s", a, b, r);
      break;
    }
    case DL_P_CONVERT:
      mx_snprintf(phase, n, "Optimising for PS2");
      break;
    default:
      mx_snprintf(phase, n, "Installing");
      break;
    }
  mx_snprintf(right, n, "%u%%", (u32)(k * 100));
  return k;
}

/* ---- the page ---- */

enum { R_NOW, R_WAIT, R_DONE };
struct row {
  u8 kind, i;
};
static struct row rows[2 * DL_QMAX];
static int nrows;

static void rows_build(void) {
  const struct dl_queue *q = store_queue(), *e = store_ended();
  nrows = 0;
  for (u32 i = 0; i < q->got; i++)
    rows[nrows].kind = q->item[i].phase == DL_P_WAIT ? R_WAIT : R_NOW, rows[nrows++].i = (u8)i;
  for (u32 i = 0; i < e->got && i < 3; i++)
    rows[nrows].kind = R_DONE, rows[nrows++].i = (u8)i;
  if (sel >= nrows)
    sel = nrows ? nrows - 1 : 0;
}

static const struct dl_item *row_item(const struct row *r) {
  return r->kind == R_DONE ? &store_ended()->item[r->i] : &store_queue()->item[r->i];
}

void downloads_open(void) {
  if (screen != SCR_DOWNLOADS)
    back_to = screen == SCR_LAUNCH ? SCR_HOME : screen; /* its tile: back to Home */
  screen = SCR_DOWNLOADS;
  sel = 0;
  store_poll_now();
}

/* a small cover: the game's colour, as its tile without a cover */
static void thumb(float x, float y, float w, float h, const char *id, float a) {
  int g = store_game_of(id);
  u32 c = g >= 0 ? games[g].base : C_SLAB;
  surface_draw(&(struct surface){.x0 = x, .y0 = y, .x1 = x + w, .y1 = y + h, .r = 4, .glass = -1, .a = a, .grad = 1,
                                 .fill = c, .fill_b = C_DEEP, .fa = 1, .fa_b = 1});
}

#define ROW_H 62.0f
#define ROW_GAP 8.0f

static void row_draw(const struct row *r, float x0, float x1, float y, int chosen) {
  const struct dl_item *it = row_item(r);
  float y1 = y + ROW_H, mid = y + ROW_H * 0.5f;
  int done = r->kind == R_DONE;
  if (chosen)
    d_card_lit(x0, y, x1, y1, 10, C_SLAB, 1, 1);
  else if (!done)
    d_card(x0, y, x1, y1, 10, C_GRAPHITE);
  else
    surface_draw(&(struct surface){.x0 = x0, .y0 = y, .x1 = x1, .y1 = y1, .r = 10, .glass = -1,
                                   .line = argb(C_SLAB, 1), .a = 1, .hollow = 1});
  thumb(x0 + 16, mid - 22, 34, 44, it->id, done ? 0.6f : 1);
  const char *t = store_title(it->id);
  float tx = x0 + 66, colw = x1 - x0 > 900 ? 280 : 200, cx = x1 - 150 - colw;
  d_text_fit(FONT_BODY, FONT_SMALL, tx, mid - 4, cx - tx - 20, t, argb(done ? C_DIM : C_WHITE, 1));
  char phase[48], detail[48], right[24], s[64];
  if (r->kind == R_NOW) {
    float k = job_words(it, phase, detail, right, sizeof phase);
    mx_snprintf(s, sizeof s, "%s" DOT "%s", what_name(it->what), phase);
    d_text(FONT_SMALL, tx, mid + 20, s, argb(C_DIM, 1));
    d_bar(cx, mid - 9, cx + colw, mid - 4, k, it->held ? C_DIM : C_LAMP, 1);
    if (detail[0])
      d_text(FONT_SMALL, cx, mid + 18, detail, argb(C_DIM, 1));
    d_text(FONT_SMALL, x1 - 20 - d_text_w(FONT_SMALL, right), mid + 6, right, argb(C_WHITE, 1));
  } else if (r->kind == R_WAIT) {
    mx_snprintf(s, sizeof s, "%s" DOT "waiting", what_name(it->what));
    d_text(FONT_SMALL, tx, mid + 20, s, argb(C_DIM, 1));
    if (it->total) {
      mb(s, sizeof s, it->total);
      d_text(FONT_SMALL, cx, mid + 6, s, argb(C_FAINT, 1));
    }
    const char *n = nth(r->i);
    d_text(FONT_SMALL, x1 - 20 - d_text_w(FONT_SMALL, n), mid + 6, n, argb(C_FAINT, 1));
  } else {
    const char *w = it->phase == DL_P_DONE ? (it->what == DL_W_REMOVE ? "Removed" : "Ready")
                    : it->phase == DL_P_CANCELLED ? "Cancelled" : it->what == DL_W_CONVERT ? "Not made: at its next start" : "Failed";
    d_text(FONT_SMALL, tx, mid + 20, what_name(it->what), argb(C_FAINT, 1));
    struct mx_tm tm;
    if (it->done && clock_now(&tm) == 0) {
      /* the time it ended, in the clock's zone: now less how long ago */
      s64 ago = mx_time() - (s64)it->done;
      long long min = (long long)tm.hour * 60 + tm.minute - ago / 60;
      min = ((min % 1440) + 1440) % 1440;
      tm.hour = (u8)(min / 60), tm.minute = (u8)(min % 60);
      clock_hm(&tm, s, sizeof s);
      d_text(FONT_SMALL, cx, mid + 6, s, argb(C_FAINT, 1));
    }
    d_text(FONT_SMALL, x1 - 20 - d_text_w(FONT_SMALL, w), mid + 6, w,
           argb(it->phase == DL_P_FAILED ? C_WARN : C_FAINT, 1));
  }
}

void downloads_draw(void) {
  store_watch();
  rows_build();
  room_begin(-1);
  room_light(SCR_W * 0.5f, -30, 700, 420, 0.07f);
  d_begin_2d();
  room_draw();
  const struct dl_queue *q = store_queue();
  float x0 = MARGIN, x1 = SCR_W - MARGIN;
  float x = d_text(FONT_DISP, x0 - 2, 128, "Downloads", argb(C_WHITE, 1));
  char s[96], r[16];
  if (q->n) {
    int n = mx_snprintf(s, sizeof s, "%u in the queue", q->n);
    if (q->paused)
      mx_snprintf(s + n, sizeof s - (u32)n, DOT "paused");
    else if (q->got && q->item[0].phase == DL_P_DOWNLOAD && q->item[0].rate) {
      rate_text(r, sizeof r, q->item[0].rate);
      mx_snprintf(s + n, sizeof s - (u32)n, DOT "%s", r);
    }
  } else
    mx_snprintf(s, sizeof s, "Nothing in the queue");
  d_text(FONT_BODY, x + 22, 128, s, argb(C_DIM, 1));
  float y = 170;
  int last = -1;
  for (int i = 0; i < nrows; i++) {
    if (rows[i].kind != last) {
      static const char *const head[] = {"Now", "Waiting", "Done"};
      y += last < 0 ? 0 : 12;
      d_label(x0 + 18, y + 20, head[rows[i].kind], argb(C_FAINT, 1));
      y += 32, last = rows[i].kind;
    }
    if (y + ROW_H > SCR_H - 70)
      break;
    row_draw(&rows[i], x0, x1, y, i == sel);
    y += ROW_H + ROW_GAP;
  }
  if (!nrows) {
    row_note(x0, y + 20, "The store's programs are behind the Store tile, the last on a shelf:");
    row_note(x0, y + 46, "cross on one puts it here.");
  }
  static const char *h[14];
  int n = 0;
  const struct row *cur = nrows ? &rows[sel] : 0;
  if (cur && cur->kind != R_DONE)
    h[n++] = SYM_TRIANGLE, h[n++] = "Cancel";
  if (q->n)
    h[n++] = SYM_SQUARE, h[n++] = q->paused ? "Go on" : "Pause";
  if (cur && cur->kind == R_WAIT && q->n > 2)
    h[n++] = "L2 R2", h[n++] = "Move";
  if (cur && store_game_of(row_item(cur)->id) >= 0)
    h[n++] = SYM_CROSS, h[n++] = "The game's page";
  h[n++] = SYM_CIRCLE, h[n++] = "Back", h[n] = 0;
  hints_draw(h);
  tray_draw();
}

static void say(int r, const char *title, const char *why) {
  if (r < 0)
    toast(N_WARN, title, why, 0);
  store_poll_now();
}

void downloads_input(void) {
  rows_build();
  u32 p = pad_pressed;
  if (p & MX_PAD_UP && sel > 0)
    sel--;
  if (p & MX_PAD_DOWN && sel + 1 < nrows)
    sel++;
  if (p & MX_PAD_CIRCLE) {
    screen = back_to == SCR_DOWNLOADS ? SCR_HOME : back_to;
    return;
  }
  char why[60];
  const struct dl_queue *q = store_queue();
  if (p & MX_PAD_SQUARE && q->n)
    say(dlc_op(DL_PAUSE, 0, q->paused ? 0 : 1, why, sizeof why), "Downloads", why);
  if (!nrows)
    return;
  const struct row *cur = &rows[sel];
  const struct dl_item *it = row_item(cur);
  if (p & MX_PAD_TRIANGLE && cur->kind != R_DONE)
    say(dlc_op(DL_CANCEL, it->job, 0, why, sizeof why), store_title(it->id), why);
  if (p & (MX_PAD_L2 | MX_PAD_R2) && cur->kind == R_WAIT) {
    int d = p & MX_PAD_L2 ? -1 : 1;
    if (dlc_op(DL_MOVE, it->job, d, why, sizeof why) == 0)
      sel += d;
    store_poll_now();
  }
  if (p & MX_PAD_CROSS) {
    int g = store_game_of(it->id);
    if (g >= 0) {
      home_focus_on(g);
      screen = SCR_HUB;
    }
  }
}

/* the queue in a line (the Downloads tile's caption) */
void downloads_summary(char *s, u32 n) {
  const struct dl_queue *q = store_queue();
  if (!q->n) {
    mx_snprintf(s, n, "Nothing in the queue");
    return;
  }
  int k = mx_snprintf(s, n, "%u in the queue", q->n);
  if (q->paused)
    mx_snprintf(s + k, n - (u32)k, DOT "paused");
  else if (q->got && q->item[0].phase != DL_P_WAIT)
    mx_snprintf(s + k, n - (u32)k, DOT "%s %u%%", store_title(q->item[0].id), (u32)(store_item_frac(&q->item[0]) * 100));
}

/* the tray: an arrow down, the jobs and the running one's part */
void tray_downloads(float *x, float cy) {
  const struct dl_queue *q = store_queue();
  if (!q->n)
    return;
  char s[24];
  int n = mx_snprintf(s, sizeof s, "%u", q->n);
  if (q->paused)
    mx_snprintf(s + n, sizeof s - (u32)n, DOT "paused");
  else if (q->got && q->item[0].phase != DL_P_WAIT)
    mx_snprintf(s + n, sizeof s - (u32)n, DOT "%u%%", (u32)(store_item_frac(&q->item[0]) * 100));
  d_rect(*x - 2, cy - 15, *x - 1, cy + 17, argb(C_WHITE, 0.12f), argb(C_WHITE, 0.12f)), *x -= 16;
  float w = d_text_w(FONT_SMALL, s);
  d_text(FONT_SMALL, *x - w, TOP, s, argb(C_LAMP, 1));
  /* the download sign: character 6 of FONT_SMALL (tools/mk-font.py) */
  float sw = d_text_w(FONT_SMALL, SYM_DOWNLOAD);
  d_text(FONT_SMALL, *x - w - 8 - sw, TOP, SYM_DOWNLOAD, argb(C_LAMP, 1));
  *x -= w + 8 + sw + 14;
}
