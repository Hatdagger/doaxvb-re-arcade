#ifndef DOAXBV_RECOMP_ARCADE_MODEL_H
#define DOAXBV_RECOMP_ARCADE_MODEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Arcade mode's rules, as plain data with no knowledge of the game.

   A coin buys a credit; a credit buys a run of ARCADE_ROUNDS Exhibition
   matches against CPU pairs whose attitudes and point goals rise round by
   round. A lost match offers a continue for a coin within a countdown. The
   prize money of each won match adds to the run's score. A run that ends,
   cleared or not, goes to name entry and the high score table.

   Each cleared round awards a swimsuit to the run's girl and partner; a run
   that clears every round shares its awarded suits with every girl. The
   arcade file keeps the awards, the high scores and the cabinet's counters,
   apart from any vacation save.

   The adapter that drives the game feeds this model events (coin, START,
   match over) and reads back what to set up next. Nothing here reads guest
   memory, so every rule is testable on its own. */

enum {
    /* The longest run (the extended one); arrays are sized for it. The
       operator picks a run of ARCADE_ROUNDS_SHORT, _REGULAR or ARCADE_ROUNDS. */
    ARCADE_ROUNDS = 8,
    ARCADE_ROUNDS_SHORT = 3,
    ARCADE_ROUNDS_REGULAR = 6,
    ARCADE_GIRLS = 8,
    /* Swimsuit item ids run 1..ARCADE_SUIT_END-1, as in the item table. */
    ARCADE_SUIT_END = 0x149,
    ARCADE_HIGH_SCORES = 10,
    ARCADE_NAME_LENGTH = 3,
    ARCADE_NO_GIRL = 0xFF,
    ARCADE_NO_SUIT = 0
};

/* Exhibition's CPU attitudes, the game's skill setting for a CPU player. */
typedef enum ArcadeAttitude {
    ARCADE_UNWILLING = 0,
    ARCADE_NORMAL = 1,
    ARCADE_CONFIDENT = 2,
    /* Leave the attitude to the game (the partner after round 1). */
    ARCADE_GAME_OWN = 3
} ArcadeAttitude;

typedef struct ArcadeRoundSetup {
    uint8_t points_to_win;
    uint8_t opponent[2]; /* ArcadeAttitude */
    uint8_t partner;     /* ArcadeAttitude */
} ArcadeRoundSetup;

typedef struct ArcadeConfig {
    uint8_t coins_per_credit; /* 1 or more */
    bool free_play;
    /* Attract without the game's attract movie and CPU demo, so no girls
       show until someone puts a coin in or presses START: for a public
       cabinet. On by default. */
    bool clean_attract;
    /* The game's CPU match demo in attract; it stays when clean_attract
       drops the movie. On by default. */
    bool attract_demo;
    uint8_t continue_seconds;
    uint8_t suits_per_round; /* 1 or 2 */
    /* Score lost from the run's total for each continue, in percent. */
    uint8_t continue_penalty_percent;
    /* Rounds in a run: 3 (short), 6 (regular, the default) or 8 (extended).
       Set with arcade_config_set_rounds, which also sets the ladder. */
    uint8_t rounds;
    /* Lengths the player may pick from after START: ARCADE_RUN_* bits.
       One bit (or none) shows no choice and plays `rounds`. */
    uint8_t runs_offered;
    ArcadeRoundSetup ladder[ARCADE_ROUNDS];
} ArcadeConfig;

enum { ARCADE_RUN_SHORT = 1, ARCADE_RUN_REGULAR = 2, ARCADE_RUN_EXTENDED = 4, ARCADE_RUN_ALL = 7 };

typedef enum ArcadeTimeOfDay { ARCADE_MORNING = 0, ARCADE_AFTERNOON = 1, ARCADE_EVENING = 2 } ArcadeTimeOfDay;

/* The default cabinet settings, including the difficulty ladder: mostly
   easy, longer matches towards the end, one Confident opponent at most and
   only in the last two rounds. */
void arcade_config_default(ArcadeConfig *config);
/* Run length and its ladder: 3 rounds 7/7/7, 6 rounds 7/7/7/7/11/11,
   8 rounds 7/7/7/9/9/11/11/15. Each starts with two Unwilling opponents
   and ends on Confident + Normal; never two Confident. Any other count
   gives the regular 6. */
void arcade_config_set_rounds(ArcadeConfig *config, uint8_t rounds);
/* Time of day of a 0-based round in a run of `rounds`: 3 rounds 1/1/1,
   6 rounds 2/2/2, 8 rounds 3/3/2 (morning/afternoon/evening). */
ArcadeTimeOfDay arcade_round_time_of_day(uint8_t rounds, uint8_t round);
/* The ARCADE_RUN_* bit of a length (3, 6 or 8), 0 for any other. */
uint8_t arcade_run_bit(uint8_t rounds);
/* The lengths offered (ARCADE_RUN_* bits; 0 offers none and plays the
   preselected `rounds`). Moves `rounds` onto an offered length if needed. */
void arcade_config_set_offered(ArcadeConfig *config, uint8_t runs_offered);
/* True when the player picks the run's length (two or more offered). */
bool arcade_config_offers_choice(const ArcadeConfig *config);
/* The next offered length from `rounds` in `step` (-1 or 1) order, short
   to extended, wrapping; `rounds` itself when nothing else is offered. */
uint8_t arcade_run_length_move(const ArcadeConfig *config, uint8_t rounds, int step);

typedef enum ArcadeBonus { ARCADE_BONUS_NONE = 0, ARCADE_BONUS_HOPPING, ARCADE_BONUS_CASINO } ArcadeBonus;
/* The bonus stage played after clearing 1-based round `cleared` of a run of
   `rounds`: short Hopping after 2; regular Hopping after 2, casino after
   4; extended Hopping after 4, casino after 6. */
ArcadeBonus arcade_bonus_after_round(uint8_t rounds, uint8_t cleared);

/* Hopping: two stages (two crossings of the pool). The bonus is the Nice
   Points earned, kept after a fall, plus ARCADE_HOPPING_CLEAR_POINTS when
   both stages were cleared without one. */
enum { ARCADE_HOPPING_STAGES = 2, ARCADE_HOPPING_CLEAR_POINTS = 50000 };
uint32_t arcade_hopping_bonus(uint32_t nice_points, bool fell);

/* Casino: the player stakes the whole score on one hand, or a third of it
   on each of three. The stake of each hand; 0 when nothing can be staked. */
uint32_t arcade_casino_stake(uint32_t score, uint8_t hands);
/* What a blackjack hand adds to the score. The table starts the hand with
   the stake on the bet and the stake again in hand (room to double down);
   money_after is the money in hand once the hand is settled. Only winnings
   count: a push, a loss or a surrender adds 0 and never costs the score. */
uint32_t arcade_casino_winnings(uint32_t stake, uint32_t money_after);

/* ---- Coins and credits ---------------------------------------------- */

/* A coin switch closes for 30..100 ms; edges closer than this to the last
   counted coin are bounce, not a coin. */
enum { ARCADE_COIN_DEBOUNCE_MS = 25 };

typedef struct ArcadeCoins {
    uint32_t last_coin_ms;
    bool switch_closed;
    bool any_coin;
    uint8_t coins; /* towards the next credit */
    uint16_t credits;
    uint32_t total_coins; /* bookkeeping, kept in the arcade file */
} ArcadeCoins;

/* Feeds the coin switch's state at time `now_ms`; true when a coin was
   counted. */
bool arcade_coin_sample(ArcadeCoins *coins, const ArcadeConfig *config, bool closed, uint32_t now_ms);
bool arcade_has_credit(const ArcadeCoins *coins, const ArcadeConfig *config);
/* Spends one credit; false (and nothing spent) when there is none. */
bool arcade_spend_credit(ArcadeCoins *coins, const ArcadeConfig *config);

/* ---- Swimsuits --------------------------------------------------------- */

/* Which girls own which suits. A suit is owned by girl g when bit g of
   owned[suit] is set. wear[suit] is the item definition's mask of girls who
   can wear it; 0 for ids that are not swimsuits. */
typedef struct ArcadeWardrobe {
    uint8_t owned[ARCADE_SUIT_END];
} ArcadeWardrobe;

typedef struct ArcadeSuitCatalog {
    uint8_t wear[ARCADE_SUIT_END];
    uint32_t price[ARCADE_SUIT_END]; /* shop price (item record +8); 0 unknown */
} ArcadeSuitCatalog;

/* Shared suits at this price or more are the top tier. */
enum { ARCADE_TOP_PRICE = 500000 };

/* How a round's award is chosen by value. Shared suits go cheapest first
   (random among equal prices) from `floor` up, then below it; top-tier
   suits only when `top_now` (an Extended Stay's last round), or, with
   `top_after_rest`, once every other shared suit is owned (no Extended
   Stay offered). Exclusives come once a girl owns every other shared suit
   she can get. */
typedef struct ArcadeAwardRules {
    uint32_t floor;
    bool top_now;
    bool top_after_rest;
} ArcadeAwardRules;

/* The rules for one award of a run: the floor by length (Weekend Trip 0,
   Normal Vacation 50,000, Extended Stay 200,000) and the top tier as
   above. `first` is false for a second suit in the same round. */
ArcadeAwardRules arcade_award_rules(uint8_t rounds, uint8_t round, uint8_t runs_offered, bool first);

/* What one cleared round awards: one shared suit for both girls, or each
   girl one of her own exclusive suits once shared ones have run out. */
typedef struct ArcadeAward {
    uint16_t shared;       /* ARCADE_NO_SUIT when none */
    uint16_t exclusive[2]; /* for the girl, then the partner */
} ArcadeAward;

/* Picks and grants the award for a cleared round to `girl` and `partner`.
   `random` picks among equal candidates. A shared suit (wearable by every
   girl) that neither owns comes first, then one that only one of them
   lacks; once neither lacks any shared suit, each girl gets one of the suits
   only she can wear. Returns false when there was nothing left to give. */
bool arcade_award_round(ArcadeWardrobe *wardrobe, const ArcadeSuitCatalog *catalog, uint8_t girl,
                        uint8_t partner, uint32_t random, ArcadeAward *award);
/* As arcade_award_round, by value under `rules` (arcade_award_round uses
   floor 0, no top tier until the rest are owned). */
bool arcade_award_round_by_value(ArcadeWardrobe *wardrobe, const ArcadeSuitCatalog *catalog, uint8_t girl,
                                 uint8_t partner, uint32_t random, const ArcadeAwardRules *rules,
                                 ArcadeAward *award);
/* A cleared run gives each shared suit it awarded to every girl. */
void arcade_share_suits(ArcadeWardrobe *wardrobe, const ArcadeSuitCatalog *catalog, const uint16_t *suits,
                        size_t count);
unsigned arcade_owned_count(const ArcadeWardrobe *wardrobe, uint8_t girl);

/* ---- High scores ------------------------------------------------------- */

typedef struct ArcadeHighScore {
    char name[ARCADE_NAME_LENGTH + 1];
    uint8_t girl;
    uint8_t partner;
    uint8_t rounds_cleared;
    uint32_t score;
    uint8_t rounds_total; /* the run's length (3, 6 or 8) */
} ArcadeHighScore;

typedef struct ArcadeHighScores {
    ArcadeHighScore entry[ARCADE_HIGH_SCORES];
    uint8_t count;
} ArcadeHighScores;

/* The rank (0 = first) a score would take, or -1 when it would not make the
   table. Ties rank below the scores already there, and a score of 0 never
   makes it. */
int arcade_high_score_rank(const ArcadeHighScores *table, uint32_t score);
/* Inserts the entry at its rank; returns that rank or -1. */
int arcade_high_score_insert(ArcadeHighScores *table, const ArcadeHighScore *entry);

/* ---- Name entry -------------------------------------------------------- */

/* Three letters chosen with the stick: up and down cycle the letter, A
   moves on, B goes back. The letters are A..Z, then a space. */
typedef struct ArcadeNameEntry {
    char name[ARCADE_NAME_LENGTH + 1];
    uint8_t cursor;
    bool done;
} ArcadeNameEntry;

typedef enum ArcadeNameInput {
    ARCADE_NAME_UP,
    ARCADE_NAME_DOWN,
    ARCADE_NAME_CONFIRM,
    ARCADE_NAME_BACK
} ArcadeNameInput;

void arcade_name_begin(ArcadeNameEntry *entry);
void arcade_name_input(ArcadeNameEntry *entry, ArcadeNameInput input);

/* ---- A run --------------------------------------------------------------- */

typedef enum ArcadeState {
    ARCADE_ATTRACT = 0, /* no run: attract screens, INSERT COIN */
    ARCADE_SELECT,      /* the player picks girl, swimsuit and partner */
    ARCADE_MATCH,       /* a round is being played */
    ARCADE_CONTINUE,    /* lost: CONTINUE? countdown */
    ARCADE_ENDING,      /* cleared: the ending movie */
    ARCADE_NAME_ENTRY,  /* the run is over */
    ARCADE_STATE_COUNT
} ArcadeState;

typedef struct ArcadeRun {
    ArcadeState state;
    uint8_t girl;
    uint8_t partner;
    uint8_t round; /* 0-based round being played or to be retried */
    uint8_t rounds; /* the run's length, fixed when it starts */
    uint8_t continues;
    uint32_t score;
    uint32_t continue_frames_left;
    /* Shared suits awarded this run, shared with every girl on a full
       clear. */
    uint16_t awarded[ARCADE_ROUNDS * 2];
    uint8_t awarded_count;
    /* Suits this run unlocked first (nobody owned them before), signed with
       the run's initials at name entry. */
    uint16_t firsts[ARCADE_ROUNDS * 2 * 3];
    uint8_t firsts_count;
    ArcadeNameEntry name;
} ArcadeRun;

void arcade_run_reset(ArcadeRun *run);
/* START with a credit from the attract screens: spends it and moves to
   team select. */
bool arcade_run_start(ArcadeRun *run, ArcadeCoins *coins, const ArcadeConfig *config);
/* Team select confirmed: the run's girl and partner. */
void arcade_run_team(ArcadeRun *run, uint8_t girl, uint8_t partner);
/* The player's pick during team select (before the team): sets the run's
   length and the ladder. False when that length is not offered. */
bool arcade_run_choose_length(ArcadeRun *run, ArcadeConfig *config, uint8_t rounds);
/* The setup of the round about to be played. */
const ArcadeRoundSetup *arcade_run_round(const ArcadeRun *run, const ArcadeConfig *config);

/* The run's opponents, one pair a round, drawn once the team is picked:
   never the player or partner, never the same pair twice, never a girl
   from the previous round's pair, and no girl more than three times. Same
   seed, same schedule. Returns false only if the girls are not distinct. */
bool arcade_opponent_schedule(uint8_t girl, uint8_t partner, uint32_t seed, uint8_t out[ARCADE_ROUNDS][2]);

typedef struct ArcadeMatchResult {
    bool won;
    uint32_t prize; /* the match's prize money; the run's score */
} ArcadeMatchResult;

/* A match is over. A win adds the prize, awards suits and moves to the next
   round, or to the ending after the last; a loss opens the continue
   countdown, `fps` frames a second. */
void arcade_run_match_over(ArcadeRun *run, const ArcadeConfig *config, const ArcadeMatchResult *result,
                           ArcadeWardrobe *wardrobe, const ArcadeSuitCatalog *catalog, uint32_t random,
                           unsigned fps);
/* One frame of the continue countdown. START with a credit retries the
   round; the countdown running out goes to name entry. */
void arcade_run_continue_frame(ArcadeRun *run, ArcadeCoins *coins, const ArcadeConfig *config, bool start);
/* The ending movie has finished: share the run's suits and go to name
   entry. */
void arcade_run_ending_done(ArcadeRun *run, ArcadeWardrobe *wardrobe, const ArcadeSuitCatalog *catalog);
/* Name entry is offered when the run ranks or unlocked a suit first. */
bool arcade_run_wants_name(const ArcadeRun *run, const ArcadeHighScores *table);
/* Before arcade_run_finish: writes the run's initials to each suit it
   unlocked first, unless one is already signed. */
void arcade_run_sign_unlocks(const ArcadeRun *run, char unlocked_by[][ARCADE_NAME_LENGTH]);
/* Rounds cleared so far. */
uint8_t arcade_run_cleared(const ArcadeRun *run);
/* Name entry finished: the entry is stored if it ranks, and the run ends.
   Returns the rank taken, or -1. */
int arcade_run_finish(ArcadeRun *run, ArcadeHighScores *table);

/* ---- Second player ----------------------------------------------------- */

/* What a second player chooses when they join a running run. */
typedef enum ArcadeJoin {
    ARCADE_JOIN_TAKE_PARTNER, /* co-op: controls the run's partner */
    ARCADE_JOIN_NEW_PARTNER,  /* co-op: picks a girl to replace the partner */
    ARCADE_JOIN_VERSUS,       /* the next match is player against player */
    ARCADE_JOIN_SOLO          /* linked cabs: their own run on their own screen */
} ArcadeJoin;

/* A versus challenge: who won, and what happens to the run. */
typedef enum ArcadeVersusOutcome {
    ARCADE_VS_OWNER_CONTINUES, /* the run's owner won: their run goes on */
    ARCADE_VS_REMATCH_OFFERED, /* the challenger won: the owner may rematch */
    ARCADE_VS_REMATCH,         /* the owner took the rematch: play again */
    ARCADE_VS_HANDOVER         /* the owner's run ends; the challenger starts at round 1 */
} ArcadeVersusOutcome;

typedef struct ArcadeVersus {
    bool rematch_used;
} ArcadeVersus;

/* A versus match is over. The owner losing gets one rematch offer; losing
   the rematch too hands the run over. */
ArcadeVersusOutcome arcade_versus_match_over(ArcadeVersus *versus, bool owner_won);
/* The owner's answer to a rematch offer: REMATCH when taken, HANDOVER when
   declined or the countdown ran out. */
ArcadeVersusOutcome arcade_versus_rematch_answer(ArcadeVersus *versus, bool taken);

/* ---- The arcade file ---------------------------------------------------- */

/* The operator menu's settings as the arcade file keeps them. */
typedef struct ArcadeSettings {
    bool saved; /* false: the file holds none, the defaults stand */
    uint8_t coins_per_credit;
    bool free_play;
    uint8_t continue_seconds;
    uint8_t suits_per_round;
    uint8_t rounds;
    uint8_t runs_offered;
    bool clean_attract;
    bool attract_demo;
} ArcadeSettings;

/* Copies the config's operator settings into `settings` (marked saved). */
void arcade_settings_store(ArcadeSettings *settings, const ArcadeConfig *config);
/* Applies saved settings to the config, values out of range left as they
   are; nothing when none were saved. */
void arcade_settings_apply(const ArcadeSettings *settings, ArcadeConfig *config);

typedef struct ArcadeProgress {
    ArcadeWardrobe wardrobe;
    ArcadeHighScores scores;
    uint32_t total_coins;
    uint32_t total_runs;
    uint32_t total_clears;
    /* Credits not played yet, and coins towards the next one: they survive
       a restart, as on a cabinet. */
    uint16_t credits;
    uint8_t coins;
    /* Who unlocked each suit first: three initials, all 0 for none. */
    char unlocked_by[ARCADE_SUIT_END][ARCADE_NAME_LENGTH];
    /* The operator menu's settings (version 4). */
    ArcadeSettings settings;
} ArcadeProgress;

/* Bytes the serialized form takes. */
size_t arcade_progress_size(void);
/* Writes the progress into `out` (arcade_progress_size() bytes). */
void arcade_progress_write(const ArcadeProgress *progress, uint8_t *out);
/* Reads progress back (this version or an older one, missing parts empty);
   false (and `progress` emptied) when the bytes are not a valid arcade file. */
bool arcade_progress_read(ArcadeProgress *progress, const uint8_t *in, size_t size);

#ifdef __cplusplus
}
#endif

#endif
