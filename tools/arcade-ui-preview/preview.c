/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A stand-in for the game behind arcade mode's overlays, compiled to
   WebAssembly so the screens in recomp-runtime/arcade_ui.c can be seen and
   played in a browser without the game: it runs a whole arcade run with
   made-up match results and draws each frame with the same arcade_ui_draw()
   the runtime uses. The page (index.html) paints a sketch of the game scene
   that would be behind each screen and the canvas over it.

   Nothing here comes from the game: the suit catalogue and the starting
   high scores are invented. */
#include "arcade_model.h"
#include "arcade_ui.h"

#define EXPORT __attribute__((visibility("default")))

void *memset(void *destination, int value, size_t size)
{
    unsigned char *d = destination;
    while (size-- != 0u) *d++ = (unsigned char)value;
    return destination;
}

void *memcpy(void *destination, const void *source, size_t size)
{
    unsigned char *d = destination;
    const unsigned char *s = source;
    while (size-- != 0u) *d++ = *s++;
    return destination;
}

void *memmove(void *destination, const void *source, size_t size)
{
    unsigned char *d = destination;
    const unsigned char *s = source;
    if (d < s) {
        while (size-- != 0u) *d++ = *s++;
    } else {
        while (size-- != 0u) d[size] = s[size];
    }
    return destination;
}

int memcmp(const void *a, const void *b, size_t size)
{
    const unsigned char *x = a, *y = b;
    for (size_t i = 0u; i < size; ++i) {
        if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    }
    return 0;
}

char *strchr(const char *text, int c)
{
    for (;; ++text) {
        if (*text == (char)c) return (char *)text;
        if (*text == '\0') return NULL;
    }
}

/* Buttons the page sends each frame, as held. */
enum {
    PAD_UP = 1, PAD_DOWN = 2, PAD_LEFT = 4, PAD_RIGHT = 8,
    PAD_A = 16, PAD_B = 32, PAD_X = 64, PAD_Y = 128,
    PAD_START = 256, PAD_SELECT = 512, PAD_COIN = 1024,
};

/* The game scene behind each screen, for the page to sketch. */
enum {
    SCENE_NONE = 0, SCENE_ISLAND, SCENE_AIRPLANE, SCENE_COURT, SCENE_POOL, SCENE_CASINO, SCENE_BEACH, SCENE_MOVIE, SCENE_SHORE,
};

enum { FPS = 60, CONTINUE_SECONDS = 10, PICK_SECONDS = 20, NAME_SECONDS = 30, BET_SECONDS = 15 };

static RecompCanvas canvas;
static ArcadeUiView view;
static ArcadeConfig config;
static ArcadeCoins coins;
static ArcadeRun run;
static ArcadeProgress progress;
static ArcadeSuitCatalog catalog;
static uint32_t held, pressed, random_state = 0x1234567u, now_ms, select_frames;
static uint32_t timer; /* frames left on the current screen's clock */
static uint8_t attract_page;
static bool movie; /* the title page is over the attract movie */
static uint8_t lesson; /* the How to Play lesson the next pass shows */
static bool lesson_pass;
/* Swimsuits a jump straight to the credits pretends the run won. */
static uint8_t preview_suits;
/* The cleared run the credits show: the run itself resets at name entry. */
static ArcadeRun finale;
static int finale_rank = -1; /* this pass showed a lesson, not an unlock grid */
static bool forced_result, forced_win;

static uint32_t next_random(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}

static void go(ArcadeUiScreen screen, uint32_t seconds)
{
    movie = false;
    view.live = false;
    view.screen = screen;
    view.frame = 0u;
    timer = seconds * FPS;
    view.seconds_total = (uint8_t)seconds;
    view.seconds_left = (uint8_t)seconds;
}

static void seed_scores(void)
{
    static const struct { char name[4]; uint8_t girl, partner, rounds; uint32_t score; } seed[] = {
        {"KAS", 1, 5, 8, 1840000}, {"ZAC", 6, 7, 8, 1525000}, {"HLN", 2, 4, 7, 1210000},
        {"TNA", 0, 3, 6, 960000},  {"AYA", 4, 1, 5, 720000},  {"LEI", 3, 0, 4, 515000},
        {"HIT", 5, 2, 3, 330000}};
    for (unsigned i = 0u; i < sizeof seed / sizeof seed[0]; ++i) {
        ArcadeHighScore entry = {{0}, seed[i].girl, seed[i].partner, seed[i].rounds, seed[i].score, 8u};
        for (unsigned k = 0u; k < 4u; ++k) entry.name[k] = seed[i].name[k];
        arcade_high_score_insert(&progress.scores, &entry);
    }
}

/* Invented catalogue, about the size of the real one (each girl can wear
   around 300 suits): 280 every girl can wear, then 6 of each girl's own. */
static void seed_catalog(void)
{
    for (unsigned id = 1u; id <= 280u; ++id) catalog.wear[id] = 0xFFu;
    for (unsigned g = 0u; g < ARCADE_GIRLS; ++g) {
        for (unsigned k = 0u; k < 6u; ++k) catalog.wear[281u + g * 6u + k] = (uint8_t)(1u << g);
    }
    for (unsigned id = 1u; id < ARCADE_SUIT_END; ++id) {
        if (catalog.wear[id] != 0u && next_random() % 8u == 0u) {
            /* Pretend earlier players signed what they unlocked. */
            static const char *const who[] = {"KAS", "ZAC", "HLN", "TNA", "AYA", "LEI", "HIT"};
            const char *by = who[next_random() % (sizeof who / sizeof who[0])];
            progress.wardrobe.owned[id] = catalog.wear[id];
            for (unsigned k = 0u; k < ARCADE_NAME_LENGTH; ++k) progress.unlocked_by[id][k] = by[k];
        }
    }
}

EXPORT void preview_init(void)
{
    arcade_config_default(&config);
    config.continue_seconds = CONTINUE_SECONDS;
    arcade_run_reset(&run);
    seed_catalog();
    seed_scores();
    progress.total_coins = 412u;
    progress.total_runs = 377u;
    progress.total_clears = 21u;
    arcade_ui_view_init(&view);
    /* The cabinet boots to the rating card. */
    attract_page = 3u;
    go(ARCADE_UI_RATING, 0u);
}

/* Invented ratings, so the profile has something to show; the game's own
   figures replace them in the runtime. */
static const uint8_t invented_ratings[ARCADE_GIRLS][ARCADE_UI_STATS] = {
    {7, 9, 4, 5}, {6, 7, 7, 9}, {8, 6, 8, 6}, {6, 6, 9, 7},
    {5, 8, 6, 9}, {7, 8, 5, 6}, {9, 7, 5, 5}, {6, 9, 4, 8}};

/* Fills the parts of the view that mirror the model. */
static void sync_view(void)
{
    view.rounds = run.rounds != 0u ? run.rounds : config.rounds;
    view.runs_offered = config.runs_offered;
    if (view.cursor < ARCADE_GIRLS) {
        memcpy(view.rating, invented_ratings[view.cursor], sizeof view.rating);
        view.ratings_known = true;
    }
    view.credits = coins.credits;
    view.coins = coins.coins;
    view.coins_per_credit = config.coins_per_credit;
    view.free_play = config.free_play;
    view.score = run.score;
    view.suits_won = preview_suits != 0u ? preview_suits : run.awarded_count;
    view.continues = run.continues;
    view.round = run.round;
    view.girl = run.girl;
    view.partner = run.partner;
    view.scores = &progress.scores;
    view.wardrobe = &progress.wardrobe;
    view.unlocked_by = (const char (*)[ARCADE_NAME_LENGTH])progress.unlocked_by;
    view.catalog = &catalog;
    view.config = &config;
    view.total_coins = progress.total_coins;
    view.total_runs = progress.total_runs;
    view.total_clears = progress.total_clears;
    view.name = &run.name;
    view.points_to_win = arcade_run_round(&run, &config)->points_to_win;
    if (view.screen == ARCADE_UI_CREDITS) {
        view.score = finale.score;
        view.girl = finale.girl;
        view.partner = finale.partner;
        view.rounds = finale.rounds;
        view.suits_won = finale.awarded_count;
        view.continues = finale.continues;
    }
}

static bool press(uint32_t button)
{
    return (pressed & button) != 0u;
}

/* Ticks the screen's clock; true when it ran out. */
static bool clock_out(void)
{
    if (timer == 0u) return false;
    --timer;
    view.seconds_left = (uint8_t)((timer + FPS - 1u) / FPS);
    return timer == 0u;
}

static void start_round(void)
{
    view.opponent[0] = arcade_ui_pick_move((uint8_t)(next_random() % 8u), 1, 0xFFu);
    do {
        view.opponent[0] = (uint8_t)(next_random() % 8u);
    } while (view.opponent[0] == run.girl || view.opponent[0] == run.partner);
    do {
        view.opponent[1] = (uint8_t)(next_random() % 8u);
    } while (view.opponent[1] == run.girl || view.opponent[1] == run.partner || view.opponent[1] == view.opponent[0]);
    go(ARCADE_UI_ROUND_INTRO, 3u);
    view.seconds_total = 0u;
}

static void start_credits(void)
{
    go(ARCADE_UI_CREDITS, 0u);
    view.seconds_total = 0u;
}

static void end_run(void)
{
    view.rank = arcade_high_score_rank(&progress.scores, run.score);
    view.cleared = arcade_run_cleared(&run) >= (config.rounds != 0u ? config.rounds : ARCADE_ROUNDS);
    /* Name entry when the run ranks, or to sign a suit it unlocked first. */
    finale = run;
    finale_rank = -1;
    if (arcade_run_wants_name(&run, &progress.scores)) {
        arcade_name_begin(&run.name);
        go(ARCADE_UI_NAME_ENTRY, NAME_SECONDS);
    } else if (view.cleared) {
        arcade_run_reset(&run);
        start_credits();
    } else {
        go(ARCADE_UI_GAME_OVER, 5u);
        view.seconds_total = 0u;
    }
}

static void match_over(bool won)
{
    const uint32_t before = run.score;
    const uint8_t round = run.round;
    ArcadeMatchResult result = {won, 0u};
    if (won) {
        const uint32_t margin = 1u + next_random() % 6u;
        result.prize = margin >= 6u ? 150000u : (margin + 3u) * 10000u;
    }
    const uint8_t awarded = run.awarded_count;
    arcade_run_match_over(&run, &config, &result, &progress.wardrobe, &catalog, next_random(), FPS);
    if (!won) {
        go(ARCADE_UI_CONTINUE, CONTINUE_SECONDS);
        return;
    }
    view.prize = run.score - before;
    view.new_suit = run.awarded_count > awarded ? run.awarded[awarded] : ARCADE_NO_SUIT;
    go(ARCADE_UI_ROUND_CLEAR, 6u);
    view.seconds_total = 0u;
    view.round = round;
}

static uint8_t run_length(void)
{
    return run.rounds != 0u ? run.rounds : config.rounds != 0u ? config.rounds : ARCADE_ROUNDS;
}

/* The round after which a run of this length has `bonus`. */
static uint8_t bonus_round(ArcadeBonus bonus)
{
    for (uint8_t r = 1u; r <= run_length(); ++r) {
        if (arcade_bonus_after_round(run_length(), r) == bonus) return r;
    }
    return 1u;
}

/* After a round clear: a bonus stage where the run length has one, the
   ending after the last round. */
static void after_clear(void)
{
    if (run.state == ARCADE_ENDING) {
        /* Name entry first, then the credits under the ending song. */
        arcade_run_ending_done(&run, &progress.wardrobe, &catalog);
        ++progress.total_clears;
        end_run();
    } else if (arcade_bonus_after_round(run_length(), run.round) == ARCADE_BONUS_HOPPING) {
        view.fell = next_random() % 3u == 0u;
        view.nice_points = 800u + next_random() % 30u * 100u;
        view.clear_points = view.fell ? 0u : 2500u + next_random() % 40u * 100u;
        run.score += view.nice_points + view.clear_points;
        go(ARCADE_UI_BONUS_HOPPING, 7u);
        view.seconds_total = 0u;
    } else if (arcade_bonus_after_round(run_length(), run.round) == ARCADE_BONUS_CASINO) {
        view.casino = (uint8_t)(next_random() % 2u);
        view.cursor = 0u;
        view.hands = 0u;
        view.hand = 0u;
        view.bonus_total = 0u;
        go(ARCADE_UI_BONUS_BET, BET_SECONDS);
    } else {
        start_round();
    }
}

/* Plays the next hand. Blackjack pays even money, roulette's red or black
   too; about 45%. The stake was fixed when the hands were chosen. */
static void play_hand(void)
{
    ++view.hand;
    view.payout = next_random() % 100u < 45u ? view.bet : 0u;
    view.bonus_total += view.payout;
    run.score += view.payout;
    go(ARCADE_UI_BONUS_PAYOUT, 4u);
    view.seconds_total = 0u;
}

/* The choice is made: the whole score on one hand, or a third on each of
   three. */
static void settle_bet(void)
{
    view.hands = view.cursor == 0u ? 1u : 3u;
    view.bet = run.score / view.hands;
    view.hand = 0u;
    view.bonus_total = 0u;
    play_hand();
}

/* The attract loop: a movie with nothing over it, then over the island
   fly-around the title, the high scores and one girl's unlock grid. */
enum { PREVIEW_MOVIE = 99, PREVIEW_DEMO = 98, MOVIE_FRAMES = 600 };

static void attract_next(void)
{
    /* As on the cabinet: each island pass is the title, the scores, then
       a lesson or an unlock grid in turn; the rating card over the beach
       in between. No movie and no girls until a coin goes in. */
    attract_page = (uint8_t)((attract_page + 1u) % 4u);
    if (attract_page == 3u) go(ARCADE_UI_RATING, 0u);
    if (attract_page == 0u) go(ARCADE_UI_TITLE, 0u);
    if (attract_page == 1u) go(ARCADE_UI_HIGH_SCORES, 0u);
    if (attract_page == 2u) {
        lesson_pass = !lesson_pass;
        if (lesson_pass) {
            go((ArcadeUiScreen)(ARCADE_UI_LESSON_SERVE + lesson), 0u);
            lesson = (uint8_t)((lesson + 1u) % ARCADE_UI_LESSONS);
        } else {
            go(ARCADE_UI_UNLOCKS, 0u);
            view.unlock_girl = (uint8_t)((view.unlock_girl + 1u) % ARCADE_GIRLS);
        }
    }
    view.highlight = -1;
}

/* The shortest length the operator offers: the trip pick starts there. */
static uint8_t shortest_offered(void)
{
    static const uint8_t lengths[3] = {ARCADE_ROUNDS_SHORT, ARCADE_ROUNDS_REGULAR, ARCADE_ROUNDS};
    for (unsigned i = 0u; i < 3u; ++i) {
        if ((config.runs_offered & arcade_run_bit(lengths[i])) != 0u) return lengths[i];
    }
    return config.rounds != 0u ? config.rounds : ARCADE_ROUNDS_REGULAR;
}

/* The team is picked: the trip's length when the operator offers a
   choice, then black while the game leaves the title for the court. */
static void begin_run(void)
{
    arcade_run_choose_length(&run, &config, view.cursor);
    arcade_run_team(&run, run.girl, run.partner);
    go(ARCADE_UI_TRANSITION, 1u);
    view.seconds_total = 0u;
}

static void step(void)
{
    switch (view.screen) {
    case ARCADE_UI_TITLE:
    case ARCADE_UI_HIGH_SCORES:
    case ARCADE_UI_UNLOCKS:
    case ARCADE_UI_LESSON_SERVE:
    case ARCADE_UI_LESSON_PASS:
    case ARCADE_UI_LESSON_SPIKE:
    case ARCADE_UI_LESSON_RULES:
    case ARCADE_UI_RATING:
        if (press(PAD_START) && arcade_run_start(&run, &coins, &config)) {
            ++progress.total_runs;
            preview_suits = 0u;
            view.girl = view.partner = ARCADE_NO_GIRL;
            view.cursor = 1u;
            go(ARCADE_UI_PICK_GIRL, PICK_SECONDS);
            break;
        }
        if ((held & PAD_SELECT) != 0u) {
            if (++select_frames == 90u) {
                view.cursor = 0u;
                go(ARCADE_UI_OPERATOR, 0u);
            }
        } else {
            select_frames = 0u;
        }
        if (view.live) {
            /* The CPU demo, as on the cabinet: the serve lesson for 6 s
               (after a point), then pass, spike and rules for 10 s each. */
            const unsigned n = arcade_ui_lesson_of(view.screen);
            if (view.frame >= (n == 0u ? 360u : 600u)) {
                go((ArcadeUiScreen)(ARCADE_UI_LESSON_SERVE + (n + 1u) % ARCADE_UI_LESSONS), 0u);
                view.live = true;
            }
            break;
        }
        if (view.frame >= (view.screen == ARCADE_UI_UNLOCKS ? 720u
                : view.screen == ARCADE_UI_RATING ? 360u
                : arcade_ui_lesson_of(view.screen) < ARCADE_UI_LESSONS ? 840u
                : movie ? MOVIE_FRAMES : 480u)) {
            attract_next();
        }
        break;
    case ARCADE_UI_PICK_RUN:
        if (press(PAD_LEFT)) view.cursor = arcade_run_length_move(&config, view.cursor, -1);
        if (press(PAD_RIGHT)) view.cursor = arcade_run_length_move(&config, view.cursor, 1);
        if (press(PAD_B)) {
            view.cursor = run.partner;
            view.partner = ARCADE_NO_GIRL;
            go(ARCADE_UI_PICK_PARTNER, PICK_SECONDS);
        } else if (press(PAD_A) || press(PAD_START) || clock_out()) {
            begin_run();
        }
        break;
    case ARCADE_UI_PICK_GIRL:
    case ARCADE_UI_PICK_PARTNER: {
        const bool partner = view.screen == ARCADE_UI_PICK_PARTNER;
        const uint8_t taken = partner ? run.girl : ARCADE_NO_GIRL;
        if (press(PAD_LEFT)) view.cursor = arcade_ui_pick_move(view.cursor, -1, taken);
        if (press(PAD_RIGHT)) view.cursor = arcade_ui_pick_move(view.cursor, 1, taken);
        if (press(PAD_A) || press(PAD_START) || clock_out()) {
            if (!partner) {
                run.girl = view.cursor;
                view.cursor = arcade_ui_pick_move(view.cursor, 1, run.girl);
                go(ARCADE_UI_PICK_PARTNER, PICK_SECONDS);
            } else {
                run.partner = view.cursor;
                if (arcade_config_offers_choice(&config)) {
                    view.girl = run.girl;
                    view.partner = run.partner;
                    view.cursor = shortest_offered();
                    go(ARCADE_UI_PICK_RUN, PICK_SECONDS);
                } else {
                    view.cursor = config.rounds;
                    begin_run();
                }
            }
        }
        break;
    }
    case ARCADE_UI_TRANSITION:
        if (clock_out()) start_round();
        break;
    case ARCADE_UI_CREDITS:
        /* The preview lets A skip ahead 15 s; the cabinet plays it out. */
        if (press(PAD_A)) view.frame += 15u * 60u;
        if (view.frame >= arcade_ui_credits_frames()) {
            attract_page = 1u;
            go(ARCADE_UI_HIGH_SCORES, 0u);
            view.highlight = finale_rank;
        }
        break;
    case ARCADE_UI_ROUND_INTRO:
        if (view.frame >= 170u) {
            go(ARCADE_UI_MATCH, 6u);
            view.seconds_total = 0u;
        }
        break;
    case ARCADE_UI_MATCH:
        /* The real game plays the match; here A wins it, B loses it, and
           otherwise it ends by itself, won four times in five. */
        if (press(PAD_A)) match_over(true);
        else if (press(PAD_B)) match_over(false);
        else if (clock_out()) match_over(forced_result ? forced_win : next_random() % 5u != 0u);
        break;
    case ARCADE_UI_ROUND_CLEAR:
        if (clock_out() || (view.frame > 60u && press(PAD_A))) after_clear();
        break;
    case ARCADE_UI_CONTINUE:
        arcade_run_continue_frame(&run, &coins, &config, press(PAD_START));
        view.seconds_left = (uint8_t)((run.continue_frames_left + FPS - 1u) / FPS);
        view.seconds_total = config.continue_seconds;
        if (run.state == ARCADE_MATCH) start_round();
        else if (run.state == ARCADE_NAME_ENTRY) end_run();
        break;
    case ARCADE_UI_BONUS_HOPPING:
        if (clock_out() || (view.frame > 120u && press(PAD_A))) start_round();
        break;
    case ARCADE_UI_BONUS_BET:
        if (press(PAD_LEFT)) view.cursor = 0u;
        if (press(PAD_RIGHT)) view.cursor = 1u;
        if (press(PAD_A) || press(PAD_START) || clock_out()) settle_bet();
        break;
    case ARCADE_UI_BONUS_PAYOUT:
        if (clock_out() || (view.frame > 90u && press(PAD_A))) {
            if (view.hand < view.hands) play_hand();
            else start_round();
        }
        break;
    case ARCADE_UI_NAME_ENTRY:
        if (press(PAD_UP)) arcade_name_input(&run.name, ARCADE_NAME_UP);
        if (press(PAD_DOWN)) arcade_name_input(&run.name, ARCADE_NAME_DOWN);
        if (press(PAD_A) || press(PAD_START)) arcade_name_input(&run.name, ARCADE_NAME_CONFIRM);
        if (press(PAD_B)) arcade_name_input(&run.name, ARCADE_NAME_BACK);
        if (clock_out()) run.name.done = true;
        if (run.name.done) {
            arcade_run_sign_unlocks(&run, progress.unlocked_by);
            const int rank = arcade_run_finish(&run, &progress.scores);
            if (view.cleared) {
                /* The winner has signed; the credits play on for whoever stays. */
                finale_rank = rank;
                start_credits();
            } else {
                attract_page = 1u;
                go(ARCADE_UI_HIGH_SCORES, 0u);
                view.highlight = rank;
            }
        }
        break;
    case ARCADE_UI_GAME_OVER:
        if (clock_out()) {
            arcade_run_finish(&run, &progress.scores);
            attract_page = 0u;
            go(ARCADE_UI_TITLE, 0u);
        }
        break;
    case ARCADE_UI_OPERATOR:
        if (press(PAD_UP)) view.cursor = (uint8_t)((view.cursor + ARCADE_UI_OP_ROWS - 1u) % ARCADE_UI_OP_ROWS);
        if (press(PAD_DOWN)) view.cursor = (uint8_t)((view.cursor + 1u) % ARCADE_UI_OP_ROWS);
        if (press(PAD_LEFT)) arcade_ui_operator_change(&config, view.cursor, -1);
        if (press(PAD_RIGHT)) arcade_ui_operator_change(&config, view.cursor, 1);
        if (press(PAD_START) || press(PAD_A)) {
            if (view.cursor == ARCADE_UI_OP_RESET_SCORES) progress.scores.count = 0u;
            if (view.cursor == ARCADE_UI_OP_RESET_UNLOCKS) memset(&progress.wardrobe, 0, sizeof progress.wardrobe);
            if (view.cursor == ARCADE_UI_OP_DONE) {
                select_frames = 0u;
                go(ARCADE_UI_TITLE, 0u);
            }
        }
        break;
    default:
        break;
    }
}

/* One frame at 60 a second with the buttons held now; returns the canvas. */
EXPORT RecompCanvas *preview_frame(uint32_t buttons)
{
    pressed = buttons & ~held;
    held = buttons;
    now_ms += 1000u / FPS;
    if (arcade_coin_sample(&coins, &config, (buttons & PAD_COIN) != 0u, now_ms)) ++progress.total_coins;
    sync_view();
    step();
    sync_view();
    ++view.frame;
    arcade_ui_draw(&view, &canvas);
    return &canvas;
}

/* Jumps straight to a screen with a plausible run behind it. */
EXPORT void preview_jump(uint32_t screen)
{
    if (run.girl >= ARCADE_GIRLS) {
        run.girl = 1u;
        run.partner = 5u;
    }
    if (run.score == 0u) run.score = 615000u;
    if (run.round == 0u) run.round = 4u;
    forced_result = false;
    switch (screen) {
    case ARCADE_UI_PICK_RUN:
        arcade_run_reset(&run);
        run.state = ARCADE_SELECT;
        run.girl = view.girl = 1u;
        run.partner = view.partner = 5u;
        view.cursor = shortest_offered();
        go(ARCADE_UI_PICK_RUN, PICK_SECONDS);
        break;
    case ARCADE_UI_PICK_GIRL: view.cursor = 1u; go(ARCADE_UI_PICK_GIRL, PICK_SECONDS); break;
    case ARCADE_UI_PICK_PARTNER: view.cursor = 5u; go(ARCADE_UI_PICK_PARTNER, PICK_SECONDS); break;
    case ARCADE_UI_ROUND_INTRO: case ARCADE_UI_MATCH: start_round(); break;
    case ARCADE_UI_ROUND_CLEAR: run.state = ARCADE_MATCH; match_over(true); break;
    case ARCADE_UI_CONTINUE: run.state = ARCADE_MATCH; match_over(false); break;
    case ARCADE_UI_BONUS_HOPPING: run.round = bonus_round(ARCADE_BONUS_HOPPING); run.state = ARCADE_MATCH; after_clear(); break;
    case ARCADE_UI_BONUS_BET: run.round = bonus_round(ARCADE_BONUS_CASINO); run.state = ARCADE_MATCH; after_clear(); break;
    case ARCADE_UI_NAME_ENTRY:
        run.state = ARCADE_NAME_ENTRY;
        run.score = progress.scores.count != 0u ? progress.scores.entry[0].score + 95000u : 615000u;
        run.round = config.rounds != 0u ? config.rounds : ARCADE_ROUNDS;
        end_run();
        view.cleared = true;
        break;
    case ARCADE_UI_OPERATOR: view.cursor = 0u; go(ARCADE_UI_OPERATOR, 0u); break;
    case ARCADE_UI_TRANSITION: go(ARCADE_UI_TRANSITION, 2u); view.seconds_total = 0u; break;
    case ARCADE_UI_CREDITS:
        finale = run;
        finale.round = finale.rounds = run_length();
        finale.awarded_count = run_length();
        finale.continues = 0u;
        if (finale.girl >= ARCADE_GIRLS) finale.girl = 1u;
        if (finale.partner >= ARCADE_GIRLS) finale.partner = 5u;
        finale_rank = -1;
        start_credits();
        break;
    case ARCADE_UI_RATING: attract_page = 3u; arcade_run_reset(&run); go(ARCADE_UI_RATING, 0u); break;
    case ARCADE_UI_LESSON_SERVE: case ARCADE_UI_LESSON_PASS: case ARCADE_UI_LESSON_SPIKE: case ARCADE_UI_LESSON_RULES:
        attract_page = 2u;
        lesson_pass = true;
        lesson = (uint8_t)((arcade_ui_lesson_of((ArcadeUiScreen)screen) + 1u) % ARCADE_UI_LESSONS);
        arcade_run_reset(&run);
        go((ArcadeUiScreen)screen, 0u);
        break;
    case PREVIEW_DEMO:
        arcade_run_reset(&run);
        go(ARCADE_UI_LESSON_SERVE, 0u);
        view.live = true;
        break;
    case ARCADE_UI_UNLOCKS: attract_page = 2u; lesson_pass = false; go(ARCADE_UI_UNLOCKS, 0u); break;
    case ARCADE_UI_HIGH_SCORES: attract_page = 1u; go(ARCADE_UI_HIGH_SCORES, 0u); view.highlight = -1; break;
    default: attract_page = 0u; arcade_run_reset(&run); go(ARCADE_UI_TITLE, 0u); break;
    }
}

EXPORT uint32_t preview_screen(void) { return view.live ? PREVIEW_DEMO : view.screen; }

EXPORT uint32_t preview_scene(void)
{
    if (movie && view.screen == ARCADE_UI_TITLE) return SCENE_MOVIE;
    if (view.live) return SCENE_COURT;
    switch (view.screen) {
    case ARCADE_UI_TITLE: case ARCADE_UI_HIGH_SCORES: case ARCADE_UI_UNLOCKS: return SCENE_ISLAND;
    case ARCADE_UI_RATING: return SCENE_SHORE;
    case ARCADE_UI_LESSON_SERVE: case ARCADE_UI_LESSON_PASS: case ARCADE_UI_LESSON_SPIKE: case ARCADE_UI_LESSON_RULES:
        return SCENE_ISLAND;
    case ARCADE_UI_PICK_GIRL: case ARCADE_UI_PICK_PARTNER: return SCENE_ISLAND;
    case ARCADE_UI_PICK_RUN: return SCENE_BEACH;
    case ARCADE_UI_TRANSITION: return SCENE_ISLAND;
    case ARCADE_UI_ROUND_INTRO: case ARCADE_UI_MATCH: case ARCADE_UI_ROUND_CLEAR: case ARCADE_UI_CONTINUE: return SCENE_COURT;
    case ARCADE_UI_BONUS_HOPPING: return SCENE_POOL;
    case ARCADE_UI_BONUS_BET: case ARCADE_UI_BONUS_PAYOUT: return SCENE_CASINO;
    case ARCADE_UI_NAME_ENTRY: case ARCADE_UI_GAME_OVER: case ARCADE_UI_CREDITS: return SCENE_SHORE;
    default: return SCENE_NONE;
    }
}

/* The canvas layout, for the page to read the items out of memory. */
EXPORT uint32_t canvas_count(void) { return canvas.count; }
EXPORT const RecompCanvasItem *canvas_items(void) { return canvas.item; }
EXPORT const char *canvas_text(void) { return canvas.text; }
EXPORT uint32_t canvas_item_size(void) { return sizeof(RecompCanvasItem); }
EXPORT uint8_t preview_girl(void) { return run.girl; }
