/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "plat.h"
#include "room.h"
#include "frostbite.h"
#include "sixty.h"
#define MAX_GAMES 512
enum { ENG_UNKNOWN, ENG_UNREAL, ENG_UNITY };
enum { ST_NONE, ST_WAIT, ST_LIFTED, ST_NOLIMIT, ST_FAIL, ST_OFF };
enum { MODE_AUTO, MODE_ON, MODE_OFF };
typedef struct {
  char tid[10], ver[24], name[96], icon[96];
  int mode;                      /* MODE_*: what to do with this game */
  int hz120;                     /* ask the TV for 120 Hz: 0 = what the switch for all says, 1 = yes, 2 = no */
  int bad;                       /* times in a row it closed right after a change; 2 = off */
  int smooth, sm_state, sm_hz, fps, own_limit;
  int res_state;                 /* 1 = soon, 2 = it works, 3 = not in this game, 4 = at the next start */
  int res;                       /* resolution inside the game, in % of its own; 0 = 100 */
  int gfx, gfx_can, gfx_state, met, sharp;     /* sharp: 1 soon, 2 on, 3 not possible, 4 at the next start */   /* GFX_*: asked for, possible in this game; UE_* */          /* Unity: movement at 60 as well; 2 = no */
  int nat;                       /* pictures in between are wanted, but: 1 = it runs at 60 by itself, 2 = seen not to hold it */
  int fg, fgs, gen;              /* pictures in between: wanted; 1 soon, 2 on, 3 not possible, 4 at the next start, 5 not needed now; how many a second */
  int ran;                       /* one of those known to go too fast, and its owner wants it without its limit all the same */
  int fgx;                       /* the console went off while pictures in between were on in this one */
  int base;                      /* 1: its pictures were too big for pictures in between, told that it runs on a normal PS4 while they are wanted; 2: that did not help */
  int proved;                    /* ran well for a minute with what was changed, since this program runs: closing it soon after says nothing any more */
  sixty_t sixty;                 /* the 60 FPS mode of its engine, known from an earlier start */
  frost_t frost;                 /* its settings, if it is a Frostbite game: known from an earlier start */
  room_t room;                   /* it had no memory left for pictures in between: takes less from its next start on */
  int slow;                      /* went too fast without its limit and could not be helped: has it back */
  int fixed;                     /* went too fast and has a shorter smallest step now */
  int patch; char patch_ver[12];  /* PT_*, a patch of somebody else for this game */
  int engine, state, live, hz_state, running;
} game_t;
extern game_t games[MAX_GAMES];
extern int ngames;
extern int g_all;
extern int g_active;             /* the big switch: what games without a switch of their own moved do */
extern int g_hz;                 /* 120 Hz for all games */
extern int g_open;                 /* the app was opened: games may be touched */
extern int g_autostart, g_notices;
extern int g_temp, g_hot;           /* degrees; too hot, so games have their limit back for now */
void    app_lock(void);
void    app_unlock(void);
void    games_scan(void);
void    game_meta(game_t *g);     /* its version again: an update may have come */
game_t *game_get(const char *tid, int add);
void    config_load(void);
void    start_lost(void);        /* the same for its first minutes */
void    between_lost(void);      /* after config_load: did the console go off with pictures in between? */
void    config_save(void);
int     watcher_step(void);      /* returns ms to sleep */
void    watcher_quit(void);
int     game_on(const game_t *g);
int     game_hz(const game_t *g);
int known_freeze(const char *tid);        /* a PS4 game that can freeze above 30, see gpu/order.c */
