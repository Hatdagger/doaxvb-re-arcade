/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef DOAXBV_RECOMP_ARCADE_UI_H
#define DOAXBV_RECOMP_ARCADE_UI_H

#include <stdbool.h>
#include <stdint.h>

#include "arcade_model.h"
#include "overlay_canvas.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Arcade mode's own screens, drawn as overlays while the game runs behind
   them: mostly transparent over a live scene (the island fly-around title,
   the airplane window for team select, the court, the beach after the
   ending), and full-screen panels only for the data-heavy pages (high
   scores, the unlock grid, the operator settings).

   arcade_ui_draw() turns a plain view of the arcade's state into an overlay
   canvas (overlay_canvas.h). It reads no guest memory and keeps no state of
   its own, so every screen can be drawn by a test or by the browser preview
   (tools/arcade-ui-preview) exactly as the runtime draws it. Pictures that
   come from the game's files (portraits, swimsuit icons) are sprite slots;
   the painter draws a stand-in until they are mapped.

   Builds freestanding: no C library calls. */

typedef enum ArcadeUiScreen {
    ARCADE_UI_NONE = 0,
    ARCADE_UI_TITLE,          /* attract: over the island fly-around */
    ARCADE_UI_HIGH_SCORES,    /* attract: full-screen table */
    ARCADE_UI_UNLOCKS,        /* attract: one girl's swimsuit grid, scrolling */
    ARCADE_UI_PICK_GIRL,      /* over the airplane window */
    ARCADE_UI_PICK_PARTNER,   /* over the airplane window */
    ARCADE_UI_ROUND_INTRO,    /* over the court before the first serve */
    ARCADE_UI_MATCH,          /* a small tag during play */
    ARCADE_UI_ROUND_CLEAR,    /* a won match: prize, score, new swimsuit */
    ARCADE_UI_CONTINUE,       /* a lost match: insert coin countdown */
    ARCADE_UI_BONUS_HOPPING,  /* Hopping Game results */
    ARCADE_UI_BONUS_BET,      /* casino bonus: placing the bet */
    ARCADE_UI_BONUS_PAYOUT,   /* casino bonus: what the hand paid */
    ARCADE_UI_NAME_ENTRY,     /* over the beach after the run */
    ARCADE_UI_GAME_OVER,      /* a run that did not rank */
    ARCADE_UI_OPERATOR,       /* the cabinet's settings and counters */
    ARCADE_UI_TRANSITION,     /* black: fades in, then holds over loading */
    /* attract: How to Play, one lesson per pass of the loop */
    ARCADE_UI_LESSON_SERVE,   /* the toss and the three serves */
    ARCADE_UI_LESSON_PASS,    /* receiving and tossing */
    ARCADE_UI_LESSON_SPIKE,   /* spikes, feints, back attacks, blocks */
    ARCADE_UI_LESSON_RULES,   /* rally point, serve, win by two, ladder */
    ARCADE_UI_PICK_RUN,       /* after the team: Weekend Trip / Normal Vacation / Extended Stay; cursor = 3, 6 or 8 */
    ARCADE_UI_CREDITS,        /* a full clear: the roll over the beach during the ending song */
    ARCADE_UI_RATING,         /* attract and boot: the age rating card */
    ARCADE_UI_SCREEN_COUNT
} ArcadeUiScreen;

/* The girl profile's ratings on the pick screens, top to bottom. */
typedef enum ArcadeUiStat {
    ARCADE_UI_POWER = 0,
    ARCADE_UI_SERVE,
    ARCADE_UI_REACH,
    ARCADE_UI_SPEED,
    ARCADE_UI_STATS
} ArcadeUiStat;

typedef enum ArcadeUiCasino {
    ARCADE_UI_BLACKJACK = 0,
    ARCADE_UI_ROULETTE = 1,
} ArcadeUiCasino;

/* Rows of the operator settings, top to bottom. */
typedef enum ArcadeUiOperatorRow {
    ARCADE_UI_OP_COINS_PER_CREDIT = 0,
    ARCADE_UI_OP_FREE_PLAY,
    ARCADE_UI_OP_CONTINUE_SECONDS,
    ARCADE_UI_OP_SUITS_PER_ROUND,
    ARCADE_UI_OP_RUN_LENGTH,  /* the trip played when the player has no choice */
    ARCADE_UI_OP_RUNS_OFFERED, /* which trips the player may pick from */
    ARCADE_UI_OP_CLEAN_ATTRACT, /* attract without the game's attract movie */
    ARCADE_UI_OP_ATTRACT_DEMO,  /* the CPU match demo in attract */
    ARCADE_UI_OP_RESET_SCORES,
    ARCADE_UI_OP_RESET_UNLOCKS,
    ARCADE_UI_OP_DONE,
    ARCADE_UI_OP_ROWS
} ArcadeUiOperatorRow;

/* Left (-1) or right (+1) on an operator row: steps that setting in
   `config` (coins 1-9, continue 5-30 s, trips offered, ...). Rows that are
   actions (resets, DONE) change nothing. */
void arcade_ui_operator_change(ArcadeConfig *config, uint8_t row, int direction);

typedef struct ArcadeUiView {
    ArcadeUiScreen screen;
    /* Frames since this screen appeared, at 60 a second; drives blinking,
       slides, count-ups and scrolling. */
    uint32_t frame;

    /* Cabinet */
    uint16_t credits;
    uint8_t coins;            /* towards the next credit */
    uint8_t coins_per_credit;
    bool free_play;

    /* The run */
    uint8_t girl, partner;    /* ARCADE_NO_GIRL when not picked yet */
    uint8_t opponent[2];
    uint8_t round;            /* 0-based */
    uint8_t rounds;           /* the run's length: 3, 6 or 8 (0: 8) */
    uint8_t runs_offered;     /* ARCADE_RUN_* bits the run length pick offers */
    uint8_t points_to_win;
    uint8_t team_score[2];    /* ours, theirs */
    uint32_t score;           /* the run's score so far */
    uint8_t suits_won;        /* swimsuits this run awarded (the finale's recap) */
    uint8_t continues;        /* continues this run used */
    uint32_t prize;           /* the prize just won (ROUND_CLEAR) */
    uint16_t new_suit;        /* awarded suit, ARCADE_NO_SUIT for none */

    /* Covers the game's screen behind with the overlay's own backdrop,
       for screens shown over a game menu that is not meant to be seen. */
    bool cover;
    /* Draw the screen over a summer sky and sea instead of the game's
       picture: the island map or a place the run passes through. */
    bool backdrop;
    /* CONTINUE? over the game's own results scene: kept to the top of the
       screen, undimmed, so the game's score panel stays in view. */
    bool over_results;
    /* A How to Play lesson over the live CPU demo: drawn as a caption that
       leaves the court in view, not over the drawn court. */
    bool live;

    /* The profile of the girl under the pick cursor: 0..10 a rating, and
       "?" bars while the game's own figures are not read yet. */
    uint8_t rating[ARCADE_UI_STATS];
    bool ratings_known;

    /* Pickers and countdowns */
    uint8_t cursor;           /* girl under the cursor, or operator row */
    uint8_t seconds_left;     /* pick timer, continue, name entry */
    uint8_t seconds_total;

    /* Bonus stages */
    uint32_t nice_points;
    uint32_t clear_points;
    bool fell;                /* Hopping: fell before clearing the course */
    uint8_t casino;           /* ArcadeUiCasino */
    uint32_t bet;             /* the stake of each hand */
    uint32_t payout;          /* this hand's winnings, added to the score; 0 on a loss */
    uint8_t hands;            /* casino: 1 (all on one hand) or 3 (split); 0 reads as 1 */
    uint8_t hand;             /* casino: the hand just played, from 1 */
    uint32_t bonus_total;     /* casino: winnings of the hands so far, this one included */

    /* Name entry and the tables */
    const ArcadeNameEntry *name;
    int rank;                 /* 0-based, -1 when the run did not rank */
    bool cleared;             /* every round cleared */
    const ArcadeHighScores *scores;
    int highlight;            /* table row to highlight, -1 for none */

    /* Unlocks */
    const ArcadeWardrobe *wardrobe;
    /* Who unlocked each suit first (3 initials, [0] == 0 for none), for
       the unlock grid; NULL when unknown. */
    const char (*unlocked_by)[ARCADE_NAME_LENGTH];
    const ArcadeSuitCatalog *catalog;
    uint8_t unlock_girl;

    /* Operator */
    const ArcadeConfig *config;
    uint32_t total_coins, total_runs, total_clears;
} ArcadeUiView;

/* A view with nothing picked, no ranking and the default cabinet. */
void arcade_ui_view_init(ArcadeUiView *view);

/* Draws the view's screen into `canvas`, which it clears first. */
void arcade_ui_draw(const ArcadeUiView *view, RecompCanvas *canvas);

/* ---- Small input rules the screens share --------------------------------- */

/* The pick row's order, the game's own character select order (Kasumi,
   Hitomi, Helena, Leifang, Christie, Lisa, Tina, Ayane): slot -> girl
   (inventory index), and the slot a girl sits in. */
/* How to Play: the lessons are consecutive screens from
   ARCADE_UI_LESSON_SERVE. Which lesson a screen is, or ARCADE_UI_LESSONS
   for any other screen. */
enum { ARCADE_UI_LESSONS = 4 };

/* How long the credits run, final score included (about a minute); the
   ending song (bgm.afs member 6, 230.6 s) plays on under name entry. */
uint32_t arcade_ui_credits_frames(void);
unsigned arcade_ui_lesson_of(ArcadeUiScreen screen);

uint8_t arcade_ui_pick_girl_at(unsigned slot);
unsigned arcade_ui_pick_slot_of(uint8_t girl);

/* Moves a picker cursor (an inventory girl index) along the pick row by
   `step` (-1 or +1), wrapping, and skipping `taken` (ARCADE_NO_GIRL for
   none). */
uint8_t arcade_ui_pick_move(uint8_t cursor, int step, uint8_t taken);

/* The bet after one push up (+1) or down (-1): steps of a tenth of `max`
   rounded to 1,000, at least 1,000, kept within 0..max. */
uint32_t arcade_ui_bet_step(uint32_t bet, int direction, uint32_t max);

/* A rating's name, for painters and logs. */
const char *arcade_ui_stat_name(unsigned stat);

/* The best and worst rated stats (the first one on a tie). */
void arcade_ui_profile_extremes(const uint8_t rating[ARCADE_UI_STATS], unsigned *best, unsigned *worst);

/* Girl names in inventory order, for painters and logs. */
const char *arcade_ui_girl_name(uint8_t girl);

/* Writes `value` with thousands separators; returns the length. `out` holds
   at least 16 bytes. */
unsigned arcade_ui_format_number(char *out, uint32_t value);

#ifdef __cplusplus
}
#endif

#endif
