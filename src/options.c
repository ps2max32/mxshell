/* MXSHELL2: a game's Options (PLAN.md phase C, C5), the triangle of its
   page: the options at the left, the chosen one's panel at the right.
     Data            which of its data versions it plays (game.ini versions=)
     Version         its version; keep it up to date (store.<id>.auto); an
                     update there
     Converted data  what its setup= program made next to it (game.ini
                     converted=): its size, removed (made again at the next
                     start)
     Delete          the game through the downloader (its files as the store
                     put them there; what the game wrote itself stays)
   Moving it to another drive, pictures and going back to the previous
   version come later. */
#include <mx/debug.h>
#include <mx/pad.h>
#include <mx/sif.h>
#include <stdlib.h>
#include <string.h>

#include "dl.h"
#include "pn.h"

enum { O_DATA, O_VERSION, O_CONV, O_DELETE, NOPTS };
static const char *const oname[NOPTS] = {"Data", "Version", "Converted data", "Delete"};
static int og = -1, osel, inpanel, orow;
static int asking; /* a question over it: 2 remove the converted data, 3 delete the game */

/* ---- files ---- */

/* path a directory (dread's size does not say: host: gives directories one) */
static int is_dir(const char *path) {
  int d = mx_fio_dopen(path);
  if (d < 0)
    return 0;
  mx_fio_dclose(d);
  return 1;
}

/* a tree's size in bytes, and removed */
static u64 tree_size(const char *path, int depth) {
  int d = mx_fio_dopen(path);
  if (d < 0) {
    int fd = mx_fio_open(path, MX_FIO_RDONLY);
    if (fd < 0)
      return 0;
    int n = mx_fio_lseek(fd, 0, MX_FIO_SEEK_END);
    mx_fio_close(fd);
    return n > 0 ? (u64)n : 0;
  }
  char name[64], sub[160];
  u32 size;
  u64 b = 0;
  while (mx_fio_dread(d, name, sizeof name, &size) > 0) {
    if (!strcmp(name, ".") || !strcmp(name, ".."))
      continue;
    mx_snprintf(sub, sizeof sub, "%s/%s", path, name);
    if (is_dir(sub))
      b += depth > 0 ? tree_size(sub, depth - 1) : 0;
    else
      b += size;
  }
  mx_fio_dclose(d);
  return b;
}

void tree_remove(const char *path, int depth) {
  /* the names first (a directory changed while it is read is not safe on
     every device, and host: lists what it had), then each removed */
  int d = mx_fio_dopen(path);
  if (d < 0) {
    mx_fio_remove(path);
    return;
  }
  enum { MAXN = 256 };
  char (*names)[64] = malloc(MAXN * 64);
  int n = 0;
  char name[64];
  u32 size;
  while (names && n < MAXN && mx_fio_dread(d, name, sizeof name, &size) > 0)
    if (strcmp(name, ".") && strcmp(name, ".."))
      memcpy(names[n++], name, sizeof name);
  mx_fio_dclose(d);
  for (int i = 0; i < n; i++) {
    char sub[160];
    mx_snprintf(sub, sizeof sub, "%s/%s", path, names[i]);
    if (is_dir(sub)) {
      if (depth > 0)
        tree_remove(sub, depth - 1);
    } else if (mx_fio_remove(sub) < 0)
      mx_printf("mxshell: %s not removed\n", sub);
  }
  free(names);
  if (mx_fio_rmdir(path) < 0)
    mx_printf("mxshell: %s not removed\n", path);
}

static void bytes(char *s, u32 n, u64 b) {
  if (b >= 1024u * 1024u)
    mx_snprintf(s, n, "%u.%u MB", (u32)(b >> 20), (u32)((b & 0xFFFFF) * 10 >> 20));
  else
    mx_snprintf(s, n, "%u KB", (u32)((b + 1023) / 1024));
}

/* ---- what an option shows: read when it is chosen ---- */

#define ROWS 6
static struct gver vers[MAX_VERS];
static int nvers, vcur;
/* the data entry of the store that brings each version ("": none); vplain:
   the game has no versions= and the rows are only the store's data */
static char vdata[MAX_VERS][32];
static u8 vjob[MAX_VERS];
static int vplain;

static void data_read(void) {
  nvers = game_vers(og, vers);
  vcur = game_ver_pick(og, vers, nvers);
  vplain = !nvers;
  memset(vdata, 0, sizeof vdata);
  memset(vjob, 0, sizeof vjob);
  const char *id, *name, *file;
  for (int k = 0; store_data(games[og].dir, k, &id, &name, &file); k++) {
    if (!vplain) {
      for (int i = 0; i < nvers; i++)
        if (!strcmp(vers[i].file, file))
          mx_snprintf(vdata[i], sizeof vdata[i], "%s", id);
    } else if (nvers < MAX_VERS) {
      struct gver *v = &vers[nvers];
      mx_snprintf(v->name, sizeof v->name, "%s", name);
      mx_snprintf(v->file, sizeof v->file, "%s", file);
      v->word[0] = 0;
      v->there = (u8)game_has_file(og, file);
      mx_snprintf(vdata[nvers], sizeof vdata[nvers], "%s", id);
      nvers++;
    }
  }
}

/* a data row's state: what it says, and whether the cross does something */
static const char *data_state(int i, int *on) {
  float pct;
  const char *st = vdata[i][0] ? store_job_state(vdata[i], &pct) : 0;
  if (st) {
    vjob[i] = 1, *on = 0;
    return st;
  }
  if (vjob[i]) /* its download ended: is it there now */
    vjob[i] = 0, vers[i].there = (u8)game_has_file(og, vers[i].file);
  if (vers[i].there) {
    *on = !vplain && i != vcur;
    return vplain ? "Installed" : i == vcur ? "In use" : SYM_CROSS "  Use this one";
  }
  *on = vdata[i][0] != 0;
  return *on ? SYM_CROSS "  Download" : "Not there";
}
static char conv_path[ROWS][96];
static u64 conv_size[ROWS], conv_total;
static int nconv;

/* converted=: each path; "*" as its first part: each directory there */
static void conv_add(const char *rel) {
  char path[112];
  game_path(path, sizeof path, og, rel);
  u64 b = tree_size(path, 4);
  if (!b || nconv == ROWS)
    return;
  mx_snprintf(conv_path[nconv], sizeof conv_path[0], "%s", rel);
  conv_size[nconv++] = b, conv_total += b;
}

static void conv_read(void) {
  nconv = 0, conv_total = 0;
  char list[96], *s = list;
  mx_snprintf(list, sizeof list, "%s", games[og].converted);
  while (*s) {
    char *e = strchr(s, ',');
    if (e)
      *e = 0;
    if (!strncmp(s, "*/", 2)) {
      char dir[112], name[64], rel[96];
      u32 sz;
      game_path(dir, sizeof dir, og, "");
      int d = mx_fio_dopen(dir);
      while (d >= 0 && mx_fio_dread(d, name, sizeof name, &sz) > 0)
        if (name[0] != '.') {
          char sub[160];
          mx_snprintf(sub, sizeof sub, "%s%s", dir, name);
          if (!is_dir(sub))
            continue;
          mx_snprintf(rel, sizeof rel, "%s/%s", name, s + 2);
          conv_add(rel);
        }
      if (d >= 0)
        mx_fio_dclose(d);
    } else
      conv_add(s);
    s = e ? e + 1 : s + strlen(s);
  }
}

static void opt_read(void) {
  orow = 0;
  switch (osel) {
  case O_DATA: data_read(); break;
  case O_CONV: conv_read(); break;
  }
}

void options_open(int g) {
  og = g, osel = 0, inpanel = 0, asking = 0;
  opt_read();
  screen = SCR_OPTIONS;
}

static int auto_on(void) {
  char k[40];
  mx_snprintf(k, sizeof k, "store.%s.auto", games[og].dir);
  return strcmp(cfg_get(k, "1"), "0") != 0;
}

/* the rows of the panel that take the cross */
static int nrows(void) {
  switch (osel) {
  case O_DATA: return nvers;
  case O_VERSION: return games[og].version[0] ? 1 + games[og].upd : 0;
  case O_CONV: return games[og].setup[0] && games[og].converted[0] ? (nconv ? 1 : 0) + (games[og].version[0] ? 1 : 0) : 0;
  case O_DELETE: return og == run_game ? 0 : 1;
  }
  return 0;
}

/* ---- drawing ---- */

static void prow(float x0, float x1, float y, const char *l, const char *v, int chosen, int on) {
  row_line(x0, x1, y, l, v, chosen, on);
}

static void ask(const char *title, const char *line, const char *yes) {
  float w = 560, h = 190, x = (SCR_W - w) / 2, y = 250;
  d_rect(0, 0, SCR_W, SCR_H, argb(C_INK, 0.6f), argb(C_INK, 0.6f));
  d_shadow(x + w / 2, y + h / 2, w * 0.7f, h * 0.9f, 0.5f);
  d_card_lit(x, y, x + w, y + h, 14, 0x17191E, 1, 0.55f);
  d_text(FONT_TITLE, x + 32, y + 58, title, argb(C_WHITE, 1));
  d_text_fit(FONT_BODY, FONT_SMALL, x + 32, y + 92, w - 64, line, argb(C_DIM, 1));
  aa_under(0x17191E);
  float bx = x + 32;
  bx += d_button(bx, y + 118, SYM_CROSS, yes, 1) + 12;
  d_button(bx, y + 118, SYM_CIRCLE, "Not now", 0);
  aa_under_room();
}

void options_draw(void) {
  if (og < 0 || og >= ngames || games[og].store) {
    screen = SCR_HOME;
    return;
  }
  const struct game *gm = &games[og];
  room_begin(-1);
  room_light(MARGIN + 130, 146 + osel * 52, 360, 280, 0.06f);
  d_begin_2d();
  room_draw();
  /* the list */
  char crumb[64];
  mx_snprintf(crumb, sizeof crumb, "Options" DOT "%s", gm->title);
  d_label(MARGIN, 98, crumb, argb(C_LAMP, 1));
  float y0 = 120, step = 52;
  for (int i = 0; i < NOPTS; i++) {
    float py = y0 + step * i;
    if (i == osel) {
      if (inpanel)
        d_pill_glass(MARGIN, py, MARGIN + 260, py + 52, 18, 0);
      else
        d_pill(MARGIN, py, MARGIN + 260, py + 52, C_WHITE);
    }
    u32 c = i == osel ? (inpanel ? C_WHITE : C_INK) : C_DIM;
    d_text(i == osel ? FONT_BUTTON : FONT_BODY, MARGIN + 24, py + 26 + text_mid(FONT_BUTTON), oname[i], argb(c, 1));
  }
  /* the panel */
  float x0 = MARGIN + 260 + 64, x1 = SCR_W - MARGIN;
  if (x1 > x0 + 620)
    x1 = x0 + 620;
  d_text(FONT_DISP, x0 - 2, 162, oname[osel], argb(C_WHITE, 1));
  float y = 236, row = 54;
  char v[96], l[96], path[112];
  int on = inpanel;
  switch (osel) {
  case O_DATA: {
    float ry = y + 20;
    if (vplain) {
      row_note(x0, y - 20, gm->data[0] ? "One set of data, in its data folder:" : "Its data is in its own folder.");
      if (gm->data[0])
        row_note(x0, y + 6, gm->data);
      ry = y + 70;
    } else
      row_note(x0, y - 20, "It has more than one set of data: it starts with the one chosen here.");
    for (int i = 0; i < nvers; i++) {
      int act;
      const char *st = data_state(i, &act);
      prow(x0, x1, ry + row * i, vers[i].name, st, on && orow == i, act || vers[i].there);
    }
    break;
  }
  case O_VERSION: {
    if (!gm->version[0]) {
      row_note(x0, y - 20, "Put there by hand: the store does not update it.");
      break;
    }
    if (gm->upd)
      mx_snprintf(v, sizeof v, "Version %s; %s is there.", gm->version, gm->upd_version);
    else
      mx_snprintf(v, sizeof v, "Version %s, the newest the store knows.", gm->version);
    row_note(x0, y - 20, v);
    prow(x0, x1, y + 20, "Keep it up to date", auto_on() ? "On" : "Off", on && orow == 0, 1);
    if (gm->upd) {
      float pct;
      const char *st = store_job_state(gm->dir, &pct);
      mx_snprintf(l, sizeof l, "Update to %s", gm->upd_version);
      prow(x0, x1, y + 20 + row, l, st ? st : SYM_CROSS "  Into the queue", on && orow == 1, !st);
    }
    row_note(x0, y + 20 + row * (1 + gm->upd) + 10, "Looked for every 6 hours and when the network comes up.");
    break;
  }
  case O_CONV:
    if (!gm->setup[0]) {
      row_note(x0, y - 20, "It plays its data as it is: nothing is converted.");
      break;
    }
    if (!gm->converted[0]) {
      row_note(x0, y - 20, "Its converter does not say what it makes (game.ini converted=).");
      break;
    }
    bytes(v, sizeof v, conv_total);
    mx_snprintf(l, sizeof l, "Made on the PS2 from its data: %s. Made again at its next start.", v);
    {
      int r = 0;
      if (!nconv)
        row_note(x0, y - 20, "Nothing converted yet: it is made at its next start.");
      else {
        row_note(x0, y - 20, l);
        prow(x0, x1, y + 20, "Remove it", SYM_CROSS "  Made again at the next start", on && orow == 0, 1);
        r++;
      }
      if (gm->version[0]) {
        /* in the background now, by the downloader (it waits while a game runs) */
        float pct;
        const char *st = store_job_state(gm->dir, &pct);
        prow(x0, x1, y + 20 + row * r, "Make it now", st ? st : SYM_CROSS "  In the background", on && orow == r, !st);
        r++;
      }
      for (int i = 0; i < nconv; i++) {
        bytes(v, sizeof v, conv_size[i]);
        prow(x0, x1, y + 20 + row * (r + i), conv_path[i], v, 0, 0);
      }
    }
    break;
  case O_DELETE:
    if (og == run_game) {
      row_note(x0, y - 20, "It is running: close it first.");
      break;
    }
    if (!gm->version[0]) {
      /* put there by hand: its folder, with all that is in it */
      game_path(path, sizeof path, og, "");
      mx_snprintf(v, sizeof v, "Put there by hand: its folder %s goes, with all in it.", path);
      row_note(x0, y - 20, v);
      prow(x0, x1, y + 20, "Delete", SYM_CROSS "  Delete the folder", on && orow == 0, 1);
      break;
    }
    row_note(x0, y - 20, "The store keeps it: install it again any time.");
    prow(x0, x1, y + 20, "Delete", SYM_CROSS "  Delete it", on && orow == 0, 1);
    break;
  }
  if (asking == 2)
    ask("Remove the converted data?", "It is made again at the game's next start.", "Remove");
  else if (asking == 3) {
    if (!gm->version[0])
      mx_snprintf(v, sizeof v, "%s: its folder, with all in it", gm->title);
    else
      mx_snprintf(v, sizeof v, "%s", gm->title);
    ask("Delete the game?", v, "Delete");
  }
  static const char *h[10];
  int n = 0;
  if (asking) {
    h[n++] = SYM_CROSS, h[n++] = "Yes";
    h[n++] = SYM_CIRCLE, h[n++] = "Not now";
  } else if (!inpanel) {
    if (nrows())
      h[n++] = SYM_CROSS, h[n++] = "Open";
    h[n++] = SYM_CIRCLE, h[n++] = "Back to the page";
  } else {
    h[n++] = SYM_CROSS, h[n++] = "Choose";
    h[n++] = SYM_CIRCLE, h[n++] = "Back";
  }
  h[n] = 0;
  hints_draw(h);
  tray_draw();
}

/* ---- buttons ---- */

static void answer_yes(void) {
  char path[160];
  const struct game *gm = &games[og];
  if (asking == 2) {
    for (int i = 0; i < nconv; i++) {
      game_path(path, sizeof path, og, conv_path[i]);
      tree_remove(path, 4);
    }
    toast(N_INFO, gm->title, "Converted data removed", 0);
    conv_read();
    inpanel = 0;
  } else if (asking == 3 && !gm->version[0]) {
    game_path(path, sizeof path, og, "");
    path[strlen(path) - 1] = 0;
    tree_remove(path, 8);
    toast(is_dir(path) ? N_WARN : N_INFO, gm->title, is_dir(path) ? "Not all of it deleted" : "Deleted", 0);
    games_search();
    screen = SCR_HOME;
  } else if (asking == 3) {
    char why[60];
    int r = dlc_add(gm->dir, DL_W_REMOVE, game_root(og), why, sizeof why);
    if (r <= 0) {
      toast(N_WARN, gm->title, why, 0);
    } else {
      toast(N_INFO, gm->title, "Being deleted", 0);
      store_poll_now();
      screen = SCR_HOME;
    }
  }
  asking = 0;
}

void options_input(void) {
  u32 p = pad_pressed;
  if (og < 0 || og >= ngames)
    return;
  if (asking) {
    if (p & MX_PAD_CROSS)
      answer_yes();
    else if (p & MX_PAD_CIRCLE)
      asking = 0;
    return;
  }
  if (!inpanel) {
    if (p & MX_PAD_UP && osel > 0)
      osel--, opt_read();
    if (p & MX_PAD_DOWN && osel + 1 < NOPTS)
      osel++, opt_read();
    if (p & (MX_PAD_CROSS | MX_PAD_RIGHT) && nrows())
      inpanel = 1, orow = 0;
    if (p & MX_PAD_CIRCLE)
      screen = SCR_HUB;
    return;
  }
  int n = nrows();
  if (p & MX_PAD_UP && orow > 0)
    orow--;
  if (p & MX_PAD_DOWN && orow + 1 < n)
    orow++;
  if (p & (MX_PAD_CIRCLE | MX_PAD_LEFT)) {
    inpanel = 0;
    return;
  }
  const struct game *gm = &games[og];
  switch (osel) {
  case O_DATA:
    if (p & MX_PAD_CROSS && orow < nvers) {
      int act;
      data_state(orow, &act);
      if (act && vers[orow].there) {
        game_ver_save(og, vers[orow].word);
        vcur = orow;
        toast(N_INFO, gm->title, vers[orow].name, 0);
      } else if (act) {
        char why[60];
        if (dlc_add(vdata[orow], DL_W_DATA, 0, why, sizeof why) > 0) {
          toast(N_INFO, vers[orow].name, "In the queue", 0);
          store_poll_now();
        } else
          toast(N_WARN, vers[orow].name, why, 0);
      }
    }
    break;
  case O_VERSION:
    if (p & MX_PAD_CROSS && orow == 0) {
      char k[40];
      mx_snprintf(k, sizeof k, "store.%s.auto", gm->dir);
      cfg_set(k, auto_on() ? "0" : "1");
      cfg_save();
    } else if (p & MX_PAD_CROSS && orow == 1) {
      float pct;
      if (!store_job_state(gm->dir, &pct))
        store_update(og);
    }
    break;
  case O_CONV:
    if (p & MX_PAD_CROSS && nconv && orow == 0)
      asking = 2;
    else if (p & MX_PAD_CROSS && gm->version[0]) {
      float pct;
      char why[60];
      if (!store_job_state(gm->dir, &pct)) {
        int r = dlc_add(gm->dir, DL_W_CONVERT, game_root(og), why, sizeof why);
        toast(r > 0 ? N_INFO : N_WARN, gm->title, r > 0 ? "Its data is made in the background" : why, 0);
        store_poll_now();
      }
    }
    break;
  case O_DELETE:
    if (p & MX_PAD_CROSS)
      asking = 3;
    break;
  }
}
