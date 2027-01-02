/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "plat.h"
#include "room.h"
#include "frostbite.h"
#include "sixty.h"
#include "tempo.h"
#define MAX_GAMES 512
enum { ENG_UNKNOWN, ENG_UNREAL, ENG_UNITY };
enum { ST_NONE, ST_WAIT, ST_LIFTED, ST_NOLIMIT, ST_FAIL, ST_OFF };
enum { MODE_AUTO, MODE_ON, MODE_OFF };
typedef struct {
  char tid[10], ver[24], name[96], icon[96];
  int mode;                      /* MODE_*: what to do with this game */
  int hzok, hzbad;                      /* it has run at 120 Hz for a while */
  int hz120;                     /* ask the TV for 120 Hz: 0 = what the switch for all says, 1 = yes, 2 = no */
  int bad;                       /* times in a row it closed right after a change; 2 = off */
  int smooth, sm_state, sm_hz, fps, own_limit;
  int res_state;                 /* 1 = soon, 2 = it works, 3 = not in this game, 4 = at the next start */
#define RES_720 72              /* not in %: 1280 x 720 */
  int res;                       /* resolution inside the game, in % of its own; 0 = 100 */
  int gfx, gfx_can, gfx_state, met, sharp;     /* sharp: 1 soon, 2 on, 3 not possible, 4 at the next start */   /* GFX_*: asked for, possible in this game; UE_* */          /* Unity: movement at 60 as well; 2 = no */
  int nat;                       /* pictures in between are wanted, but: 1 = it runs at 60 by itself, 2 = seen not to hold it */
  int fg, fgs, gen;              /* pictures in between: wanted; 1 soon, 2 on, 3 not possible, 4 at the next start, 5 not needed now; how many a second */
  int ran;                       /* one of those known to go too fast, and its owner wants it without its limit all the same */
  int fgx;                       /* the console went off while pictures in between were on in this one, or, a PS4 game, any code of ours for the chip: those never get it again */
  int base;                      /* 1: its pictures were too big for pictures in between, told that it runs on a normal PS4 while they are wanted; 2: that did not help */
  int proved;                    /* ran well for a minute with what was changed, since this program runs: closing it soon after says nothing any more */
  sixty_t sixty;                 /* the 60 FPS mode of its engine, known from an earlier start */
  frost_t frost;                 /* its settings, if it is a Frostbite game: known from an earlier start */
  int tempo, tempo_st; keep_t keep; /* its owner lets us try what holds it at 30 (off unless asked for); PS_*; what did, known from an earlier start */
  room_t room;                   /* it had no memory left for pictures in between: takes less from its next start on */
  int slow;                      /* went too fast without its limit and could not be helped: has it back. 2 = can freeze without it */
  int guard, stuck;              /* 2 above, and what keeps it from freezing is there: goes without its limit; it froze even so: keeps its limit until its owner says otherwise */
  int fixed;                     /* went too fast and has a shorter smallest step now */
  int patch; char patch_ver[12];  /* PT_*, a patch of somebody else for this game */
  int nofps;                     /* it runs, and its pictures cannot be counted */
  int engine, state, live, hz_state, running;
  uint64_t fhint[2];                          /* see frost_hint */
  int frostok;                                /* a Frostbite game that has held 120: has them from its start on */
  int fgok;                                   /* pictures in between have worked in it, kept: they can begin sooner */
  int usual; float mean; int nmean;            /* how many pictures a second it had the last time it was played, kept; and what that is made of while it runs */
  int last;                                   /* the how manieth start of a game its last one was, 0 = not seen yet */
  int hz_out, hz_level, hz_why, hz_may; uint32_t hz_raw;      /* 120 Hz: hz_may: whether its own file says that it may have them, 1 = yes, 2 = no, 0 = not said; what the output was measured at, 0 = not yet; PACE_* and HZ_* of hz.h; the system's last answer. As they were when it last ran */
} game_t;
extern game_t games[MAX_GAMES];
extern int ngames;
extern int g_all;
extern int g_active;             /* the big switch: what games without a switch of their own moved do */
extern int g_hz;                 /* 120 Hz for all games */
extern int g_hz_tv;              /* 0 not known, 1 = the output was at 120 Hz, 2 = the TV or the console's settings do not give it */
extern int g_media;
extern int g_ui;                 /* how its owner wants the page to look, see LOOK in ui.html */
extern int g_loose;              /* at 120 Hz: all a game can draw, also where that is not steady. 0 = 60 then */
extern int g_other_hz;           /* another program that does it: see plat_other_hz */
extern int g_open;                 /* the app was opened: games may be touched */
extern int g_autostart, g_notices;
extern int g_temp, g_hot;           /* degrees; too hot, so games have their limit back for now */
void    app_lock(void);
int     app_trylock(void);
void    app_unlock(void);
void    games_scan(void);
void    game_meta(game_t *g);     /* its version again: an update may have come */
game_t *game_get(const char *tid, int add);
void    config_load(void);
void    start_lost(void);        /* the same for its first minutes */
void    between_lost(void);      /* after config_load: did the console go off with pictures in between? */
void    careful_once(void);      /* after those two: choices of earlier versions that are not safe */
int     own_code(const game_t *g);        /* a PS4 game that is to have code of ours on the graphics chip */
void    own_code_off(game_t *g);
void    config_save(void);
int     watcher_step(void);      /* returns ms to sleep */
void    watcher_quit(void);
int     game_on(const game_t *g);
int     game_hz(const game_t *g);
int     game_both(const game_t *g);        /* 120 Hz and pictures in between, both wanted for it */
#define HOLDS_60 50                          /* it had fewer than that when it was last played: no pictures in between at 120 Hz */
extern char g_was[16];                 /* the version that ran the last time */
extern int g_plays; void game_played(game_t *g);      /* in which order the games were started, for the page */
int known_freeze(const char *tid);        /* a PS4 game that can freeze above 30, see gpu/order.c */
