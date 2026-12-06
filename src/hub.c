/* MXSHELL2: a game's hub. Its tile as a slab turned towards the light, its
   details from game.ini, where it is and how large. */
#include <mx/debug.h>
#include <mx/pad.h>
#include <mx/sif.h>
#include <string.h>

#include "pn.h"

static int hub_game = -1;
static u32 size_kb;
static struct spring in;
static int leaving;
/* its data's versions (game.ini versions=): the one it starts (-1: none
   chosen, two or more there), and asking which before Play */
static struct gver vers[MAX_VERS];
static int nvers, vthere, vcur = -1, asking, vsel;
/* tests: hubk=<percent>, the way in held there; ask: Play's question */
float hub_pin = -1;
int hub_ask_test;
#define W_HUB 11.0f /* the tile's way to its place: ~360 ms */

/* the size of a directory, its files and those one level down */
static u32 dir_kb(const char *path, int depth) {
  int d = mx_fio_dopen(path);
  if (d < 0)
    return 0;
  char name[64], sub[128];
  u32 size, kb = 0;
  while (mx_fio_dread(d, name, sizeof name, &size) > 0) {
    if (name[0] == '.')
      continue;
    kb += (size + 1023) / 1024;
    if (depth > 0 && size == 0) {
      mx_snprintf(sub, sizeof sub, "%s/%s", path, name);
      kb += dir_kb(sub, depth - 1);
    }
  }
  mx_fio_dclose(d);
  return kb;
}

static void vers_read(int g) {
  nvers = game_vers(g, vers);
  vthere = game_ver_there(vers, nvers);
  vcur = game_ver_pick(g, vers, nvers);
}

static void enter(int g) {
  hub_game = g;
  in.x = 0, in.v = 0, leaving = 0, asking = 0;
  nvers = vthere = 0, vcur = -1;
  if (games[g].store) {
    size_kb = games[g].size_kb; /* to download */
    return;
  }
  if (games[g].builtin)
    return;
  vers_read(g);
  char path[112];
  game_path(path, sizeof path, g, "");
  path[strlen(path) - 1] = 0;
  size_kb = dir_kb(path, 2);
}

/* the hub of game g at once, without its way in (back from a game with the
   home button: the game's page as it was left) */
void hub_open(int g) {
  enter(g);
  in.x = 1;
  screen = SCR_HUB;
}

/* after a start from it: entered again next time (its size read again) */
void hub_reset(void) { hub_game = -1; }

/* text wrapped at width w, at most lines lines; returns the y after it */
static float para(float x, float y, float w, const char *s, int lines) {
  char line[128];
  float lh = text_line(FONT_BODY) + 4;
  while (*s && lines-- > 0) {
    u32 n = 0, cut = 0;
    while (s[n] && n < sizeof line - 1) {
      line[n] = s[n], line[n + 1] = 0;
      if (s[n] == ' ')
        cut = n;
      if (d_text_w(FONT_BODY, line) > w)
        break;
      n++;
    }
    if (s[n] && cut)
      n = cut;
    line[n] = 0;
    d_text(FONT_BODY, x, y, line, argb(C_DIM, 1));
    y += lh;
    s += n;
    while (*s == ' ')
      s++;
  }
  return y;
}

static void fact(float x, float y, float w, const char *label, const char *value) {
  d_label(x, y, label, argb(C_FAINT, 1));
  d_text_fit(FONT_BODY, FONT_SMALL, x, y + 28, w, value, argb(C_WHITE, 1));
}

/* Play of game g (Home's cross, the hub's): 0 it may start; 1 its data is
   there in two or more versions and none is chosen: the hub asks which */
int hub_ask(int g) {
  if (!games[g].versions[0])
    return 0;
  if (g != hub_game)
    enter(g);
  else
    vers_read(g);
  if (vcur >= 0)
    return 0;
  asking = 1, vsel = game_ver_next(g, vers, nvers, nvers - 1);
  screen = SCR_HUB;
  return 1;
}

void hub_draw(void) {
  int g = focus_game();
  if (g < 0) {
    screen = SCR_HOME;
    return;
  }
  if (g != hub_game)
    enter(g);
  if (hub_ask_test)
    hub_ask_test = 0, hub_ask(g);
  spring_step(&in, leaving ? 0 : 1, W_HUB, frame_dt);
  if (hub_pin >= 0)
    in.x = hub_pin;
  if (leaving && in.x < 0.004f) {
    /* the tile is back on the shelf */
    screen = SCR_HOME, hub_game = -1;
    home_draw();
    return;
  }
  const struct game *gm = &games[g];
  float way = in.x;
  /* the details: once Home's text is gone */
  float k = clampf((way - 0.45f) / 0.55f, 0, 1);
  int wide = SCR_W > 1100;

  /* the slab, turned towards the light */
  struct tile_look t;
  memset(&t, 0, sizeof t);
  t.w = wide ? 262 : 206, t.h = wide ? 370 : 290; /* a DVD case */
  t.x = wide ? 120 : MARGIN, t.y = 150;
  t.turn = 24;

  /* the shelf going, the game's tile on its way here (home.c) */
  home_scene(way, &t);
  ui_fade = k;

  /* the details */
  float x = (wide ? 500 : t.x + t.w + 64) + (1 - k) * 20, x1 = SCR_W - MARGIN, y = 120;
  d_label(x, y, g == run_game ? "Paused" : gm->type[0] ? gm->type : "Game", argb(C_LAMP, 1));
  d_text_fit(FONT_DISP, FONT_TITLE, x - 2, y + 58, x1 - x, gm->title, argb(C_WHITE, 1));
  y += 96;
  if (gm->desc[0])
    y = para(x, y, x1 - x, gm->desc, 3);
  y += 14;
  float bx = x;
  int paused = g == run_game;
  if (asking) {
    /* which version: those there, left and right, cross plays it */
    d_label(x, y - 6, "Which version?", argb(C_LAMP, 1));
    for (int j = 0; j < nvers; j++)
      if (vers[j].there)
        bx += d_button(bx, y + 16, j == vsel ? SYM_CROSS : "", vers[j].name, j == vsel) + 12;
  } else if (gm->store || store_installing(gm->dir)) {
    /* the store's, or one being installed (its data after it): Install, or
       what the downloader does with it and how far */
    float pct;
    const char *st = store_job_state(gm->dir, &pct);
    bx += d_button(bx, y, st ? "" : SYM_CROSS, st ? st : "Install", !st) + 12;
    if (st)
      bx += d_button(bx, y, SYM_SQUARE, "Cancel", 0) + 12;
    if (pct >= 0) {
      d_rect(bx, y + 14, x1, y + 20, argb(C_SLAB, 1), argb(C_SLAB, 1));
      d_rect(bx, y + 14, bx + (x1 - bx) * pct, y + 20, argb(C_LAMP, 1), argb(C_LAMP, 1));
    }
  } else if (gm->builtin) {
    bx += d_button(bx, y, SYM_CROSS, "Open", 1) + 12;
  } else {
    bx += d_button(bx, y, SYM_CROSS, paused ? "Resume" : "Play", 1) + 12;
    /* its update: what the downloader does with it, or triangle */
    float pct;
    const char *st = store_job_state(gm->dir, &pct);
    char u[40];
    if (paused)
      bx += d_button(bx, y, SYM_SQUARE, "Close", 0) + 12;
    else if (st) {
      mx_snprintf(u, sizeof u, "Update: %s", st);
      bx += d_button(bx, y, SYM_SQUARE, u, 0) + 12;
    } else if (gm->upd) {
      mx_snprintf(u, sizeof u, "Update %s", gm->upd_version);
      bx += d_button(bx, y, SYM_SQUARE, u, 0) + 12;
    }
    if (!asking)
      bx += d_button(bx, y, SYM_TRIANGLE, "Options", 0) + 12;
  }
  y += 82;
  d_rect(x, y - 18, x1, y - 17, argb(C_WHITE, 0.08f), argb(C_WHITE, 0.08f));
  char v[64];
  float col = (x1 - x) / 3;
  if (!gm->store && gm->version[0]) {
    /* installed by the store: its version (the year is in the caption on Home) */
    if (gm->upd)
      mx_snprintf(v, sizeof v, "%s, %s there", gm->version, gm->upd_version);
    else
      mx_snprintf(v, sizeof v, "%s", gm->version);
    fact(x, y + 8, col - 16, "Version", v);
  } else
    fact(x, y + 8, col - 16, "Year", gm->year[0] ? gm->year : "-");
  if (size_kb >= 1024)
    mx_snprintf(v, sizeof v, "%u.%u MB", size_kb / 1024, (size_kb % 1024) * 10 / 1024);
  else
    mx_snprintf(v, sizeof v, "%u KB", size_kb);
  if (gm->builtin) {
    fact(x + col, y + 8, x1 - x - col, "Where", "Part of the shell, updated with it");
    static const char *const hints_bi[] = {SYM_CROSS, "Open", SYM_CIRCLE, "Back", 0};
    hints_draw(hints_bi);
    ui_fade = 1;
    status_draw();
    return;
  }
  if (gm->store) {
    fact(x + col, y + 8, col - 16, "To download", v);
    fact(x + 2 * col, y + 8, col, "Version", gm->version[0] ? gm->version : "-");
    static const char *const hints_store[] = {SYM_CROSS, "Install", SYM_CIRCLE, "Back", 0};
    static const char *const hints_busy[] = {SYM_SQUARE, "Cancel", SYM_CIRCLE, "Back", 0};
    float pct;
    hints_draw(store_job_state(gm->dir, &pct) ? hints_busy : hints_store);
    ui_fade = 1;
    status_draw();
    return;
  }
  fact(x + col, y + 8, col - 16, "Size", v);
  game_path(v, sizeof v, g, "");
  v[strlen(v) - 1] = 0;
  fact(x + 2 * col, y + 8, col, "Where", v);
  y += 80;
  if (nvers) {
    /* its data: the version it starts */
    if (vcur >= 0 && vers[vcur].there)
      mx_snprintf(v, sizeof v, "%s", vers[vcur].name);
    else if (vcur >= 0)
      mx_snprintf(v, sizeof v, "%s (not there)", vers[vcur].name);
    else
      mx_snprintf(v, sizeof v, "Asked at Play");
    fact(x, y, col - 16, "Data", v);
    if (vthere >= 2 && vcur >= 0) {
      int k = 0;
      char l[64] = "";
      for (int j = 0; j < nvers; j++)
        if (vers[j].there)
          k += mx_snprintf(l + k, sizeof l - k, "%s%s", k ? ", " : "", vers[j].name);
      fact(x + col, y, 2 * col - 16, "Versions", l);
    }
    y += 80;
  }

  float upct;
  int ujob = store_job_state(gm->dir, &upct) != 0;
  static const char *const hints_upd[] = {SYM_CROSS, "Play", SYM_SQUARE, "Update", SYM_TRIANGLE, "Options", SYM_CIRCLE, "Back", 0};
  static const char *const hints_cancel[] = {SYM_CROSS, "Play", SYM_SQUARE, "Cancel the update", SYM_TRIANGLE, "Options", SYM_CIRCLE, "Back", 0};
  static const char *const hints[] = {SYM_CROSS, "Play", SYM_TRIANGLE, "Options", SYM_CIRCLE, "Back", 0};
  static const char *const hints_ask[] = {SYM_CROSS, "Play this one", SYM_CIRCLE, "Back", 0};
  static const char *const hints_paused[] = {SYM_CROSS, "Resume", SYM_SQUARE, "Close", SYM_TRIANGLE, "Options",
                                             SYM_CIRCLE, "Back", 0};
  static const char *const hints_inst[] = {SYM_SQUARE, "Cancel", SYM_TRIANGLE, "Options", SYM_CIRCLE, "Back", 0};
  hints_draw(paused ? hints_paused : asking ? hints_ask : store_installing(gm->dir) ? hints_inst : ujob ? hints_cancel : gm->upd ? hints_upd : hints);
  ui_fade = 1;
  status_draw();
}

void hub_input(void) {
  if (leaving)
    return;
  if (asking) {
    int g = hub_game;
    if (pad_pressed & MX_PAD_LEFT)
      for (int k = 1; k < nvers; k++) {
        int j = (vsel - k + nvers) % nvers;
        if (vers[j].there) {
          vsel = j;
          break;
        }
      }
    if (pad_pressed & MX_PAD_RIGHT)
      vsel = game_ver_next(g, vers, nvers, vsel);
    if (pad_pressed & MX_PAD_CIRCLE)
      asking = 0;
    else if (pad_pressed & MX_PAD_CROSS && g >= 0) {
      game_ver_save(g, vers[vsel].word);
      vcur = vsel, asking = 0;
      screen = SCR_LAUNCH;
    }
    return;
  }
  if (pad_pressed & MX_PAD_CIRCLE)
    leaving = 1;
  float pct;
  int job = hub_game >= 0 && store_job_state(games[hub_game].dir, &pct);
  if (pad_pressed & MX_PAD_CROSS && hub_game >= 0 && (games[hub_game].store || store_installing(games[hub_game].dir))) {
    if (!job)
      store_install(hub_game);
  } else if (pad_pressed & MX_PAD_CROSS) {
    if (hub_game < 0 || hub_game == run_game || !hub_ask(hub_game))
      screen = SCR_LAUNCH;
  } else if (pad_pressed & MX_PAD_SQUARE && hub_game >= 0 && hub_game != run_game && job) {
    store_cancel(games[hub_game].dir);
  } else if (pad_pressed & MX_PAD_SQUARE && hub_game >= 0 && hub_game != run_game && games[hub_game].upd) {
    store_update(hub_game);
  } else if (pad_pressed & MX_PAD_TRIANGLE && hub_game >= 0 && !games[hub_game].store && !games[hub_game].builtin) {
    options_open(hub_game);
  } else if (pad_pressed & MX_PAD_SQUARE && hub_game >= 0 && hub_game == run_game) {
    char m[48];
    strncpy(m, games[hub_game].title, sizeof m - 1), m[sizeof m - 1] = 0;
    game_close();
    toast(N_INFO, "Closed", m, 0);
  }
}

/* the game menu's Controllers: the same page as Settings › Controllers
   (pads.c), the paused game at the left; circle goes back to the game
   menu, the home button into the game (main.c) */
void gamepads_draw(void) {
  int g = run_game;
  if (g < 0) { /* the game ended meanwhile */
    screen = SCR_HOME;
    return;
  }
  room_begin(-1);
  room_light(MARGIN + 130, 240, 360, 280, 0.06f);
  d_begin_2d();
  room_draw();
  float x0 = MARGIN + 260 + 64, x1 = SCR_W - MARGIN;
  if (x1 > x0 + 620)
    x1 = x0 + 620;
  /* the game, paused: what circle goes back to */
  d_label(MARGIN, 120, "Paused", argb(C_LAMP, 1));
  d_text_fit(FONT_TITLE, FONT_BODY, MARGIN, 162, x0 - MARGIN - 40, games[g].title, argb(C_WHITE, 1));
  row_note(MARGIN, 200, "Circle: its menu.");
  row_note(MARGIN, 226, "Home: back into the game.");
  char crumb[64];
  mx_snprintf(crumb, sizeof crumb, "%s" DOT "Controllers", games[g].title);
  d_label(x0, 110, crumb, argb(C_LAMP, 1));
  d_text(FONT_DISP, x0 - 2, 162, "Controllers", argb(C_WHITE, 1));
  pads_draw(x0, x1, 264, 1, 0);
  hints_draw(pads_hints("Game menu"));
  tray_draw();
}

void gamepads_input(void) {
  if (!pads_input(pad_pressed))
    screen = SCR_HUB;
}
