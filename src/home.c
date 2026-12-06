/* MXSHELL2: Home, the shelf (the mockups' "Home A"). A row of tiles on a
   floor; the lit one has its caption under it, as a label in a museum. The
   light moves with the focus (a spring); the tiles beside it turn a little
   and rest in half-shadow. Layout in units (pn.h). */
#include <mx/debug.h>
#include <mx/pad.h>
#include <string.h>

#include "pn.h"

/* tiles as DVD cases, 1 : 1.41 */
#define BIG_W 236.0f
#define BIG_H 333.0f
#define SMALL_W 162.0f
#define SMALL_H 228.0f
#define GAP 28.0f

static int focus;
static struct spring fpos, shift;

int home_sec;
const char *const sec_name[NSECS] = {"Games", "Apps", "Settings"};
static int focus_of[NSECS];

/* the row of the section: the programs that name it, installed, and last
   the Store tile when the store has more for it; in the store (cross on
   that tile) the store's programs of the section alone */
#define STORE_TILE (-2)
int home_store; /* the shelf shows the store's programs */
static int row[MAX_GAMES + 1], nrow, nstore;
static int ntiles(void) {
  nrow = nstore = 0;
  for (int i = 0; i < ngames; i++)
    if (games[i].sec == home_sec) {
      nstore += games[i].store != 0;
      if ((games[i].store != 0) == (home_store != 0))
        row[nrow++] = i;
    }
  if (!home_store && nstore)
    row[nrow++] = STORE_TILE;
  return nrow;
}
/* the game of tile i, -1: none (STORE_TILE: the store's) */
static int game_at(int i) {
  int n = ntiles();
  return i >= 0 && i < n && row[i] >= 0 ? row[i] : -1;
}
static int store_at(int i) { return i >= 0 && i < ntiles() && row[i] == STORE_TILE; }

/* into the store's shelf, or out of it onto its tile */
static void store_go(int in) {
  if (in) {
    focus_of[home_sec] = focus;
    home_store = 1, focus = 0;
  } else {
    home_store = 0;
    int n = ntiles();
    focus = n - 1;
    for (int i = 0; i < n; i++)
      if (row[i] == STORE_TILE)
        focus = i;
  }
  home_enter();
}

int focus_game(void) { return game_at(focus); }

void home_enter(void) {
  int n = ntiles();
  if (focus >= n)
    focus = n ? n - 1 : 0;
  fpos.x = (float)focus, fpos.v = 0;
}

void home_focus_on(int g) {
  if (g < 0 || g >= ngames || games[g].sec == SEC_SETTINGS)
    return;
  focus_of[home_sec] = focus;
  home_sec = games[g].sec;
  home_store = games[g].store != 0;
  int n = ntiles();
  for (int i = 0; i < n; i++)
    if (row[i] == g)
      focus = i;
  home_enter();
}

static void section_go(int d) {
  int s = home_sec + d;
  if (s < 0 || s >= NSECS)
    return;
  if (s == SEC_SETTINGS) {
    /* Settings is its own screen, the last section */
    settings_enter();
    return;
  }
  if (home_store)
    store_go(0);
  focus_of[home_sec] = focus;
  home_sec = s, focus = focus_of[s];
  home_enter();
  shift.x = 0, shift.v = 0;
}

static float lit_of(int i) {
  float d = fpos.x - (float)i;
  return clampf(1.0f - (d < 0 ? -d : d), 0, 1);
}

static void layout(int i, struct tile_look *t) {
  float x = MARGIN - shift.x;
  for (int k = 0; k < i; k++)
    x += SMALL_W + (BIG_W - SMALL_W) * lit_of(k) + GAP;
  float l = lit_of(i);
  memset(t, 0, sizeof *t);
  t->w = SMALL_W + (BIG_W - SMALL_W) * l;
  t->h = SMALL_H + (BIG_H - SMALL_H) * l;
  t->x = x, t->y = FLOOR_Y - t->h;
  t->turn = ((float)i < fpos.x ? 16.0f : -16.0f) * (1 - l);
  t->lit = l;
  /* the row fades out at the right edge */
  t->fade = clampf(1.0f - (x + t->w - (SCR_W - MARGIN * 0.5f)) / 120.0f, 0, 1);
  int g = game_at(i);
  if (g >= 0) {
    t->base = games[g].base;
    t->tex = games[g].tex;
    t->tex_u = 1, t->tex_v = games[g].tex_v;
    /* the store's: dimmed, lit a little more when focused */
    if (games[g].store && !home_store)
      t->fade *= 0.42f + 0.33f * l;
  } else
    t->base = store_at(i) ? 0x1C3A5A : 0x23262C;
}

u32 home_focus_colour(void) {
  int g = game_at(focus);
  return g >= 0 ? games[g].base : 0x23262C;
}

/* k: the tile on its way to the hub's slab (0 on the shelf), where its
   text has more room around it */
static void tile_text(int i, const struct tile_look *t, float k) {
  /* a cover speaks for itself: text only on a tile without one */
  if (t->fade < 0.05f || t->tex)
    return;
  float a = t->fade * (0.45f + 0.55f * t->lit);
  int g = game_at(i);
  const char *name = g >= 0 ? games[g].title : store_at(i) ? "Store" : "";
  int size = t->lit > 0.5f ? FONT_TITLE : FONT_TILE;
  float pad = 14 + 2 * t->lit + 4 * k;
  d_text_fit(size, FONT_BODY, t->x + pad, t->y + pad + (t->lit > 0.5f ? 26 : 20) + 4 * k, t->w - 2 * pad, name,
             argb(C_WHITE, a));
  char more[24];
  mx_snprintf(more, sizeof more, "%d to install", nstore);
  const char *sub = g >= 0 ? (games[g].type[0] ? games[g].type : home_sec == SEC_GAMES ? "Game" : sec_name[home_sec])
                    : store_at(i) ? more : "System";
  d_label(t->x + 16 + 4 * k, t->y + t->h - 16 - 6 * k, sub, argb(C_WHITE, 0.7f * a));
}

static void caption(float x) {
  float y = 488;
  char meta[96];
  const char *kick, *title, *act;
  int g = game_at(focus);
  if (g >= 0) {
    const struct game *gm = &games[g];
    char where[24];
    game_path(where, sizeof where, g, "");
    char *colon = strchr(where, ':');
    if (colon)
      colon[1] = 0;
    kick = home_sec == SEC_APPS ? "Open" : "Play";
    title = gm->title;
    mx_snprintf(meta, sizeof meta, "%s%s%s%s%s", gm->year, gm->year[0] ? DOT : "", gm->type,
                gm->type[0] ? DOT : "", where);
    if (gm->builtin == BI_DOWNLOADS) {
      store_watch();
      downloads_summary(meta, sizeof meta);
    } else if (gm->builtin)
      mx_snprintf(meta, sizeof meta, "%s" DOT "part of the shell", gm->type);
    act = kick;
    if (g == run_game)
      kick = "Paused", act = "Resume";
    if (!gm->store && store_installing(gm->dir)) {
      /* being installed (its data after it): not to be played yet */
      float pct;
      const char *st = store_job_state(gm->dir, &pct);
      u32 n = (u32)strlen(meta);
      kick = "Installing", act = 0;
      if (st)
        mx_snprintf(meta + n, sizeof meta - n, DOT "%s", st);
    } else if (!gm->store) {
      /* an update: running, or there */
      float pct;
      const char *st = store_job_state(gm->dir, &pct);
      u32 n = (u32)strlen(meta);
      if (st)
        mx_snprintf(meta + n, sizeof meta - n, DOT "Update: %s", st);
      else if (gm->upd)
        mx_snprintf(meta + n, sizeof meta - n, DOT "Update %s there", gm->upd_version);
    }
    if (gm->store) {
      /* the store's: Install, or what the downloader does with it */
      float pct;
      const char *st = store_job_state(gm->dir, &pct);
      kick = "In the store";
      act = st ? 0 : "Install";
      mx_snprintf(meta, sizeof meta, "%s%s%s%s%u.%u MB to download%s%s", gm->year, gm->year[0] ? DOT : "", gm->type,
                  gm->type[0] ? DOT : "", gm->size_kb / 1024, (gm->size_kb % 1024) * 10 / 1024, st ? DOT : "",
                  st ? st : "");
    }
  } else if (store_at(focus)) {
    kick = "Store", title = "Store", act = "Open";
    mx_snprintf(meta, sizeof meta, "%d %s to install from the store", nstore,
                home_sec == SEC_GAMES ? (nstore == 1 ? "game" : "games") : (nstore == 1 ? "program" : "programs"));
  } else {
    /* a section with nothing in it */
    kick = sec_name[home_sec], title = games_searching ? "Looking" : "Nothing here yet", act = 0;
    mx_snprintf(meta, sizeof meta, home_sec == SEC_APPS ? "Programs with section=apps in their game.ini show here"
                                                        : "Programs without section= in their game.ini show here");
  }
  if (x > SCR_W - MARGIN - 420)
    x = SCR_W - MARGIN - 420;
  d_label(x, y, kick, argb(C_LAMP, 1));
  d_text_fit(FONT_DISP, FONT_TITLE, x - 2, y + 54, SCR_W - MARGIN - x, title, argb(C_WHITE, 1));
  d_text(FONT_BODY, x, y + 86, meta, argb(C_DIM, 1));
  float bx = x;
  if (act)
    bx += d_button(bx, y + 104, SYM_CROSS, act, 1) + 12;
  if (g >= 0)
    d_button(bx, y + 104, SYM_TRIANGLE, "Details", 0);
}

/* less of a tile than this is not drawn: a layer that faint only darkens
   16-bit colour */
#define FADE_MIN 0.06f

static float mixf(float a, float b, float k) { return a + (b - a) * k; }

void home_draw(void) { home_scene(0, 0); }

/* k > 0: the game's hub coming in (hub.c draws its details over this). The
   lit tile goes to the slab's place and turn; the other tiles, the floor,
   the shelf's lights and Home's text fade, the hub's light comes up. All
   in the one opaque room, as ever (pn.h) */
void home_scene(float k, const struct tile_look *slab) {
  float out = clampf(1 - 2.2f * k, 0, 1); /* the shelf's own things */
  int hub = k > 0.995f;
  spring_step(&fpos, (float)focus, W_FOCUS, frame_dt);
  int visible = (int)((SCR_W - 2 * MARGIN - BIG_W) / (SMALL_W + GAP)) + 1;
  int over = focus - (visible - 2);
  spring_step(&shift, over > 0 ? (float)over * (SMALL_W + GAP) : 0.0f, W_FOCUS, frame_dt);

  int n = ntiles();
  struct tile_look t;
  /* where the light is: the middle of the lit tiles, weighted */
  float lxp = 0, wsum = 0, fx = MARGIN;
  for (int i = 0; i < n; i++) {
    layout(i, &t);
    lxp += (t.x + t.w * 0.5f) * t.lit, wsum += t.lit;
    if (t.lit > 0.5f)
      fx = t.x;
  }
  lxp = wsum > 0 ? lxp / wsum : MARGIN + BIG_W / 2;
  /* the lit tile, on the shelf or on its way */
  struct tile_look ft;
  layout(focus, &ft);
  if (slab) {
    ft.x = mixf(ft.x, slab->x, k), ft.y = mixf(ft.y, slab->y, k);
    ft.w = mixf(ft.w, slab->w, k), ft.h = mixf(ft.h, slab->h, k);
    ft.turn = mixf(ft.turn, slab->turn, k), ft.lit = mixf(ft.lit, 1, k), ft.fade = mixf(ft.fade, 1, k);
  }

  /* the room: the floor, the cone of light from above, its pool on the
     floor, the tiles' shadows */
  room_begin(hub ? -1 : FLOOR_Y);
  room_floor(1 - k);
  if (!hub) {
    room_light(lxp, 0, 340, FLOOR_Y + 50, 0.28f * (1 - k));
    room_light(lxp, FLOOR_Y + 2, 300, 44, 0.34f * (1 - k));
  }
  if (slab)
    room_light(slab->x + slab->w * 0.4f, 220, 420, 360, 0.08f * k);
  for (int i = 0; i < n && !hub; i++) {
    layout(i, &t);
    t.fade *= out;
    if (t.fade > FADE_MIN)
      room_shadow(t.x + t.w * 0.5f, FLOOR_Y + 4, t.w * 0.62f, 20 + 12 * t.lit, (0.35f + 0.3f * t.lit) * t.fade);
  }
  d_begin_2d();
  room_draw();

  /* the tiles, their reflections first */
  d_begin_3d();
  light_at(slab ? mixf(lxp, slab->x, k) : lxp, 0);
  for (int i = 0; i < n && !hub; i++) {
    layout(i, &t);
    if (i == focus)
      t = ft; /* its reflection goes with it, and fades */
    t.fade *= out;
    if (t.fade > FADE_MIN)
      d_tile_reflection(&t);
  }
  for (int i = 0; i < n && !hub; i++) {
    layout(i, &t);
    t.fade *= out;
    if (t.fade > FADE_MIN && i != focus)
      d_tile(&t);
  }
  if (n > 0)
    d_tile(&ft);
  d_begin_2d();
  for (int i = 0; i < n && !hub; i++) {
    layout(i, &t);
    t.fade *= out;
    if (i != focus)
      tile_text(i, &t, 0);
  }
  if (n > 0)
    tile_text(focus, &ft, k);
  if (k > 0.4f)
    return;
  /* Home's own text: gone before the hub's comes */
  ui_fade = clampf(1 - 2.5f * k, 0, 1);
  caption(fx);

  static const char *const hints_play[] = {SYM_CROSS, "Open", SYM_TRIANGLE, "Details", "L1", "Section", "R1", "Section", 0};
  static const char *const hints_sys[] = {SYM_CROSS, "Open", "L1", "Section", "R1", "Section", 0};
  static const char *const hints_none[] = {"L1", "Section", "R1", "Section", 0};
  static const char *const hints_store[] = {SYM_CROSS, "Install", SYM_TRIANGLE, "Details", SYM_CIRCLE, "Back", 0};
  static const char *const hints_back[] = {SYM_CIRCLE, "Back", 0};
  int fg = game_at(focus);
  hints_draw(home_store ? (fg >= 0 ? hints_store : hints_back)
             : n == 0 ? hints_none : fg >= 0 ? hints_play : hints_sys);
  ui_fade = 1;
  if (!slab)
    status_draw();
}

void home_input(void) {
  int n = ntiles();
  if (home_store && n == 0) {
    /* all of it installed: back to the shelf */
    store_go(0);
    n = ntiles();
  }
  if (pad_pressed & MX_PAD_LEFT && focus > 0)
    focus--;
  if (pad_pressed & MX_PAD_RIGHT && focus + 1 < n)
    focus++;
  if (pad_pressed & MX_PAD_L1)
    section_go(-1);
  if (pad_pressed & MX_PAD_R1)
    section_go(1);
  if (home_store && pad_pressed & MX_PAD_CIRCLE) {
    store_go(0);
    return;
  }
  if (pad_pressed & MX_PAD_CROSS && store_at(focus)) {
    store_go(1);
    return;
  }
  if (pad_pressed & MX_PAD_CROSS && n > 0 && game_at(focus) >= 0 && games[game_at(focus)].store) {
    float pct;
    if (!store_job_state(games[game_at(focus)].dir, &pct))
      store_install(game_at(focus));
  } else if (pad_pressed & MX_PAD_CROSS && n > 0 && game_at(focus) >= 0 && store_installing(games[game_at(focus)].dir)) {
    ; /* being installed: not yet */
  } else if (pad_pressed & MX_PAD_CROSS && n > 0) {
    int g = game_at(focus);
    /* its data in two versions, none chosen: the hub asks which first */
    if (g >= 0 && (g == run_game || !hub_ask(g)))
      screen = SCR_LAUNCH;
  }
  if (pad_pressed & MX_PAD_TRIANGLE && game_at(focus) >= 0)
    screen = SCR_HUB;
}
