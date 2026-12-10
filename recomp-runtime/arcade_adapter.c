#include "arcade_adapter.h"

#include <stdlib.h>
#include <string.h>

static int arcade_setting = -1;

bool recomp_arcade_enabled(void)
{
    if (arcade_setting < 0) {
        const char *value = getenv("RECOMP_ARCADE");

        arcade_setting = value != NULL && strcmp(value, "1") == 0;
    }
    return arcade_setting != 0;
}

static int base_setting = -1;

bool recomp_arcade_vacation_base(void)
{
    if (base_setting < 0) {
        const char *value = getenv("RECOMP_ARCADE_BASE");

        base_setting = value == NULL || strcmp(value, "exhibition") != 0;
    }
    return base_setting != 0;
}

#ifdef RECOMP_FULL_PROGRAM
#include "arcade_model.h"
#include "arcade_ui.h"
#include "arcade_vacation.h"
#include "overlay_canvas.h"
#include "d3d_draw_adapter.h"
#include "free_camera_adapter.h"
#include "cri_service_adapter.h"
#include "dsound_service_adapter.h"
#include "input_host_win32.h"
#include "overlay_text.h"
#include "runtime.h"

#include <stdio.h>
#include <time.h>

/* Arcade mode drives Exhibition the way CPU Exhibition does
   (cpu_exhibition.c): it stores the requests the game stores for itself.

   - Title and attract: START reaches the game only with a credit. Once the
     menus open with a credit, the run starts. Arcade mode walks the menus
     itself, as MODEL VIEWER does (viewer_menu_adapter.c), with presses on
     port 0 and the player's input hidden: EXHIBITION on the main menu, One
     Player on Exhibition's setup screen. On character select the player
     picks their girl and swimsuit and their partner's; arcade mode then
     accepts what character select offers for the opponents.
   - When character select reaches the court step, the player's girl and
     swimsuit and their partner's are kept; the opponents and court are the
     round's, and the menu is ended as character select ends it. A retried
     round keeps its court and opponents.
   - In a match the round's points to win are written once setup has run,
     while the score is 0-0.
   - On the results the winner and scores are read and handed to the rules.
     A win answers the results with Character Select, which returns to the
     menus, where the next round is cast the same way. A loss holds the
     results under a CONTINUE countdown; a cleared run or one out of
     continues holds them for name entry, then answers Quit, which returns
     to the title.

   Guest addresses are for the verified USA executable; see
   docs/arcade-mode.md for how each was found. */
enum {
    SCENE = 0x005DECE0u,
    SCENE_MATCH = 0,
    SCENE_ATTRACT = 2,
    SCENE_MENU = 3,
    SCENE_TITLE = 4,
    /* The attract movie that alternates with the title. It plays through
       untouched; the boot logos are a movie loop before any scene and are
       skipped in game_scene.c's startup_movie when arcade mode is on. */
    SCENE_ATTRACT_MOVIE = 8,

    /* The title step (docs/title-idle.md): frames it has run, and the
       frames left before it is left, which START sets. The title fades out
       from frame 1740 and leaves at 1800; while the player picks the
       counter is held below that so the island keeps turning. */
    STEP_FRAMES = 0x004D994Cu,
    STEP_LEAVING = 0x004D994Au,
    TITLE_HOLD_FRAMES = 1500,

    MENU_SCREEN = 0x009D9D80u,
    MENU_SCREEN_MAIN = 0,
    MENU_SCREEN_EXHIBITION_SETUP = 2,
    MENU_SCREEN_CHARACTER_SELECT = 4,
    /* The main menu's list widget (list 0, docs/ui-log.md): its cursor word;
       item 1 is EXHIBITION. */
    MAIN_MENU_CURSOR = 0x005C581Au,
    MAIN_MENU_EXHIBITION = 1,
    /* Exhibition setup's cursor, a byte in its data block; 0 is One Player. */
    SETUP_CURSOR = 0x009D9F6Du,
    AUTO_PRESS_POLLS = 12,
    MENU_LEAVE_FOR_SCREEN = 0x000F2C10u,
    MENU_EXIT = 0x009D9D9Cu,
    MENU_EXIT_START = 0x20,
    MENU_PHASE = 0x009D9DA0u,
    MENU_PHASE_RUNNING = 1,
    MENU_CALLBACK = 0x009D9DB4u,
    MENU_CALLBACK_MAIN = 0x000F3540u,
    MENU_MODE = 0x009D9E0Cu,
    MENU_MODE_EXHIBITION = 1,
    MENU_SETTLE_FRAMES = 60,

    /* Character select's data block: +2 the number of players whose picks
       are done, +8 its step, 4 once the court is being chosen. The player
       picks first, then their partner. */
    CHARACTER_SELECT = 0x009DAA48u,
    CHARACTER_SELECT_PICKS_DONE = 2,
    PLAYER_PICKS = 2,
    CHARACTER_SELECT_STEP = 8,
    CHARACTER_SELECT_STEP_COURT = 4,
    CHOICE = 0x009DAA68u,
    CHOICE_SIZE = 0xB8,
    CHOICE_GIRL = 1,
    CHOICE_SWIMSUIT = 4,
    /* The attitude character select asks for a CPU girl: Unwilling 0,
       Usual 1, Confident 2 (docs/arcade-mode.md). */
    CHOICE_ATTITUDE = 9,
    COURT_CHOICE = 0x009DADD9u,
    COURTS = 0x002A7A40u,
    COURT_SIZE = 6,
    COURT_COUNT = 10,
    COURT_LOADED = 0x004D92F0u,
    COURT_VIEW = 0x004D56E4u,

    SLOT_COUNT = 4,
    /* Who plays, as One Player's confirm (0xF9390) writes it: a byte per
       slot for a person, their port, the slot on each port, and a byte per
       team holding a person. See cpu_exhibition.c. */
    HUMAN = 0x005DECE4u,
    PORT = 0x005DECE8u,
    PORT_SLOT = 0x005DECF4u,
    TEAM_HUMAN = 0x004D9658u,
    TEAM_SIZE = 9,
    PLAYER = 0x004D6FF0u,
    PLAYER_SIZE = 0xBC,
    PLAYER_CPU = 0,
    PLAYER_PRESENT = 5,

    /* The match: points to win and the cap set by match setup (0x99580),
       each team's score, and a byte per team set when it wins
       (0x9A4D0, checked by 0x9B8B0). */
    MATCH_POINTS = 0x004D9504u,
    MATCH_CAP = 0x004D9505u,
    TEAM_SCORE = 0x004D94FEu,
    TEAM_WON = 0x004D94FCu,

    RESULTS_OPEN = 0x005D89ECu,
    RESULTS_WAIT = 0x005D89C4u,
    RESULTS_CHOICE = 0x005D8978u,
    RESULTS_CHARACTER_SELECT = 2,
    RESULTS_QUIT = 3,
    MATCH_OVER = 0x004D6FC8u,
    RESULTS_SHOW_FRAMES = 300,
    /* On the vacation base the game's own results scene plays out: A at
       10 s, the forced close at GAME_OVER_FRAMES still. */
    VAC_RESULTS_SHOW_FRAMES = 600,
    /* ROUND CLEAR over the map once the results are gone. */
    ROUND_CLEAR_MAP_FRAMES = 4 * 60,
    GAME_OVER_FRAMES = 15 * 60, /* post-match screens never wait longer than 15 s */
    RESULTS_HOLD = 600,

    ITEM_TABLE = 0x003003E8u,
    ITEM_SIZE = 28,
    ITEM_WEAR_MASK = 16,
    ITEM_PRICE = 8, /* u32, the shop price; gift-only suits read 1 */
    ITEM_TYPE_SWIMSUIT = 2,
    /* Exhibition's ownership table and per-girl counts, as in
       unlock_swimsuits.c. */
    GALLERY = 0x009DAE08u,
    GALLERY_COUNTS = 0x009DB3C8u,
    HAD = 1,
    IN_COLLECTION = 2,

    BUTTON_UP = 0x0001,
    BUTTON_DOWN = 0x0002,
    BUTTON_START = 0x0010,
    BUTTON_BACK = 0x0020,
    BUTTON_LEFT = 0x0004,
    BUTTON_RIGHT = 0x0008,
    /* A stick pushed past this counts as a d-pad direction in the picker. */
    STICK_PUSHED = 16000,
    ANALOG_A = 0,
    ANALOG_B = 1,
    ANALOG_X = 2,
    ANALOG_PRESSED = 0x80,
    PORTS = 4,
    FPS = 60,

    /* The vacation's win bonus (0x9BD60), used as the arcade score. */
    PRIZE_SHUTOUT = 150000,
    PRIZE_STEP = 10000,
    PRIZE_BASE_STEPS = 3
};

/* The vacation base (docs/arcade-mode.md, Vacation base), seen live on
   the USA executable. */
enum {
    SCENE_ISLAND = 1,
    MENU_SCREEN_SAVE_SELECT = 1,
    MAIN_MENU_ISLAND = 0, /* GO TO ZACK ISLAND */
    /* Save select: its step (3 while a vacation is chosen) and the
       vacation under the cursor, 0-2 (ui_log.c). */
    SAVE_SELECT_VACATION = 0x009DA12Du,
    SAVE_SELECT_STEP = 0x009DA130u,
    SAVE_SELECT_STEP_VACATIONS = 3,
    /* The list widgets (docs/ui-log.md): 0xD0 bytes each; +0x1A the cursor
       (u16), +0x5C the item count, +0x60 the item texts, +0x88 the phase. */
    LIST_BASE = 0x005C5800u,
    LIST_STRIDE = 0xD0,
    LIST_CURSOR = 0x1A,
    LIST_ITEMS = 0x5C,
    LIST_TEXTS = 0x60,
    LIST_PHASE = 0x88,
    LIST_OPEN = 2,
    LIST_COUNT = 4,
    LIST_SAVE_PROMPT = 2, /* under a chosen vacation: New Game on an empty one */
    LIST_PLACE_MENU = 0,  /* a place's own menu, such as the Casino's games */
    CASINO_BLACKJACK_ITEM = 1,
    /* The vacation's girl, a character id; a new vacation writes 0xFE
       here, then plays the opening and the airplane pick. Game-owned:
       void start_vacation(int girl) at 0xCA340 is what the pick calls with
       the picked girl's inventory index: it writes her character id and
       sets up the girl records and shop; with the time index past 255 the
       island then opens on the map, with no opening, pick or arrival talk.
       Seam: called through recomp_dispatch. */
    VACATION_GIRL = 0x009D9939u,
    VACATION_GIRL_NONE = 0xFE,
    VACATION_START = 0x000CA340u,
    /* (day - 1) * 4 + part of day, 255 for a new vacation, and its copy.
       Arcade runs stay on day 2, which has no scripted events (table
       0x2A8BC8). The game moves it on after each match; arcade mode puts it
       back before the map opens, so the night (and its talks) never comes. */
    TIME_INDEX = 0x009D9937u,
    TIME_INDEX_COPY = 0x009D9938u,
    /* The part of day the island's places draw (sky, the hotel for the
       pool at night), worked out from the time index when the game moves
       it on (0xCA708 at the end of a match) and copied here (0x2D640). */
    DRAWN_PART = 0x0041EFEBu,
    ARCADE_DAY = 2,
    PARTS_A_DAY = 4,
    /* The island's place as its scene reads it: 0xFF ends the visit and
       the scene's update (0xA4B30) goes on to the title. */
    PLACE_SHOWN = 0x004D72E3u,
    PLACE_SHOWN_ENDED = 0xFF,
    /* Girl records, 0xFE bytes each in inventory order: +0xEE where she is
       (a map location), +0xEF her partner (0xFE none), +0xF5 + girl how
       much she likes each girl. Volleyball's enter (0xCD5D0) takes the
       opponents from the pair at the map's location. */
    GIRL_RECORDS = 0x009D85DEu,
    GIRL_RECORD_SIZE = 0xFE,
    RECORD_LOCATION = 0xEE,
    RECORD_PARTNER = 0xEF,
    RECORD_AFFINITY = 0xF5,
    NO_PARTNER = 0xFE,
    PARTNER_AFFINITY = 70,
    MAP_LOCATION = 0x003AF875u,
    /* The message window (the talk box at the bottom): its state (0
       closed; 7 a line shown, waiting) and its mode (2 shown, 6 hidden, as
       its setup 0x8ED20 leaves it). Its update (0x8EF30) closes the window
       by itself once the mode is no longer 2. The map's line of the day
       opens it as the vacation starts; a jump to volleyball does not close
       it, and its box then stays drawn through the whole match. */
    MESSAGE_STATE = 0x005C5BA0u,
    MESSAGE_MODE = 0x005C6078u,
    MESSAGE_MODE_SHOWN = 2,
    MESSAGE_MODE_HIDDEN = 6,
    /* Hopping (place 16, task 0xA6080): its state (0 waiting for START,
       1 hopping, 7 the far side reached, 6 fell in), the running Nice
       Points, which the game zeroes when a crossing ends, and the done flag
       its place's update (0xDE510) waits for before going back to the pool. */
    HOP_STATE = 0x00B3C3C0u,
    HOP_STATE_WAITING = 0,
    HOP_STATE_PLAYING = 1,
    HOP_STATE_CLEARED = 7,
    HOP_POINTS = 0x005DEE20u,
    HOP_DONE = 0x002F5E58u,
    /* The Casino's table: money in hand, the bet, the game (2 blackjack),
       its phase (2 at the table, 1 for the frame a hand is settled, 0 off
       the table) and its step (0 betting, then the deal and the draws). */
    CASINO_MONEY = 0x0041F1D8u,
    CASINO_BET = 0x0041F1E8u,
    CASINO_GAME = 0x0041F1EEu,
    CASINO_GAME_BLACKJACK = 2,
    CASINO_PHASE = 0x0041F1F0u,
    CASINO_PHASE_SETTLED = 1,
    CASINO_PHASE_TABLE = 2,
    CASINO_STEP = 0x0041F1F1u,
    CASINO_STEP_BETTING = 0,

    MAP_SETTLE_FRAMES = 30,
    BONUS_SCREEN_FRAMES = 7 * 60,
    BONUS_SKIP_FRAMES = 2 * 60,
    BET_SECONDS = 10,
    PAYOUT_FRAMES = 4 * 60,
    STEP_LIMIT_FRAMES = 40 * 60,     /* a jump between places that never lands */
    CASINO_QUIT_FRAMES = 3 * 60,     /* B at the table before its phase is cleared */
    HOPPING_LIMIT_FRAMES = 150 * 60, /* two crossings take well under a minute */
    HAND_LIMIT_FRAMES = 120 * 60
};

static const uint32_t MENU_NONE = 0xFFFFFFFFu;

static uint8_t mem8(uint32_t address) { return *recomp_memory(address, 1u); }
static const char *girl_name(uint8_t girl);

/* ---- State ---------------------------------------------------------------- */

static bool ready, unsupported;
static ArcadeConfig config;
static ArcadeCoins coins;
static ArcadeRun run;
static ArcadeProgress progress;
static ArcadeSuitCatalog catalog;
static uint32_t frames, random_state;

/* The team kept from character select: slot, swimsuit of the girl and the
   partner. */
static uint8_t player_slot;
static uint16_t player_suit, partner_suit;

static bool match_asked;   /* the menu was asked to start a round */
static unsigned menu_frames;
static bool result_taken;  /* this match's result went to the rules */
static unsigned results_frames;
static uint32_t answer;    /* results choice to store once the wait ends */
static bool answered;      /* this match's results have been answered */
static uint32_t last_prize; /* what the last won match added to the score */
static uint16_t last_award; /* the suit it awarded, ARCADE_NO_SUIT for none */

/* The vacation base's progress through a run (see "Vacation base" below). */
typedef enum VacationStep {
    VAC_OFF,          /* no vacation: Exhibition, or between runs */
    VAC_MENUS,        /* main menu and save select, to a new vacation */
    VAC_STARTING,     /* the vacation is started: on to the map */
    VAC_TO_MATCH,     /* back on the map: cast the round, off to its beach */
    VAC_MATCH,        /* the round is played */
    VAC_RESULTS,      /* the round is over: the game's results, then ours */
    VAC_HOP_GO,       /* to the pool's Hopping game */
    VAC_HOP,          /* Hopping is played */
    VAC_HOP_SCORE,    /* its bonus, while the game returns to the map */
    VAC_BET,          /* casino bonus: one hand or three, while on the way */
    VAC_CASINO_GO,    /* to the blackjack table */
    VAC_TABLE,        /* a hand is played */
    VAC_PAYOUT,       /* what it paid */
    VAC_CASINO_LEAVE, /* away from the table, back to the map */
    VAC_LEAVE         /* the run is over: leave the island for the title */
} VacationStep;

static struct {
    VacationStep step;
    uint32_t frames;      /* in this step */
    uint32_t map_frames;  /* on the idle map */
    bool armed;           /* the match has started: both won flags seen clear */
    bool forced;          /* the results were told to close */
    bool left;            /* the island was told to end */
    uint8_t bonus_played; /* rounds cleared when the last bonus stage was played */
    /* Hopping */
    bool hop_ready, hop_started, hop_fell;
    uint8_t hop_last, hop_stages;
    uint32_t hop_stage_points, hop_points;
    /* Casino */
    uint8_t bet_cursor, hands, hand;
    bool dealt, settled;
    uint32_t stake, payout, bonus_total, money_settled;
} vac;

static void vac_go(VacationStep step)
{
    vac.step = step;
    vac.frames = 0u;
}

/* Closes a talk left open behind TRANSITION (the map's line of the day),
   as its own update does when the mode leaves "shown": the box never
   reaches the court. Seam: the message window's state and mode. */
static void close_message_window(void)
{
    if (*recomp_memory_u32(MESSAGE_MODE) != MESSAGE_MODE_SHOWN) return;
    *recomp_memory_u32(MESSAGE_STATE) = 0u;
    *recomp_memory_u32(MESSAGE_MODE) = MESSAGE_MODE_HIDDEN;
    fprintf(stderr, "[arcade] talk box closed before the match\n");
}

/* ---- Input ---------------------------------------------------------------- */

typedef enum Hide { HIDE_NONE, HIDE_START, HIDE_ALL, HIDE_ALL_BUT_START } Hide;

static RecompInputSampleSource inner;
static Hide hide;
static uint16_t raw_buttons[PORTS], last_buttons[PORTS];
static bool raw_a[PORTS], raw_b[PORTS], last_a[PORTS], last_b[PORTS];

/* What arcade mode presses itself on port 0, once every AUTO_PRESS_POLLS
   polls so each press is seen as a new one. */
static uint16_t auto_buttons;
static bool auto_b;
static bool auto_a;
static bool auto_x;
static unsigned auto_polls;

void recomp_arcade_set_source(RecompInputSampleSource source)
{
    inner = source;
}

bool recomp_arcade_sample(uint32_t port, RecompInputGamepad *gamepad)
{
    const bool present = inner != NULL && inner(port, gamepad);

    if (port >= PORTS) {
        return present;
    }
    if (!present) {
        raw_buttons[port] = 0;
        raw_a[port] = raw_b[port] = false;
        return false;
    }
    raw_buttons[port] = gamepad->buttons;
    if (gamepad->thumb_lx <= -STICK_PUSHED) raw_buttons[port] |= BUTTON_LEFT;
    if (gamepad->thumb_lx >= STICK_PUSHED) raw_buttons[port] |= BUTTON_RIGHT;
    if (gamepad->thumb_ly >= STICK_PUSHED) raw_buttons[port] |= BUTTON_UP;
    if (gamepad->thumb_ly <= -STICK_PUSHED) raw_buttons[port] |= BUTTON_DOWN;
    raw_a[port] = gamepad->analog_buttons[ANALOG_A] >= ANALOG_PRESSED;
    raw_b[port] = gamepad->analog_buttons[ANALOG_B] >= ANALOG_PRESSED;
    if (hide == HIDE_ALL) {
        const RecompInputGamepad idle = {0};

        *gamepad = idle;
    } else if (hide == HIDE_START) {
        gamepad->buttons &= (uint16_t)~(BUTTON_START | BUTTON_BACK);
    } else if (hide == HIDE_ALL_BUT_START) {
        const uint16_t start = gamepad->buttons & BUTTON_START;
        const RecompInputGamepad idle = {0};

        *gamepad = idle;
        gamepad->buttons = start;
    }
    if (port == 0u) {
        if (auto_buttons == 0u && !auto_a && !auto_b && !auto_x) {
            auto_polls = 0;
        } else if (++auto_polls % AUTO_PRESS_POLLS == 0u) {
            gamepad->buttons |= auto_buttons;
            if (auto_a) gamepad->analog_buttons[ANALOG_A] = 0xFFu;
            if (auto_b) gamepad->analog_buttons[ANALOG_B] = 0xFFu;
            if (auto_x) gamepad->analog_buttons[ANALOG_X] = 0xFFu;
        }
    }
    return true;
}

/* Buttons newly pressed on any port since the last frame. */
static uint16_t pressed_buttons;
static bool pressed_a, pressed_b;

static void read_edges(void)
{
    pressed_buttons = 0;
    pressed_a = pressed_b = false;
    for (unsigned port = 0; port < PORTS; ++port) {
        pressed_buttons |= (uint16_t)(raw_buttons[port] & ~last_buttons[port]);
        pressed_a |= raw_a[port] && !last_a[port];
        pressed_b |= raw_b[port] && !last_b[port];
        last_buttons[port] = raw_buttons[port];
        last_a[port] = raw_a[port];
        last_b[port] = raw_b[port];
    }
}

/* ---- The arcade file ------------------------------------------------------ */

static const char *file_path(void)
{
    const char *value = getenv("RECOMP_ARCADE_FILE");

    return value != NULL && value[0] != '\0' ? value : "private/arcade.dat";
}

static void load_progress(void)
{
    const size_t size = arcade_progress_size();
    uint8_t *bytes = malloc(size + 1u);
    FILE *file = fopen(file_path(), "rb");
    size_t got = 0;

    memset(&progress, 0, sizeof progress);
    if (file != NULL && bytes != NULL) {
        got = fread(bytes, 1u, size + 1u, file);
        if (!arcade_progress_read(&progress, bytes, got)) {
            fprintf(stderr, "[arcade] %s is not a valid arcade file; starting fresh\n", file_path());
        }
    }
    if (file != NULL) fclose(file);
    free(bytes);
    coins.total_coins = progress.total_coins;
    coins.credits = progress.credits;
    coins.coins = progress.coins;
}

static void save_progress(void)
{
    const size_t size = arcade_progress_size();
    uint8_t *bytes = malloc(size);
    char temporary[512];
    FILE *file;

    if (bytes == NULL) return;
    progress.total_coins = coins.total_coins;
    progress.credits = coins.credits;
    progress.coins = coins.coins;
    arcade_progress_write(&progress, bytes);
    snprintf(temporary, sizeof temporary, "%s.tmp", file_path());
    file = fopen(temporary, "wb");
    if (file != NULL) {
        const bool written = fwrite(bytes, 1u, size, file) == size;

        if (fclose(file) == 0 && written) {
            remove(file_path());
            if (rename(temporary, file_path()) != 0) {
                fprintf(stderr, "[arcade] could not save %s\n", file_path());
            }
        }
    } else {
        fprintf(stderr, "[arcade] could not write %s\n", temporary);
    }
    free(bytes);
}

/* ---- Setup ---------------------------------------------------------------- */

static uint32_t random_next(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}

/* Reads each swimsuit's wear mask; false, leaving arcade mode off, when
   the image does not look as expected. */
static bool prepare(void)
{
    if (ready || unsupported) {
        return ready;
    }
    for (uint16_t id = 1u; id < ARCADE_SUIT_END; ++id) {
        const uint32_t item = *recomp_memory_u32(ITEM_TABLE + id * 4u);
        const uint8_t *source = item != 0u ? recomp_memory(item, ITEM_SIZE) : NULL;
        uint16_t mask;

        if (source == NULL || source[0] != ITEM_TYPE_SWIMSUIT || source[1] != 0u) {
            fprintf(stderr, "[arcade] item %u is not a swimsuit; arcade mode disabled\n", id);
            unsupported = true;
            return false;
        }
        memcpy(&mask, source + ITEM_WEAR_MASK, sizeof mask);
        catalog.wear[id] = (uint8_t)mask;
        memcpy(&catalog.price[id], source + ITEM_PRICE, sizeof catalog.price[id]);
    }
    arcade_config_default(&config);
    arcade_run_reset(&run);
    load_progress();
    arcade_settings_apply(&progress.settings, &config);
    if (!progress.settings.saved) {
        /* Until the operator menu (F2) saves settings, these set them. */
        /* Free play. */
        const char *free_play = getenv("RECOMP_ARCADE_FREE_PLAY");
        if (free_play != NULL && strcmp(free_play, "1") == 0) config.free_play = true;
        /* Run length: 3, 6 (default) or 8. */
        const char *rounds = getenv("RECOMP_ARCADE_ROUNDS");

        if (rounds != NULL && rounds[0] != '\0') arcade_config_set_rounds(&config, (uint8_t)atoi(rounds));
        /* Lengths the player may pick from, e.g. "3,6,8" (the default) or
           "6"; one length (or "none") shows no choice and plays the above. */
        const char *runs = getenv("RECOMP_ARCADE_RUNS");
        if (runs != NULL && runs[0] != '\0') {
            uint8_t mask = 0u;

            for (const char *at = runs; *at != '\0'; ++at) {
                if (*at >= '0' && *at <= '9') mask |= arcade_run_bit((uint8_t)atoi(at));
                while (at[1] >= '0' && at[1] <= '9') ++at;
            }
            arcade_config_set_offered(&config, mask);
        }
    }
    random_state = (uint32_t)time(NULL) | 1u;
    ready = true;
    return true;
}

/* Exhibition offers each girl what the arcade file says she owns, on top
   of what the saves give her. */
static void merge_wardrobe(void)
{
    uint16_t counts[ARCADE_GIRLS] = {0};

    for (uint16_t id = 1u; id < ARCADE_SUIT_END; ++id) {
        uint16_t *word = recomp_memory_u16(GALLERY + id * 2u);

        for (unsigned girl = 0; girl < ARCADE_GIRLS; ++girl) {
            if ((progress.wardrobe.owned[id] >> girl) & 1u) {
                *word |= (uint16_t)((HAD | IN_COLLECTION) << (girl * 2u));
            }
            counts[girl] += (*word >> (girl * 2u)) & HAD;
        }
    }
    memcpy(recomp_memory(GALLERY_COUNTS, sizeof counts), counts, sizeof counts);
}

/* ---- Rounds ----------------------------------------------------------------- */

/* A swimsuit the girl can wear, chosen evenly. */
static uint16_t random_swimsuit(unsigned girl)
{
    uint16_t wearable[ARCADE_SUIT_END];
    unsigned count = 0;

    for (uint16_t id = 1u; id < ARCADE_SUIT_END; ++id) {
        if ((catalog.wear[id] >> girl) & 1u) {
            wearable[count++] = id;
        }
    }
    return count != 0u ? wearable[random_next() % count] : 1u;
}

static void set_choice(unsigned slot, uint8_t girl, uint16_t suit)
{
    uint8_t *choice = recomp_memory(CHOICE + slot * CHOICE_SIZE, CHOICE_SIZE);
    uint8_t *player = recomp_memory(PLAYER + slot * PLAYER_SIZE, PLAYER_SIZE);

    choice[CHOICE_GIRL] = girl;
    memcpy(choice + CHOICE_SWIMSUIT, &suit, sizeof suit);
    player[PLAYER_PRESENT] = 1u;
    player[PLAYER_CPU] = mem8(HUMAN + slot) == 0u;
}

/* The round's court and opponents, kept so a continue replays the same
   match. */
static struct {
    bool valid;
    uint8_t round;
    uint8_t court;
    uint8_t girl[2];
    uint16_t suit[2];
} cast;

/* A new court and two new opponents in random swimsuits for the round. */
/* The run's opponents, drawn once the team is picked
   (arcade_opponent_schedule): no pair twice, nobody from the round before. */
static uint8_t schedule[ARCADE_ROUNDS][2];
static bool schedule_valid;

static void draw_schedule(void)
{
    schedule_valid = arcade_opponent_schedule(run.girl, run.partner, random_next(), schedule);
}

/* Courts by time of day (table 0x2A7A40, see docs/arcade-mode.md), the
   time following the run's length (arcade_round_time_of_day). No jungle in
   the evening; Bass Island (9) only exists in the afternoon. Never the same
   court twice in a row. */
static uint8_t court_for_round(uint8_t round, uint8_t last_court)
{
    static const uint8_t morning[] = {0u, 3u, 6u};
    static const uint8_t afternoon[] = {1u, 4u, 7u, 9u};
    static const uint8_t evening[] = {2u, 5u};
    const ArcadeTimeOfDay time = arcade_round_time_of_day(run.rounds, round);
    const uint8_t *courts = time == ARCADE_MORNING ? morning : time == ARCADE_AFTERNOON ? afternoon : evening;
    const unsigned count = time == ARCADE_MORNING ? 3u : time == ARCADE_AFTERNOON ? 4u : 2u;
    uint8_t court;

    do {
        court = courts[random_next() % count];
    } while (court == last_court);
    return court;
}

static void draw_cast(void)
{
    uint8_t taken = (uint8_t)((1u << run.girl) | (1u << run.partner));
    const uint8_t last_court = cast.valid ? cast.court : 0xFFu;

    cast.valid = true;
    cast.round = run.round;
    cast.court = court_for_round(run.round, last_court);
    for (unsigned n = 0; n < 2; ++n) {
        uint8_t girl;

        if (schedule_valid && run.round < ARCADE_ROUNDS) {
            girl = schedule[run.round][n];
        } else {
            do {
                girl = (uint8_t)(random_next() % ARCADE_GIRLS);
            } while ((taken >> girl) & 1u);
        }
        taken |= (uint8_t)(1u << girl);
        cast.girl[n] = girl;
        cast.suit[n] = random_swimsuit(girl);
    }
}

/* The player's team as picked, and the round's opponents and court: new
   ones for a new round, the same ones for a retry. */
static void cast_round(void)
{
    const unsigned partner_slot = player_slot ^ 2u;
    const unsigned opponent = (player_slot & 1u) ^ 1u;
    const ArcadeRoundSetup *setup = arcade_run_round(&run, &config);

    if (!cast.valid || cast.round != run.round) {
        draw_cast();
    }
    set_choice(player_slot, run.girl, player_suit);
    set_choice(partner_slot, run.partner, partner_suit);
    for (unsigned n = 0; n < 2; ++n) {
        set_choice(opponent + n * 2u, cast.girl[n], cast.suit[n]);
        if (setup->opponent[n] <= ARCADE_CONFIDENT) {
            *recomp_memory(CHOICE + (opponent + n * 2u) * CHOICE_SIZE + CHOICE_ATTITUDE, 1u) = setup->opponent[n];
        }
    }
    *recomp_memory(COURT_CHOICE, 1u) = cast.court;
    *recomp_memory(COURT_LOADED + mem8(COURT_VIEW), 1u) = mem8(COURTS + cast.court * COURT_SIZE);
    fprintf(stderr, "[arcade] round %u: court %u, opponents %s (suit %u) and %s (suit %u)\n", run.round + 1u,
            cast.court, girl_name(cast.girl[0]), cast.suit[0], girl_name(cast.girl[1]), cast.suit[1]);
}

/* Ends the menu as a confirmed character select does; see
   cpu_exhibition.c. */
static bool leave_menu(void)
{
    const RecompRegisters registers = recomp_runtime.registers;
    RecompFpuContext fpu;
    bool called;

    recomp_fpu_context_save(&fpu);
    *recomp_memory_u32(MENU_MODE) = MENU_MODE_EXHIBITION;
    *recomp_memory_u32(MENU_EXIT) = MENU_EXIT_START;
    recomp_runtime.registers.esp -= 8u;
    *recomp_memory_u32(recomp_runtime.registers.esp) = 0u;
    *recomp_memory_u32(recomp_runtime.registers.esp + 4u) = MENU_NONE;
    called = recomp_dispatch(MENU_LEAVE_FOR_SCREEN);
    recomp_runtime.registers = registers;
    recomp_fpu_context_restore(&fpu);
    return called;
}

static bool menu_idle(void)
{
    return *recomp_memory_u32(MENU_CALLBACK) == MENU_CALLBACK_MAIN &&
           *recomp_memory_u32(MENU_PHASE) == MENU_PHASE_RUNNING &&
           *recomp_memory_u32(MENU_EXIT) == MENU_NONE;
}

static void start_round(void)
{
    result_taken = false;
    answered = false;
    answer = 0u;
    cast_round();
    if (!leave_menu()) {
        fprintf(stderr, "[arcade] could not leave the menu; arcade mode disabled\n");
        unsupported = true;
        ready = false;
        return;
    }
    match_asked = true;
    menu_frames = 0;
}

/* Character select is on its court step with the player's team picked. */
static void take_team(void)
{
    const uint8_t *choice;
    uint8_t partner;

    player_slot = 0;
    for (unsigned slot = 0; slot < SLOT_COUNT; ++slot) {
        if (mem8(HUMAN + slot) != 0u) {
            player_slot = (uint8_t)slot;
            break;
        }
    }
    choice = recomp_memory(CHOICE + player_slot * CHOICE_SIZE, CHOICE_SIZE);
    memcpy(&player_suit, choice + CHOICE_SWIMSUIT, sizeof player_suit);
    partner = mem8(CHOICE + (player_slot ^ 2u) * CHOICE_SIZE + CHOICE_GIRL);
    memcpy(&partner_suit, recomp_memory(CHOICE + (player_slot ^ 2u) * CHOICE_SIZE + CHOICE_SWIMSUIT, 2u),
           sizeof partner_suit);
    cast.valid = false;
    arcade_run_team(&run, choice[CHOICE_GIRL], partner);
    draw_schedule();
}

/* The round's points to win, written while the score is 0-0 so it lands
   after match setup has written the court's own. */
static void set_points(void)
{
    const ArcadeRoundSetup *setup = arcade_run_round(&run, &config);

    if (mem8(TEAM_SCORE) == 0u && mem8(TEAM_SCORE + 1u) == 0u) {
        *recomp_memory(MATCH_POINTS, 1u) = setup->points_to_win;
        *recomp_memory(MATCH_CAP, 1u) = (uint8_t)(setup->points_to_win + 3u);
    }
}

/* The vacation's win bonus for the winner's scores. */
static uint32_t prize(uint8_t winner, uint8_t loser)
{
    unsigned margin = (unsigned)(winner - loser);

    if (loser == 0u) {
        return PRIZE_SHUTOUT;
    }
    if (winner > mem8(MATCH_POINTS)) {
        margin = 1u; /* a deuce game */
    }
    return (margin + PRIZE_BASE_STEPS) * PRIZE_STEP;
}

static void take_result(void)
{
    const unsigned team = player_slot & 1u;
    const uint8_t ours = mem8(TEAM_SCORE + team), theirs = mem8(TEAM_SCORE + (team ^ 1u));
    ArcadeMatchResult result;

    result.won = mem8(TEAM_WON + team) != 0u;
    result.prize = result.won ? prize(ours, theirs) : 0u;
    const uint8_t awarded = run.awarded_count;
    arcade_run_match_over(&run, &config, &result, &progress.wardrobe, &catalog, random_next(), FPS);
    result_taken = true;
    results_frames = 0;
    last_prize = result.prize;
    last_award = run.awarded_count > awarded ? run.awarded[awarded] : ARCADE_NO_SUIT;
    fprintf(stderr, "[arcade] round %u %s %u-%u, prize %u, score %u\n", (unsigned)run.round + (result.won ? 0u : 1u),
            result.won ? "won" : "lost", ours, theirs, (unsigned)result.prize, (unsigned)run.score);
    if (run.state == ARCADE_ENDING) {
        /* The ending movie is not started yet (docs/arcade-mode.md); the
           run's suits are shared and name entry follows at once. */
        ++progress.total_clears;
        arcade_run_ending_done(&run, &progress.wardrobe, &catalog);
    }
    save_progress();
}

/* Keeps the results up while arcade mode uses them. */
static void hold_results(void)
{
    if (recomp_arcade_vacation_base()) return; /* the vacation's results close by themselves */
    if (!answered && (int32_t)*recomp_memory_u32(RESULTS_WAIT) < RESULTS_HOLD / 2) {
        *recomp_memory_u32(RESULTS_WAIT) = RESULTS_HOLD;
    }
}

/* Ends the results' wait; the choice is stored once the game has stored its
   own empty one (see cpu_exhibition.c). The results flag at RESULTS_OPEN
   stays set after the first results of a session, so the wait, not that
   flag, says when they are over. */
static void answer_results(uint32_t choice)
{
    answer = choice;
    answered = true;
    *recomp_memory_u32(RESULTS_WAIT) = 0u;
}

static void store_answer(void)
{
    if (answer != 0u && mem8(MATCH_OVER) == 1u && (int32_t)*recomp_memory_u32(RESULTS_WAIT) <= 0) {
        *recomp_memory_u32(RESULTS_CHOICE) = answer;
        answer = 0u;
    }
}

/* The results menu's Again, Character Select and Quit buttons: one row of
   2D quads under the score panel in the 720 x 480 screen. Arcade mode
   answers the results itself, so the row is left out while they show. */
static const float RESULTS_BUTTONS[1][4] = {{40.0f, 376.0f, 680.0f, 426.0f}};

static void mask_results(bool on)
{
    static bool shown;

    if (on != shown) {
        shown = on;
        recomp_d3d_draw_set_screen_mask(on ? RESULTS_BUTTONS : NULL, on ? 1u : 0u);
    }
}

/* ---- Team pick -------------------------------------------------------------- */

/* Arcade mode's own picker: after a credit's START the game sits on its main
   menu with every button hidden while the overlay asks for the girl, then
   the partner. On the second confirm the people bytes are written as One
   Player's confirm writes them (player in slot 0 on port 0, the partner in
   slot 2) and the round starts straight from the main menu, as the later
   rounds and CPU Exhibition do. No Exhibition menus, no character select.
   RECOMP_ARCADE_GAME_SELECT=1 brings back the old walk through the game's
   own menus. */
enum { PICK_SECONDS = 20 };

enum { PICK_GIRL = 0, PICK_PARTNER = 1, PICK_RUN = 2 };
static uint8_t pick_step;   /* the girl, the partner, then PICK_RUN (when offered) */
static uint8_t pick_rounds; /* the run length under the cursor */
static uint8_t picked_partner = ARCADE_NO_GIRL;
static uint8_t pick_cursor, picked_girl = ARCADE_NO_GIRL;
static uint32_t pick_frames;

static bool game_select(void)
{
    static int setting = -1;

    if (setting < 0) {
        const char *value = getenv("RECOMP_ARCADE_GAME_SELECT");
        setting = value != NULL && strcmp(value, "1") == 0 && !recomp_arcade_vacation_base();
    }
    return setting != 0;
}

static void begin_pick(void)
{
    pick_step = PICK_GIRL;
    pick_rounds = run.rounds;
    picked_partner = ARCADE_NO_GIRL;
    pick_cursor = run.girl < ARCADE_GIRLS ? run.girl : arcade_ui_pick_girl_at(0u);
    picked_girl = ARCADE_NO_GIRL;
    pick_frames = 0u;
}

static uint8_t pick_seconds_left(void)
{
    const uint32_t limit = PICK_SECONDS * FPS;

    return (uint8_t)(pick_frames >= limit ? 0u : (limit - pick_frames + FPS - 1u) / FPS);
}

/* One person, in slot 0 on port 0; everyone else is the CPU. */
static void set_people(void)
{
    *recomp_memory_u32(HUMAN) = 0x00000001u;
    *recomp_memory_u32(PORT) = 0xFFFFFF00u;
    *recomp_memory_u32(PORT_SLOT) = 0xFFFFFF00u;
    *recomp_memory(TEAM_HUMAN, 1u) = 1u;
    *recomp_memory(TEAM_HUMAN + TEAM_SIZE, 1u) = 0u;
}

/* Keeps the title (and the island turning behind the picker) up. */
static void hold_title(void)
{
    if (*recomp_memory_u32(STEP_FRAMES) > TITLE_HOLD_FRAMES) *recomp_memory_u32(STEP_FRAMES) = TITLE_HOLD_FRAMES;
}

/* Leaves the title for the main menu, as START does (cpu_exhibition.c). */
static void leave_title(void)
{
    if (*recomp_memory(STEP_LEAVING, 1u) == 0u) *recomp_memory(STEP_LEAVING, 1u) = 1u;
}

/* Girl and partner chosen (and the run length): the team is set and the
   first round can start. */
static void finish_pick(void)
{
    /* Swimsuits: any the girl can wear, for now. */
    player_slot = 0u;
    player_suit = random_swimsuit(picked_girl);
    partner_suit = random_swimsuit(picked_partner);
    if (!recomp_arcade_vacation_base()) set_people();
    cast.valid = false;
    match_asked = false;
    arcade_run_team(&run, picked_girl, picked_partner);
    draw_schedule();
    if (recomp_arcade_vacation_base()) {
        vac_go(VAC_MENUS);
        vac.bonus_played = 0u;
        /* Its pick hook waits for the girl to read "none" (see vac_menus). */
        *recomp_memory(VACATION_GIRL, 1u) = 0u;
    }
    fprintf(stderr, "[arcade] team picked: %s with %s, %u rounds\n", girl_name(run.girl), girl_name(run.partner),
            (unsigned)run.rounds);
}

/* The run's length, after the team when the operator offers a choice:
   Weekend Trip / Normal Vacation / Extended Stay, the shortest offered
   highlighted first; left/right, A or START, or the 20 s timer picks.
   B goes back to the partner. */
static void pick_run(void)
{
    if (pressed_b) {
        pick_step = PICK_PARTNER;
        pick_cursor = picked_partner;
        picked_partner = ARCADE_NO_GIRL;
        pick_frames = 0u;
        return;
    }
    if (pressed_buttons & BUTTON_LEFT) pick_rounds = arcade_run_length_move(&config, pick_rounds, -1);
    if (pressed_buttons & BUTTON_RIGHT) pick_rounds = arcade_run_length_move(&config, pick_rounds, 1);
    const bool pressed = pick_frames >= FPS / 2u && (pressed_a || (pressed_buttons & BUTTON_START) != 0u);
    if (!(pressed || ++pick_frames >= PICK_SECONDS * FPS)) return;
    arcade_run_choose_length(&run, &config, pick_rounds);
    finish_pick();
}

static void pick_team(void)
{
    if (pick_step == PICK_RUN) {
        pick_run();
        return;
    }
    const uint8_t taken = pick_step == 0u ? ARCADE_NO_GIRL : picked_girl;
    bool confirm;

    if (pressed_buttons & BUTTON_LEFT) pick_cursor = arcade_ui_pick_move(pick_cursor, -1, taken);
    if (pressed_buttons & BUTTON_RIGHT) pick_cursor = arcade_ui_pick_move(pick_cursor, 1, taken);
    if (pick_step == 1u && pressed_b) {
        pick_step = 0u;
        pick_cursor = picked_girl;
        picked_girl = ARCADE_NO_GIRL;
        pick_frames = 0u;
        return;
    }
    /* A press in the first half second of a step is ignored, so one meant
       for the step before (say, as its timer ran out) is not taken twice. */
    confirm = (pick_frames >= FPS / 2u && (pressed_a || (pressed_buttons & BUTTON_START) != 0u)) ||
              pick_frames >= PICK_SECONDS * FPS;
    ++pick_frames;
    if (!confirm) return;
    if (pick_step == 0u) {
        picked_girl = pick_cursor;
        pick_step = 1u;
        pick_cursor = arcade_ui_pick_move(pick_cursor, 1, picked_girl);
        pick_frames = 0u;
        return;
    }
    picked_partner = pick_cursor;
    if (arcade_config_offers_choice(&config)) {
        pick_step = PICK_RUN;
        pick_rounds = arcade_run_length_move(&config, ARCADE_ROUNDS, 1); /* the shortest offered */
        pick_frames = 0u;
        return;
    }
    finish_pick();
}

/* ---- Girl ratings ------------------------------------------------------------ */

/* The match's per-girl table: 20 bytes a girl in inventory order (the
   index 0x2F5F54 gives each character id), read through the player's
   character at +1 of the player records:
     +0x04, +0x08 floats  the court zone she covers around her position
                          (0x1D840; wider is faster to the ball)
     +0x0C float          how far from her the ball may land for her to
                          go for it (0x17B70, 0x1CB44)
     +0x12 byte           strength class, 0-2, compared between two girls
                          with a random draw (0xBE330)
     +0x13 byte           percent chance of her harder serve (0x17740)
   The profile shows four of them (the user's choice): POWER the strength
   class, SERVE the hard-serve chance, REACH how far she goes for a ball,
   SPEED the zone she covers. The names are a reading of that code, not the
   game's own words. */
enum { GIRL_TABLE = 0x002BDAF8u, GIRL_RECORD = 20 };

static float girl_field(uint8_t girl, unsigned stat)
{
    const uint8_t *record = recomp_memory(GIRL_TABLE + girl * GIRL_RECORD, GIRL_RECORD);
    float value;

    switch (stat) {
    case ARCADE_UI_POWER: return (float)record[0x12];
    case ARCADE_UI_SERVE: return (float)record[0x13];
    case ARCADE_UI_REACH: memcpy(&value, record + 0x0C, sizeof value); return value;
    default: memcpy(&value, record + 0x04, sizeof value); return value;
    }
}

/* 0-10 across the eight girls for each rating; a girl at the bottom of a
   rating still gets 2 so no bar is empty. */
static bool girl_ratings(uint8_t girl, uint8_t rating[ARCADE_UI_STATS])
{
    if (girl >= ARCADE_GIRLS) return false;
    for (unsigned stat = 0; stat < ARCADE_UI_STATS; ++stat) {
        float low = girl_field(0u, stat), high = low;
        const float value = girl_field(girl, stat);

        for (uint8_t other = 1u; other < ARCADE_GIRLS; ++other) {
            const float field = girl_field(other, stat);

            if (field < low) low = field;
            if (field > high) high = field;
        }
        if (!(value == value) || !(high >= low)) return false; /* not the table expected */
        rating[stat] = high > low ? (uint8_t)(2.5f + 8.0f * (value - low) / (high - low)) : 5u;
    }
    return true;
}

static void name_entry(void);

/* ---- Vacation base ------------------------------------------------------------ */

/* The default base. After the picker the run walks the main menu and save
   select to a new vacation in Vacation 1 (the run's own saves, wiped at
   launch), then starts it as the picked girl from the new vacation's own
   hook, so there is no opening, airplane pick or arrival talk: the island
   opens on the map, morning of day 2. Each round arcade mode writes the
   girl records (her partner, the round's opponents as a pair at the
   round's beach, everyone else at the pool), the time of day and the map's
   cursor, then jumps to volleyball as the map's beach invitation does.
   After a round the game's own results close by themselves (about 7 s) and
   the island returns to the map; arcade mode's screens show over a
   backdrop meanwhile. Bonus stages go through the pool (Hopping) and the
   Casino's blackjack table. A finished run ends the visit, which returns
   to the title. Everything between is under the black TRANSITION. */

static uint8_t *girl_record(uint8_t girl)
{
    return recomp_memory(GIRL_RECORDS + girl * GIRL_RECORD_SIZE, GIRL_RECORD_SIZE);
}

static bool list_open(unsigned list)
{
    return *recomp_memory_u32(LIST_BASE + list * LIST_STRIDE + LIST_PHASE) == LIST_OPEN;
}

static uint16_t list_cursor(unsigned list)
{
    return *recomp_memory_u16(LIST_BASE + list * LIST_STRIDE + LIST_CURSOR);
}

/* The item of an open list whose text is `label`, or -1. */
static int list_find(unsigned list, const char *label)
{
    const uint32_t base = LIST_BASE + list * LIST_STRIDE;
    const uint32_t count = *recomp_memory_u32(base + LIST_ITEMS);

    for (uint32_t item = 0; item < count && item < 10u; ++item) {
        const uint32_t text = *recomp_memory_u32(base + LIST_TEXTS + item * 4u);
        size_t at = 0;

        if (text == 0u) continue;
        while (label[at] != '\0' && *recomp_memory(text + (uint32_t)at, 1u) == (uint8_t)label[at]) ++at;
        if (label[at] == '\0' && *recomp_memory(text + (uint32_t)at, 1u) == 0u) return (int)item;
    }
    return -1;
}

/* Moves list `list`'s cursor to `item` with presses, then confirms. */
static void list_choose(unsigned list, unsigned item)
{
    const uint16_t cursor = list_cursor(list);

    if (cursor < item) auto_buttons = BUTTON_DOWN;
    else if (cursor > item) auto_buttons = BUTTON_UP;
    else auto_a = true;
}

/* The round's time of day on day 2 (the last round's once the run is
   past it). On the court, after the round is decided, one part earlier:
   the game moves the time on by one part as the results close, and works
   out the part its places draw from that, so the map then opens on the
   next round's time. Not across the night before day 2, which would start
   a new day: a retried first round leaves the court a part later and the
   drawn part is put back by hand. */
static void vac_hold_time(uint8_t place)
{
    const uint8_t rounds = run.rounds != 0u ? run.rounds : ARCADE_ROUNDS_REGULAR;
    const uint8_t round = run.round < rounds ? run.round : (uint8_t)(rounds - 1u);
    const uint8_t part = (uint8_t)arcade_round_time_of_day(rounds, round);
    uint8_t index = (uint8_t)((ARCADE_DAY - 1) * PARTS_A_DAY + part);

    if (place == ARCADE_PLACE_VOLLEYBALL) {
        if (vac.step == VAC_RESULTS && part != 0u) --index;
    } else {
        *recomp_memory(DRAWN_PART, 1u) = part;
    }
    *recomp_memory(TIME_INDEX, 1u) = index;
    *recomp_memory(TIME_INDEX_COPY, 1u) = index;
}

/* The round's beach and opponents into the girl records, before the jump
   to volleyball. */
static void vac_cast(void)
{
    uint8_t beach;

    if (!cast.valid || cast.round != run.round) draw_cast();
    beach = arcade_vacation_beach_for_court(cast.court);
    if (beach == ARCADE_PLACE_NONE) beach = ARCADE_LOCATION_NIKI;
    for (uint8_t girl = 0; girl < ARCADE_GIRLS; ++girl) {
        uint8_t *record = girl_record(girl);

        if (girl == run.girl || girl == run.partner) {
            const uint8_t other = girl == run.girl ? run.partner : run.girl;

            record[RECORD_PARTNER] = other;
            if (record[RECORD_AFFINITY + other] < PARTNER_AFFINITY) record[RECORD_AFFINITY + other] = PARTNER_AFFINITY;
        } else if (girl == cast.girl[0] || girl == cast.girl[1]) {
            record[RECORD_LOCATION] = beach;
            record[RECORD_PARTNER] = girl == cast.girl[0] ? cast.girl[1] : cast.girl[0];
        } else {
            record[RECORD_LOCATION] = ARCADE_LOCATION_POOLSIDE;
            record[RECORD_PARTNER] = NO_PARTNER;
        }
    }
    *recomp_memory(MAP_LOCATION, 1u) = beach;
    vac_hold_time(ARCADE_PLACE_MAP);
    fprintf(stderr, "[arcade] round %u: beach %u (court %u), opponents %s and %s\n", run.round + 1u, beach, cast.court,
            girl_name(cast.girl[0]), girl_name(cast.girl[1]));
}

/* Main menu, then save select, to a new vacation in Vacation 1; its first
   step (the girl set to "none") starts it as the picked girl. */
static void vac_menus(void)
{
    hide = HIDE_ALL;
    if (mem8(VACATION_GIRL) == VACATION_GIRL_NONE) {
        if (!arcade_vacation_call(VACATION_START, run.girl)) {
            fprintf(stderr, "[arcade] could not start the vacation; arcade mode disabled\n");
            unsupported = true;
            ready = false;
            return;
        }
        vac_hold_time(ARCADE_PLACE_NONE);
        vac.armed = false;
        vac_go(VAC_STARTING);
        fprintf(stderr, "[arcade] vacation started as %s with %s\n", girl_name(run.girl), girl_name(run.partner));
        return;
    }
    if (menu_frames < MENU_SETTLE_FRAMES) return;
    switch (mem8(MENU_SCREEN)) {
    case MENU_SCREEN_MAIN:
        if (!list_open(0u)) break;
        list_choose(0u, MAIN_MENU_ISLAND);
        break;
    case MENU_SCREEN_SAVE_SELECT:
        /* The vacations live in the profile, which the game saves after
           each match: from the second run on Vacation 1 holds the last
           run's, and is deleted (and the deletion confirmed) first. */
        for (unsigned list = 0; list < LIST_COUNT; ++list) {
            const int yes = list_open(list) ? list_find(list, "Yes") : -1;

            if (yes >= 0) {
                /* Yes and No sit side by side, the cursor on No. */
                if (list_cursor(list) > (unsigned)yes) auto_buttons = BUTTON_LEFT;
                else auto_a = true;
                return;
            }
        }
        if (list_open(LIST_SAVE_PROMPT)) {
            int item = list_find(LIST_SAVE_PROMPT, "New Game");

            if (item < 0) item = list_find(LIST_SAVE_PROMPT, "Delete a saved game");
            if (item >= 0) {
                list_choose(LIST_SAVE_PROMPT, (unsigned)item);
            } else if ((vac.frames++ % (10u * FPS)) == 0u) {
                fprintf(stderr, "[arcade] Vacation 1 offers no New Game\n");
            }
        } else if (mem8(SAVE_SELECT_STEP) == SAVE_SELECT_STEP_VACATIONS) {
            if (mem8(SAVE_SELECT_VACATION) > 0u) auto_buttons = BUTTON_LEFT;
            else auto_a = true;
        }
        break;
    default:
        break;
    }
}

/* Volleyball: points to win as the ladder says, the result to the rules. */
static void vac_match(uint8_t place)
{
    if (place != ARCADE_PLACE_VOLLEYBALL) {
        hide = HIDE_ALL;
        if (vac.frames > STEP_LIMIT_FRAMES && !arcade_vacation_pending()) {
            fprintf(stderr, "[arcade] volleyball did not open; trying again\n");
            vac_go(VAC_TO_MATCH);
        }
        return;
    }
    /* START and BACK would open the pause menu, whose quit leaves. */
    hide = HIDE_START;
    set_points();
    if (!vac.armed) {
        if (mem8(TEAM_WON) == 0u && mem8(TEAM_WON + 1u) == 0u) {
            vac.armed = true;
            player_slot = 0u;
            for (unsigned slot = 0; slot < SLOT_COUNT; ++slot) {
                if (mem8(PLAYER + slot * PLAYER_SIZE + PLAYER_CPU) == 0u) {
                    player_slot = (uint8_t)slot;
                    break;
                }
            }
            fprintf(stderr, "[arcade] match: characters %u %u %u %u, player in slot %u\n", mem8(PLAYER + 1u),
                    mem8(PLAYER + PLAYER_SIZE + 1u), mem8(PLAYER + 2u * PLAYER_SIZE + 1u),
                    mem8(PLAYER + 3u * PLAYER_SIZE + 1u), player_slot);
        }
        return;
    }
    if (mem8(TEAM_WON) != 0u || mem8(TEAM_WON + 1u) != 0u) {
        hide = HIDE_ALL;
        take_result();
        vac.forced = false;
        vac_go(VAC_RESULTS);
    }
}

/* Hopping: START is pressed for the player; then the game's own controls.
   A crossing ends in state 7, which lasts a frame before the next one
   starts with the points zeroed; any other end is a fall. */
static void hop_finish(void)
{
    const uint32_t bonus = arcade_hopping_bonus(vac.hop_points, vac.hop_fell);

    *recomp_memory_u32(HOP_DONE) = 1u;
    run.score += bonus;
    vac.bonus_total = bonus;
    fprintf(stderr, "[arcade] hopping: %u stages, %u nice points%s, bonus %u, score %u\n", vac.hop_stages,
            (unsigned)vac.hop_points, vac.hop_fell ? ", fell" : "", (unsigned)bonus, (unsigned)run.score);
    vac_go(VAC_HOP_SCORE);
}

static void hop_crossed(void)
{
    vac.hop_points += vac.hop_stage_points;
    vac.hop_stage_points = 0u;
    if (++vac.hop_stages >= ARCADE_HOPPING_STAGES) hop_finish();
}

static void vac_hopping(uint8_t place)
{
    const uint8_t state = (uint8_t)*recomp_memory_u32(HOP_STATE);
    const uint32_t points = *recomp_memory_u32(HOP_POINTS);

    hide = vac.hop_started ? HIDE_START : HIDE_ALL;
    if (place != ARCADE_PLACE_HOPPING) return;
    if (!vac.hop_started) {
        if (state == HOP_STATE_WAITING) {
            vac.hop_ready = true;
            auto_buttons = BUTTON_START;
        } else if (vac.hop_ready && state == HOP_STATE_PLAYING) {
            vac.hop_started = true;
            vac.hop_last = state;
        }
        return;
    }
    if (state == HOP_STATE_PLAYING) {
        if (vac.hop_last == HOP_STATE_PLAYING && points < vac.hop_stage_points) {
            hop_crossed(); /* the frame of state 7 went unseen */
        } else {
            vac.hop_stage_points = points;
        }
    } else if (vac.hop_last == HOP_STATE_PLAYING) {
        if (state == HOP_STATE_CLEARED) {
            hop_crossed();
        } else {
            vac.hop_points += vac.hop_stage_points;
            vac.hop_fell = true;
            hop_finish();
            return;
        }
    }
    vac.hop_last = state;
    if (vac.step == VAC_HOP && vac.frames > HOPPING_LIMIT_FRAMES) {
        vac.hop_points += vac.hop_stage_points;
        vac.hop_fell = true;
        hop_finish();
    }
}

/* Blackjack, one hand: the stake on the bet and in hand, then the deal;
   the player plays the hand with the table's own buttons. */
static void vac_table(void)
{
    const uint8_t phase = mem8(CASINO_PHASE), step = mem8(CASINO_STEP);
    const uint32_t money = *recomp_memory_u32(CASINO_MONEY);

    if (!vac.dealt) {
        hide = HIDE_ALL;
        if (phase == CASINO_PHASE_TABLE && step == CASINO_STEP_BETTING) {
            *recomp_memory_u32(CASINO_MONEY) = vac.stake;
            *recomp_memory_u32(CASINO_BET) = vac.stake;
            auto_x = true; /* Deal */
        } else if (phase == CASINO_PHASE_TABLE) {
            vac.dealt = true;
            vac.settled = false;
            fprintf(stderr, "[arcade] casino hand %u of %u dealt, stake %u\n", vac.hand, vac.hands, (unsigned)vac.stake);
        }
        return;
    }
    if (!vac.settled) {
        hide = HIDE_START; /* A hit, B stand, X double down, Y surrender */
        if (phase == CASINO_PHASE_SETTLED) {
            vac.settled = true;
            vac.money_settled = money;
        } else if (phase == CASINO_PHASE_TABLE && step == CASINO_STEP_BETTING) {
            /* The settled frame went unseen and the table already took the
               next bet from the money in hand. */
            vac.settled = true;
            vac.money_settled = money + *recomp_memory_u32(CASINO_BET);
        } else if (vac.frames > HAND_LIMIT_FRAMES) {
            vac.settled = true;
            vac.money_settled = 0u;
        } else {
            return;
        }
    }
    hide = HIDE_ALL;
    if (phase == CASINO_PHASE_SETTLED) {
        if (money > vac.money_settled) vac.money_settled = money;
        return;
    }
    vac.payout = arcade_casino_winnings(vac.stake, vac.money_settled);
    run.score += vac.payout;
    vac.bonus_total += vac.payout;
    fprintf(stderr, "[arcade] casino hand %u of %u: money %u after, winnings %u, score %u\n", vac.hand, vac.hands,
            (unsigned)vac.money_settled, (unsigned)vac.payout, (unsigned)run.score);
    vac_go(VAC_PAYOUT);
}

/* Ends a visit: the island is told its place is gone once it rests on the
   map, and the scene goes on to the title. */
static void vac_leave(uint8_t place)
{
    hide = HIDE_ALL;
    if (vac.left) return;
    if (place == ARCADE_PLACE_MAP && vac.map_frames >= MAP_SETTLE_FRAMES) {
        *recomp_memory(PLACE_SHOWN, 1u) = PLACE_SHOWN_ENDED;
        vac.left = true;
        fprintf(stderr, "[arcade] leaving the island\n");
    } else if (place != ARCADE_PLACE_NONE && place != ARCADE_PLACE_MAP && place != ARCADE_PLACE_VOLLEYBALL &&
               !arcade_vacation_pending()) {
        arcade_vacation_request(ARCADE_PLACE_MAP);
    }
}

static void end_visit(void)
{
    if (recomp_arcade_vacation_base()) {
        vac.left = false;
        vac_go(VAC_LEAVE);
    } else {
        answer_results(RESULTS_QUIT);
    }
}

/* After a won round: a bonus stage when one follows it, else the next
   round. */
static void vac_after_round(void)
{
    const uint8_t cleared = arcade_run_cleared(&run);
    const ArcadeBonus bonus = cleared != vac.bonus_played ? arcade_bonus_after_round(run.rounds, cleared)
                                                          : ARCADE_BONUS_NONE;

    if (bonus == ARCADE_BONUS_HOPPING) {
        vac.bonus_played = cleared;
        vac.hop_ready = vac.hop_started = vac.hop_fell = false;
        vac.hop_stages = 0u;
        vac.hop_last = 0u;
        vac.hop_stage_points = vac.hop_points = 0u;
        arcade_vacation_request(ARCADE_PLACE_HOPPING);
        vac_go(VAC_HOP_GO);
        fprintf(stderr, "[arcade] bonus stage: Hopping\n");
    } else if (bonus == ARCADE_BONUS_CASINO && run.score != 0u) {
        vac.bonus_played = cleared;
        vac.bet_cursor = 0u;
        vac.bonus_total = vac.payout = 0u;
        vac.hands = 1u;
        vac.hand = 0u;
        arcade_vacation_request(ARCADE_PLACE_CASINO);
        vac_go(VAC_BET);
        fprintf(stderr, "[arcade] bonus stage: Casino\n");
    } else {
        vac_go(VAC_TO_MATCH);
    }
}

/* One frame on the island. */
static void vac_island(void)
{
    const uint8_t place = arcade_vacation_place();

    ++vac.frames;
    vac.map_frames = place == ARCADE_PLACE_MAP && !arcade_vacation_pending() ? vac.map_frames + 1u : 0u;
    hide = HIDE_ALL;
    if (vac.step != VAC_LEAVE) vac_hold_time(place);
    /* The vacation's results wait for A: it is pressed once the scene has
       had its time, or at once when START continued over it; should they
       still not close, they are quit as the pause menu's quit does, within
       15 s. */
    const bool results_open = place == ARCADE_PLACE_VOLLEYBALL &&
                              (vac.step == VAC_RESULTS || vac.step == VAC_TO_MATCH);
    if (results_open && (vac.step == VAC_TO_MATCH || vac.frames >= VAC_RESULTS_SHOW_FRAMES)) auto_a = true;
    if (results_open && vac.frames >= GAME_OVER_FRAMES && !vac.forced) {
        *recomp_memory_u32(RESULTS_CHOICE) = 1u;
        *recomp_memory(MATCH_OVER, 1u) = 1u;
        vac.forced = true;
        fprintf(stderr, "[arcade] results closed\n");
    }
    switch (run.state) {
    case ARCADE_CONTINUE:
        if (!answered) arcade_run_continue_frame(&run, &coins, &config, (pressed_buttons & BUTTON_START) != 0u);
        if (run.state == ARCADE_MATCH) {
            fprintf(stderr, "[arcade] continue: round %u again\n", run.round + 1u);
            vac.armed = false;
            vac.forced = false;
            vac_go(VAC_TO_MATCH);
        }
        return;
    case ARCADE_NAME_ENTRY:
        name_entry();
        return;
    case ARCADE_MATCH:
        break;
    default:
        if (vac.step == VAC_LEAVE) vac_leave(place);
        return;
    }

    switch (vac.step) {
    case VAC_MENUS:
    case VAC_STARTING:
        if (place == ARCADE_PLACE_MAP) vac_go(VAC_TO_MATCH);
        break;
    case VAC_TO_MATCH:
        if (place != ARCADE_PLACE_VOLLEYBALL) close_message_window(); /* not the results' own */
        if (place == ARCADE_PLACE_MAP) {
            if (vac.map_frames >= MAP_SETTLE_FRAMES) {
                vac_cast();
                vac.armed = false;
                arcade_vacation_request(ARCADE_PLACE_VOLLEYBALL);
                vac_go(VAC_MATCH);
            }
        } else if (place != ARCADE_PLACE_NONE && place != ARCADE_PLACE_VOLLEYBALL && !arcade_vacation_pending()) {
            arcade_vacation_request(ARCADE_PLACE_MAP);
        }
        break;
    case VAC_MATCH:
        if (place != ARCADE_PLACE_VOLLEYBALL) close_message_window(); /* still on the way */
        vac_match(place);
        break;
    case VAC_RESULTS:
        /* A won round: the game's results scene, then ROUND CLEAR over
           the map. */
        if (place == ARCADE_PLACE_MAP && vac.map_frames >= ROUND_CLEAR_MAP_FRAMES) vac_after_round();
        break;
    case VAC_HOP_GO:
        if (place == ARCADE_PLACE_HOPPING) {
            vac_go(VAC_HOP);
        } else if (vac.frames > STEP_LIMIT_FRAMES) {
            fprintf(stderr, "[arcade] Hopping did not open; skipped\n");
            vac_go(VAC_TO_MATCH);
        } else if (!arcade_vacation_pending() && place != ARCADE_PLACE_NONE) {
            arcade_vacation_request(ARCADE_PLACE_HOPPING);
        }
        break;
    case VAC_HOP:
        vac_hopping(place);
        break;
    case VAC_HOP_SCORE:
        if (place == ARCADE_PLACE_POOL && !arcade_vacation_pending()) arcade_vacation_request(ARCADE_PLACE_MAP);
        if (vac.frames >= BONUS_SCREEN_FRAMES ||
            (vac.frames >= BONUS_SKIP_FRAMES && (pressed_a || (pressed_buttons & BUTTON_START) != 0u))) {
            vac_go(VAC_TO_MATCH);
        }
        break;
    case VAC_BET: {
        const bool pressed = vac.frames >= FPS / 2u && (pressed_a || (pressed_buttons & BUTTON_START) != 0u);

        if (pressed_buttons & (BUTTON_LEFT | BUTTON_RIGHT | BUTTON_UP | BUTTON_DOWN)) vac.bet_cursor ^= 1u;
        if (pressed || vac.frames >= BET_SECONDS * FPS) {
            vac.hands = vac.bet_cursor != 0u ? 3u : 1u;
            vac.stake = arcade_casino_stake(run.score, vac.hands);
            vac.hand = 1u;
            vac.dealt = vac.settled = false;
            fprintf(stderr, "[arcade] casino: %u hand%s of %u\n", vac.hands, vac.hands > 1u ? "s" : "",
                    (unsigned)vac.stake);
            vac_go(vac.stake != 0u ? VAC_CASINO_GO : VAC_CASINO_LEAVE);
        }
        break;
    }
    case VAC_CASINO_GO:
        if (place == ARCADE_PLACE_CASINO) {
            if (mem8(CASINO_GAME) == CASINO_GAME_BLACKJACK && mem8(CASINO_PHASE) == CASINO_PHASE_TABLE) {
                vac_go(VAC_TABLE);
            } else if (list_open(LIST_PLACE_MENU) && mem8(CASINO_PHASE) == 0u) {
                list_choose(LIST_PLACE_MENU, CASINO_BLACKJACK_ITEM);
            }
        } else if (!arcade_vacation_pending() && place != ARCADE_PLACE_NONE) {
            arcade_vacation_request(ARCADE_PLACE_CASINO);
        }
        if (vac.step == VAC_CASINO_GO && vac.frames > STEP_LIMIT_FRAMES) {
            fprintf(stderr, "[arcade] the blackjack table did not open; casino skipped\n");
            vac_go(VAC_CASINO_LEAVE);
        }
        break;
    case VAC_TABLE:
        vac_table();
        break;
    case VAC_PAYOUT:
        if (vac.frames >= PAYOUT_FRAMES) {
            if (vac.hand < vac.hands) {
                ++vac.hand;
                vac.dealt = vac.settled = false;
                vac.payout = 0u;
                vac_go(VAC_TABLE);
            } else {
                fprintf(stderr, "[arcade] casino bonus %u, score %u\n", (unsigned)vac.bonus_total, (unsigned)run.score);
                vac_go(VAC_CASINO_LEAVE);
            }
        }
        break;
    case VAC_CASINO_LEAVE:
        if (place == ARCADE_PLACE_CASINO && mem8(CASINO_PHASE) != 0u) {
            /* Quit, while the table waits for a bet. */
            if (mem8(CASINO_PHASE) == CASINO_PHASE_TABLE && mem8(CASINO_STEP) == CASINO_STEP_BETTING) auto_b = true;
            /* The table can ignore the pulsed B after the last hand (seen on
               the PC test of 881f748). Clearing the phase leaves it the same
               way: the game goes on to the pool and the map by itself. */
            if (vac.frames >= CASINO_QUIT_FRAMES) {
                *recomp_memory(CASINO_PHASE, 1u) = 0u;
                fprintf(stderr, "[arcade] casino table closed\n");
            }
        } else if (place != ARCADE_PLACE_NONE) {
            vac_go(VAC_TO_MATCH);
        }
        break;
    case VAC_LEAVE:
        vac_leave(place);
        break;
    default:
        break;
    }
}

/* ---- Overlay ---------------------------------------------------------------- */

static const char *girl_name(uint8_t girl)
{
    /* Inventory order, as the wear masks use it. Character select maps its
       cursor (Kasumi, Hitomi, Helena, Leifang, Christie, Lisa, Tina, Ayane)
       to this index through the table at 0x2A7A7C; 0x2A7B00 then gives each
       index its character id. */
    static const char *const names[ARCADE_GIRLS] = {
        "Tina", "Kasumi", "Helena", "Leifang", "Ayane", "Hitomi", "Lisa", "Christie"};

    return girl < ARCADE_GIRLS ? names[girl] : "-";
}

static void show_text(uint8_t scene)
{
    RecompOverlayText text;
    const ArcadeRoundSetup *setup = arcade_run_round(&run, &config);

    recomp_overlay_clear(&text);
    switch (run.state) {
    case ARCADE_ATTRACT:
        recomp_overlay_set_title(&text, arcade_has_credit(&coins, &config) ? "PRESS START" : "INSERT COIN");
        recomp_overlay_add_line(&text, config.free_play ? "FREE PLAY" : "CREDITS %u", (unsigned)coins.credits);
        for (unsigned i = 0; i < progress.scores.count && i < 5u; ++i) {
            const ArcadeHighScore *entry = &progress.scores.entry[i];

            recomp_overlay_add_line(&text, "%u. %-3s %9u  %s & %s", i + 1u, entry->name, (unsigned)entry->score,
                                    girl_name(entry->girl), girl_name(entry->partner));
        }
        break;
    case ARCADE_SELECT:
        recomp_overlay_set_hint(&text, "Pick your girl, her swimsuit and your partner");
        break;
    case ARCADE_MATCH:
        if (recomp_arcade_vacation_base()) break; /* the canvas screens, or the game's own bonus stage */
        if (scene == SCENE_MATCH && !result_taken) {
            recomp_overlay_set_hint(&text, "");
            recomp_overlay_add_line(&text, "ROUND %u/%u  TO %u  SCORE %u", run.round + 1u, (unsigned)run.rounds,
                                    setup->points_to_win, (unsigned)run.score);
        } else {
            recomp_overlay_set_title(&text, run.round < run.rounds ? "NEXT ROUND" : "");
            recomp_overlay_add_line(&text, "ROUND %u/%u  SCORE %u", run.round + 1u, (unsigned)run.rounds,
                                    (unsigned)run.score);
        }
        break;
    case ARCADE_CONTINUE:
        recomp_overlay_set_title(&text, "CONTINUE?");
        recomp_overlay_add_line(&text, "%u", (unsigned)((run.continue_frames_left + FPS - 1u) / FPS));
        recomp_overlay_add_line(&text, config.free_play ? "FREE PLAY" : "CREDITS %u", (unsigned)coins.credits);
        recomp_overlay_set_hint(&text, arcade_has_credit(&coins, &config) ? "PRESS START" : "INSERT COIN");
        break;
    case ARCADE_NAME_ENTRY: {
        const int rank = arcade_high_score_rank(&progress.scores, run.score);

        recomp_overlay_set_title(&text, arcade_run_cleared(&run) >= run.rounds ? "ALL ROUNDS CLEARED" : "GAME OVER");
        recomp_overlay_add_line(&text, "SCORE %u  ROUNDS %u", (unsigned)run.score, (unsigned)arcade_run_cleared(&run));
        if (rank >= 0) {
            recomp_overlay_add_line(&text, "RANK %d  ENTER YOUR NAME", rank + 1);
            recomp_overlay_add_line(&text, "%c%c%c", run.name.name[0], run.name.name[1], run.name.name[2]);
            recomp_overlay_add_line(&text, "%*s^", run.name.cursor, "");
            recomp_overlay_set_hint(&text, "UP/DOWN letter  A next  B back");
        }
        break;
    }
    default:
        break;
    }
    recomp_overlay_publish(&text);
}

/* The arcade's own screens (arcade_ui.c), drawn over the scene the game
   shows. Where no screen fits yet, such as the game's own character select
   in the Exhibition flow, the plain text overlay stays. */
enum {
    ATTRACT_TITLE_FRAMES = 6 * FPS,
    ATTRACT_SCORES_FRAMES = 8 * FPS,
    ATTRACT_LESSON_FRAMES = 14 * FPS,
    ATTRACT_UNLOCKS_FRAMES = 12 * FPS,
    ATTRACT_SKIP_FRAMES = 15 * FPS,
    ROUND_INTRO_FRAMES = 3 * FPS,
};

static ArcadeUiScreen ui_screen;
/* The operator menu: F2 (the service switch) while nothing is played. */
static bool operator_open;
/* A full clear's finale, after name entry: the credits, then the high
   scores with the new rank lit. The run is reset by then; `finale` keeps
   the copy the recap card shows. */
static ArcadeRun finale;
static int finale_rank = -1;
static uint32_t finale_frames, finale_scores_frames;
static bool finale_holding; /* the still shore shot is held */

/* The finale's still shot: the last round's sunset court, the camera held
   facing the sea, every girl hidden (the user's choice: no girls in the
   end shot), the game's HUD gone. The match is not frozen (the pads are
   only read while it runs), so the sea moves. Poses: docs, Finale shore
   shot. */
static void finale_shot(bool on)
{
    if (on == finale_holding) return;
    finale_holding = on;
    if (!on) {
        recomp_free_camera_release();
        recomp_scene_hide_girls(0u);
        return;
    }
    const uint8_t stage = cast.valid ? mem8(COURTS + cast.court * COURT_SIZE) : 0u;
    static const float beach_eye[3] = {6.0f, 1.6f, -2.0f}, beach_target[3] = {-4.0f, 1.0f, 40.0f};
    static const float arch_eye[3] = {0.0f, 2.5f, -12.0f}, arch_target[3] = {0.0f, 1.5f, 40.0f};
    static const float net_eye[3] = {0.0f, 2.5f, -12.0f}, net_target[3] = {0.0f, 1.0f, 40.0f};

    /* A fixed fov: the game's own is still settling right after the match. */
    const float fov = 0.62f;

    if (stage == 5u) recomp_free_camera_hold(beach_eye, beach_target, fov);
    else if (stage == 7u) recomp_free_camera_hold(arch_eye, arch_target, fov);
    else recomp_free_camera_hold(net_eye, net_target, fov);
    recomp_scene_hide_girls(0x0Fu);
    fprintf(stderr, "[arcade] finale shot on stage %u\n", (unsigned)stage);
}
/* The age rating card on black: 10 s at boot, holding everything else
   (the user's choice), then a 4 s page at the start of each island visit. */
enum { RATING_BOOT_FRAMES = 10 * 60, RATING_PAGE_FRAMES = 4 * 60 };
static uint32_t rating_frames = RATING_BOOT_FRAMES;
static uint8_t rating_scene = 0xFFu;
/* Scene 2 holds both the opening movie and the CPU demo, which alternate
   after the title. A movie is playing while the CRI decoder keeps turning
   out frames (seen within the last half second). */
static uint32_t movie_seen_frames, movie_last_count, movie_quiet;
static void watch_movie(void)
{
    const uint32_t count = recomp_cri_movie_frames();

    if (count != movie_last_count) {
        movie_last_count = count;
        movie_quiet = 0u;
        ++movie_seen_frames;
    } else if (++movie_quiet > 30u) {
        movie_seen_frames = 0u;
    }
}
static bool demo_is_movie(uint8_t scene)
{
    return scene == 2u && movie_seen_frames > 0u;
}

static uint8_t operator_row;
static bool service_pressed, service_held; /* F2 went down this frame; is down */
static uint32_t ui_frame, attract_frame, skip_frames;
static bool attract_skip;
/* START on the attract movie: the game's own skip lands on the CPU demo
   (scene 2), so press START once more there to reach the island. */
static uint32_t movie_skip_frames;
enum { MOVIE_SKIP_FRAMES = 5 * FPS };
static uint8_t unlock_girl;
/* How to Play: one lesson per pass, in turn. */
static uint8_t lesson = ARCADE_UI_LESSONS - 1u; /* the first visit shows the first */
/* Island visits alternate a lesson with an unlock grid as their third page. */
static bool lesson_visit;
static RecompCanvas canvas;

/* Over the island fly-around: the title, high scores, then one How to
   Play lesson or one girl's unlock grid, taking turns from one visit to
   the next. The game holds the island for 30 s, and every visit starts on
   the title, so a visit shows three pages (6 + 8 + 14 or 12 s). */
static ArcadeUiScreen attract_page(void)
{
    /* START on a score or unlock page: back to the plain island for 15 s,
       then the pages go on. */
    if (attract_skip) {
        attract_skip = false;
        skip_frames = ATTRACT_SKIP_FRAMES;
    }
    if (skip_frames > 0u) {
        if (--skip_frames == 0u) attract_frame = ATTRACT_TITLE_FRAMES; /* on to the scores */
        return ARCADE_UI_TITLE;
    }
    if (attract_frame == 0u) {
        lesson_visit = !lesson_visit;
        if (lesson_visit) {
            lesson = (uint8_t)((lesson + 1u) % ARCADE_UI_LESSONS);
        } else {
            unlock_girl = (uint8_t)((unlock_girl + 1u) % ARCADE_GIRLS);
        }
    }
    const uint32_t third = lesson_visit ? ATTRACT_LESSON_FRAMES : ATTRACT_UNLOCKS_FRAMES;
    const uint32_t at = attract_frame++ % (ATTRACT_TITLE_FRAMES + ATTRACT_SCORES_FRAMES + third);

    if (at < ATTRACT_TITLE_FRAMES) return ARCADE_UI_TITLE;
    if (at < ATTRACT_TITLE_FRAMES + ATTRACT_SCORES_FRAMES) return ARCADE_UI_HIGH_SCORES;
    if (lesson_visit) return (ArcadeUiScreen)(ARCADE_UI_LESSON_SERVE + lesson);
    return ARCADE_UI_UNLOCKS;
}

static ArcadeUiScreen pick_screen(uint8_t scene)
{
    if (operator_open) return ARCADE_UI_OPERATOR;
    if (run.state == ARCADE_ATTRACT && finale_frames > 0u) return ARCADE_UI_CREDITS;
    if (run.state == ARCADE_ATTRACT && rating_frames > 0u) return ARCADE_UI_RATING;
    if (run.state == ARCADE_ATTRACT && scene == SCENE_ATTRACT && config.attract_demo && !demo_is_movie(scene)) {
        /* The demo plays clean, with the coin prompt only: How to Play
           has its own pages over the island (the user's choice). */
        attract_frame = 0u; /* the next island visit starts on the title */
        return ARCADE_UI_TITLE;
    }
    if (run.state == ARCADE_ATTRACT && finale_scores_frames > 0u) return ARCADE_UI_HIGH_SCORES;
    switch (run.state) {
    case ARCADE_ATTRACT:
        /* The score and unlock pages only over the island fly-around; the
           attract movie and the CPU match demo (scene 2) get the blinking
           coin prompt alone (the title page). Each fly-around starts on the
           title page. */
        if (scene != SCENE_TITLE) {
            attract_frame = 0u;
            return scene == SCENE_MENU || scene == SCENE_ATTRACT_MOVIE || scene == SCENE_ATTRACT ? ARCADE_UI_TITLE
                                                                                             : ARCADE_UI_NONE;
        }
        return attract_page();
    case ARCADE_SELECT:
        if ((scene != SCENE_MENU && scene != SCENE_TITLE) || game_select()) return ARCADE_UI_NONE;
        if (pick_step == PICK_RUN) return ARCADE_UI_PICK_RUN;
        return pick_step == 0u ? ARCADE_UI_PICK_GIRL : ARCADE_UI_PICK_PARTNER;
    case ARCADE_MATCH:
        if (recomp_arcade_vacation_base()) {
            switch (vac.step) {
            case VAC_MATCH:
                if (arcade_vacation_place() != ARCADE_PLACE_VOLLEYBALL || !vac.armed) return ARCADE_UI_TRANSITION;
                if (ui_screen == ARCADE_UI_ROUND_INTRO && ui_frame >= ROUND_INTRO_FRAMES) return ARCADE_UI_MATCH;
                if (ui_screen == ARCADE_UI_MATCH) return ARCADE_UI_MATCH;
                return ARCADE_UI_ROUND_INTRO;
            case VAC_RESULTS:
                /* The game's own results scene plays out; ROUND CLEAR
                   follows over the map. */
                if (arcade_vacation_place() == ARCADE_PLACE_MAP) return ARCADE_UI_ROUND_CLEAR;
                return arcade_vacation_place() == ARCADE_PLACE_VOLLEYBALL ? ARCADE_UI_NONE : ARCADE_UI_TRANSITION;
            /* The game's own Hopping and blackjack table, once under way. */
            case VAC_HOP: return vac.hop_started ? ARCADE_UI_NONE : ARCADE_UI_TRANSITION;
            case VAC_TABLE: return vac.dealt ? ARCADE_UI_NONE : ARCADE_UI_TRANSITION;
            case VAC_HOP_SCORE: return ARCADE_UI_BONUS_HOPPING;
            case VAC_BET: return ARCADE_UI_BONUS_BET;
            case VAC_PAYOUT: return ARCADE_UI_BONUS_PAYOUT;
            default: return ARCADE_UI_TRANSITION;
            }
        }
        /* Between the picks or a won round and the next match: black, so
           the title's exit and the main menu never show. */
        if (scene != SCENE_MATCH) return game_select() ? ARCADE_UI_NONE : ARCADE_UI_TRANSITION;
        if (result_taken) return ARCADE_UI_ROUND_CLEAR;
        if (ui_screen == ARCADE_UI_ROUND_INTRO && ui_frame >= ROUND_INTRO_FRAMES) return ARCADE_UI_MATCH;
        if (ui_screen == ARCADE_UI_MATCH) return ARCADE_UI_MATCH;
        return ARCADE_UI_ROUND_INTRO;
    case ARCADE_CONTINUE:
        return ARCADE_UI_CONTINUE;
    case ARCADE_NAME_ENTRY:
        return arcade_run_wants_name(&run, &progress.scores) ? ARCADE_UI_NAME_ENTRY : ARCADE_UI_GAME_OVER;
    default:
        return ARCADE_UI_NONE;
    }
}

/* Game sound is muted while TRANSITION covers a run's loads: the menus
   walked after the picks (their clicks), the map talk answered and the
   jumps between places. The host output only: the game's buffers keep
   their clocks, so music and voices go on in step once it lifts. */
static void transition_mute(bool mute)
{
    static bool muted;
    static uint32_t plays;

    if (mute == muted) return;
    muted = mute;
    recomp_dsound_service_adapter_set_muted(mute ? 1 : 0);
    if (mute) {
        plays = recomp_dsound_service_adapter_muted_plays();
    } else {
        fprintf(stderr, "[arcade] sound back on; %u sound plays muted under the transition\n",
                (unsigned)(recomp_dsound_service_adapter_muted_plays() - plays));
    }
}

static void show(uint8_t scene)
{
    ArcadeUiView view;
    const ArcadeUiScreen screen = pick_screen(scene);

    if (run.state != ARCADE_ATTRACT) attract_frame = 0u;
    if (screen != ui_screen && run.state != ARCADE_ATTRACT) {
        /* For scripted runs: which arcade screen is up (arcade_ui.h order). */
        static const char *const names[ARCADE_UI_SCREEN_COUNT] = {
            "none", "title", "high scores", "unlocks", "pick girl", "pick partner", "round intro", "match",
            "round clear", "continue", "hopping bonus", "casino bet", "casino payout", "name entry", "game over",
            "operator", "transition", "lesson", "lesson", "lesson", "lesson", "pick run", "credits", "rating"};

        fprintf(stderr, "[arcade] screen %s\n", screen < ARCADE_UI_SCREEN_COUNT ? names[screen] : "?");
    }
    ui_frame = screen == ui_screen ? ui_frame + 1u : 0u;
    ui_screen = screen;
    transition_mute(run.state == ARCADE_MATCH && screen == ARCADE_UI_TRANSITION);
    if (screen == ARCADE_UI_NONE) {
        recomp_canvas_clear(&canvas);
        recomp_overlay_canvas_publish(&canvas);
        if (run.state == ARCADE_ATTRACT) {
            /* A movie is playing: nothing over it at all. */
            RecompOverlayText text;
            recomp_overlay_clear(&text);
            recomp_overlay_publish(&text);
        } else {
            show_text(scene);
        }
        return;
    }

    arcade_ui_view_init(&view);
    view.screen = screen;
    view.frame = ui_frame;
    view.credits = coins.credits;
    view.coins = coins.coins;
    view.coins_per_credit = config.coins_per_credit;
    view.free_play = config.free_play;
    view.girl = run.girl;
    view.partner = run.partner;
    if (screen == ARCADE_UI_PICK_GIRL || screen == ARCADE_UI_PICK_PARTNER || screen == ARCADE_UI_PICK_RUN) {
        view.girl = picked_girl;
        view.partner = ARCADE_NO_GIRL;
        view.cursor = pick_step == PICK_RUN ? pick_rounds : pick_cursor;
        if (pick_step == PICK_RUN) view.partner = picked_partner;
        view.runs_offered = config.runs_offered;
        view.seconds_total = PICK_SECONDS;
        view.seconds_left = pick_seconds_left();
        /* Over the title the turning island shows through; the main menu
           (the fallback) is covered. */
        view.cover = scene != SCENE_TITLE;
        view.ratings_known = girl_ratings(pick_cursor, view.rating);
    }
    if (cast.valid) {
        view.opponent[0] = cast.girl[0];
        view.opponent[1] = cast.girl[1];
    }
    view.round = run.round;
    view.points_to_win = arcade_run_round(&run, &config)->points_to_win;
    view.score = run.score;
    view.scores = &progress.scores;
    view.wardrobe = &progress.wardrobe;
    view.suits_won = run.awarded_count;
    view.continues = run.continues;
    view.unlocked_by = (const char (*)[ARCADE_NAME_LENGTH])progress.unlocked_by;
    view.catalog = &catalog;
    view.unlock_girl = unlock_girl;
    view.config = &config;
    view.total_coins = progress.total_coins;
    view.total_runs = progress.total_runs;
    view.total_clears = progress.total_clears;
    view.name = &run.name;
    view.rank = arcade_high_score_rank(&progress.scores, run.score);
    view.cleared = run.rounds != 0u && arcade_run_cleared(&run) >= run.rounds;
    view.rounds = run.state == ARCADE_ATTRACT ? config.rounds : run.rounds;
    if (screen == ARCADE_UI_ROUND_CLEAR) {
        /* The rules have moved on to the next round already. */
        view.round = run.round != 0u ? (uint8_t)(run.round - 1u) : 0u;
        view.prize = last_prize;
        view.new_suit = last_award;
    }
    if (screen == ARCADE_UI_CREDITS || (screen == ARCADE_UI_HIGH_SCORES && finale_scores_frames > 0u)) {
        /* The recap card shows the run just played, which is reset by now.
           Over the held shore shot; covered if the game left the match. */
        view.score = finale.score;
        view.girl = finale.girl;
        view.partner = finale.partner;
        view.rounds = finale.rounds;
        view.round = finale.round;
        view.suits_won = finale.awarded_count;
        view.continues = finale.continues;
        view.highlight = finale_rank;
        view.cleared = true;
        view.cover = !finale_holding;
    }
    if (run.state == ARCADE_ATTRACT && ((config.clean_attract && (scene == SCENE_ATTRACT_MOVIE || demo_is_movie(scene))) ||
                                        (!config.attract_demo && scene == SCENE_ATTRACT))) {
        view.cover = true;
    }
    if (screen == ARCADE_UI_OPERATOR) {
        view.cursor = operator_row;
        view.cover = true;
    }
    if (screen == ARCADE_UI_RATING) view.cover = true; /* on plain black */
    if (recomp_arcade_vacation_base() && scene == SCENE_ISLAND) {
        /* Off the court and the game's own bonus screens, arcade screens
           stand on a backdrop in place of the map and places behind. */
        view.backdrop = arcade_vacation_place() != ARCADE_PLACE_VOLLEYBALL && screen != ARCADE_UI_BONUS_PAYOUT;
        view.nice_points = vac.hop_points;
        view.clear_points = ARCADE_HOPPING_CLEAR_POINTS;
        view.fell = vac.hop_fell;
        view.casino = ARCADE_UI_BLACKJACK;
        view.bet = vac.stake;
        view.payout = vac.payout;
        view.hands = vac.hands;
        view.hand = vac.hand;
        view.bonus_total = vac.bonus_total;
        if (screen == ARCADE_UI_BONUS_BET) {
            view.cursor = vac.bet_cursor;
            view.seconds_total = BET_SECONDS;
            view.seconds_left = (uint8_t)(vac.frames >= BET_SECONDS * FPS ? 0u : (BET_SECONDS * FPS - vac.frames + FPS - 1u) / FPS);
        }
    }
    if ((screen == ARCADE_UI_NAME_ENTRY || screen == ARCADE_UI_CREDITS ||
         (screen == ARCADE_UI_HIGH_SCORES && finale_scores_frames > 0u)) && !finale_holding) {
        view.backdrop = true; /* no girl behind the end screens: the shore shot or this */
    }
    if (screen == ARCADE_UI_CONTINUE) {
        view.over_results = recomp_arcade_vacation_base() && scene == SCENE_ISLAND &&
                            arcade_vacation_place() == ARCADE_PLACE_VOLLEYBALL;
        view.seconds_left = (uint8_t)((run.continue_frames_left + FPS - 1u) / FPS);
        view.seconds_total = config.continue_seconds;
    }
    arcade_ui_draw(&view, &canvas);
    recomp_overlay_canvas_publish(&canvas);

    /* The text overlay steps aside for the canvas. */
    RecompOverlayText text;
    recomp_overlay_clear(&text);
    recomp_overlay_publish(&text);
}

/* ---- Frame -------------------------------------------------------------------- */

/* RECOMP_ARCADE_COIN_FILE names a file whose appearance counts as one coin:
   arcade mode removes it and holds the coin switch closed for that frame.
   Scripted runs use it, since the coin key needs the focused window. */
static bool coin_file(void)
{
    static const char *path;
    static bool read;
    FILE *file;

    if (!read) {
        const char *value = getenv("RECOMP_ARCADE_COIN_FILE");

        read = true;
        path = value != NULL && value[0] != '\0' ? value : NULL;
    }
    if (path == NULL || (frames % 4u) != 0u || (file = fopen(path, "rb")) == NULL) return false;
    fclose(file);
    remove(path);
    fprintf(stderr, "[arcade] coin from %s\n", path);
    return true;
}

static void name_entry(void)
{
    if (!arcade_run_wants_name(&run, &progress.scores)) {
        /* Not a high score and no first unlock: GAME OVER for 15 s (A or START sooner), then
           end the run. */
        if (++results_frames >= GAME_OVER_FRAMES || pressed_a || (pressed_buttons & BUTTON_START) != 0u) {
            run.name.done = true;
        }
    } else {
        if (pressed_buttons & BUTTON_UP) arcade_name_input(&run.name, ARCADE_NAME_UP);
        if (pressed_buttons & BUTTON_DOWN) arcade_name_input(&run.name, ARCADE_NAME_DOWN);
        if (pressed_a || (pressed_buttons & BUTTON_START)) arcade_name_input(&run.name, ARCADE_NAME_CONFIRM);
        if (pressed_b) arcade_name_input(&run.name, ARCADE_NAME_BACK);
    }
    if (run.name.done && !answered) {
        const bool cleared = run.rounds != 0u && arcade_run_cleared(&run) >= run.rounds;

        if (arcade_run_wants_name(&run, &progress.scores)) arcade_run_sign_unlocks(&run, progress.unlocked_by);
        if (cleared) finale = run;
        const int rank = arcade_run_finish(&run, &progress.scores);

        fprintf(stderr, "[arcade] run over, rank %d\n", rank);
        save_progress();
        if (cleared) {
            /* The winner has signed and may walk away: the credits roll on
               their own, then the scores. The results stay up behind them
               (not the title, whose attract movie would play its sound)
               until the finale ends. */
            finale_rank = rank;
            finale_frames = arcade_ui_credits_frames();
            finale_scores_frames = 0u;
        } else {
            end_visit();
        }
    }
}

/* The run's menus, walked for the player: only their own team's picks on
   character select are theirs. The main menu's cursor is held on
   EXHIBITION, so a run never reaches Zack Island, and the player cannot
   back out to the title. */
static void walk_menus(void)
{
    switch (mem8(MENU_SCREEN)) {
    case MENU_SCREEN_MAIN: {
        const uint16_t cursor = *recomp_memory_u16(MAIN_MENU_CURSOR);

        if (cursor < MAIN_MENU_EXHIBITION) auto_buttons = BUTTON_DOWN;
        else if (cursor > MAIN_MENU_EXHIBITION) auto_buttons = BUTTON_UP;
        else auto_a = true;
        break;
    }
    case MENU_SCREEN_EXHIBITION_SETUP:
        if (mem8(SETUP_CURSOR) != 0u) auto_buttons = BUTTON_UP;
        else auto_a = true;
        break;
    case MENU_SCREEN_CHARACTER_SELECT:
        if (mem8(CHARACTER_SELECT + CHARACTER_SELECT_STEP) == CHARACTER_SELECT_STEP_COURT) {
            if (menu_idle()) {
                take_team();
                start_round();
            }
        } else if (mem8(CHARACTER_SELECT + CHARACTER_SELECT_PICKS_DONE) < PLAYER_PICKS) {
            hide = HIDE_NONE;
        } else {
            auto_a = true;
        }
        break;
    default:
        break;
    }
}

/* The operator menu: up/down pick a row, left/right change it, A or START
   on a reset row does it, on DONE saves the settings and closes. F2 again
   closes it too (and saves). The game sees no buttons meanwhile. */
static void operator_menu(void)
{
    const bool service = service_pressed;
    const bool confirm = pressed_a || (pressed_buttons & BUTTON_START) != 0u;

    hide = HIDE_ALL;
    if (pressed_buttons & BUTTON_UP) operator_row = (uint8_t)((operator_row + ARCADE_UI_OP_ROWS - 1u) % ARCADE_UI_OP_ROWS);
    if (pressed_buttons & BUTTON_DOWN) operator_row = (uint8_t)((operator_row + 1u) % ARCADE_UI_OP_ROWS);
    if (pressed_buttons & BUTTON_LEFT) arcade_ui_operator_change(&config, operator_row, -1);
    if (pressed_buttons & BUTTON_RIGHT) arcade_ui_operator_change(&config, operator_row, 1);
    if (confirm && operator_row == ARCADE_UI_OP_RESET_SCORES) {
        memset(&progress.scores, 0, sizeof progress.scores);
        fprintf(stderr, "[arcade] operator: high scores cleared\n");
    }
    if (confirm && operator_row == ARCADE_UI_OP_RESET_UNLOCKS) {
        memset(&progress.wardrobe, 0, sizeof progress.wardrobe);
        memset(progress.unlocked_by, 0, sizeof progress.unlocked_by);
        fprintf(stderr, "[arcade] operator: unlocks cleared\n");
    }
    if (service || pressed_b || (confirm && operator_row == ARCADE_UI_OP_DONE)) {
        arcade_settings_store(&progress.settings, &config);
        save_progress();
        operator_open = false;
        attract_frame = 0u;
        fprintf(stderr, "[arcade] operator settings saved\n");
    }
}

void recomp_arcade_frame(void)
{
    uint8_t scene;

    arcade_vacation_frame();
    if (!recomp_arcade_enabled() || !prepare()) {
        hide = HIDE_NONE;
        return;
    }
    ++frames;
    read_edges();
    auto_buttons = 0u;
    auto_a = false;
    auto_b = false;
    auto_x = false;
    scene = mem8(SCENE);
    if (arcade_coin_sample(&coins, &config, recomp_input_host_key(RECOMP_INPUT_HOST_KEY_COIN) || coin_file(),
                           frames * (1000u / FPS))) {
        save_progress();
        /* Free play: the coin button starts a run as START does, so a
           cabinet's coin switch still works as a button. */
        if (config.free_play) pressed_buttons |= BUTTON_START;
    }
    merge_wardrobe();
    if (coins.credits != progress.credits || coins.coins != progress.coins) {
        save_progress(); /* a credit spent on a run or a continue: keep the rest */
    }
    store_answer();
    /* Once answered, the results' wait can stick (seen at 1200 from the
       second results of a session on): keep it at 0 until they close, in
       every state, so GAME OVER's quit is not left waiting either. */
    if (answered && scene == SCENE_MATCH && (int32_t)*recomp_memory_u32(RESULTS_WAIT) > 0) {
        *recomp_memory_u32(RESULTS_WAIT) = 0u;
    }
    menu_frames = scene == SCENE_MENU ? menu_frames + 1u : 0u;
    {
        const bool down = recomp_input_host_key(RECOMP_INPUT_HOST_KEY_SERVICE);

        service_pressed = down && !service_held;
        service_held = down;
    }
    if (run.state == ARCADE_ATTRACT && (finale_frames > 0u || finale_scores_frames > 0u)) {
        /* START or A skips the rest (a coin still credits as usual, and on
           free play counts as START), so the cabinet is never held by
           someone else's credits. */
        const bool skip = (pressed_buttons & BUTTON_START) != 0u || pressed_a;

        hide = HIDE_ALL;
        if (finale_frames > 0u) {
            if (skip) {
                finale_frames = 0u;
            } else if (--finale_frames == 0u) {
                finale_scores_frames = ATTRACT_SCORES_FRAMES;
            }
        } else if (skip || --finale_scores_frames == 0u) {
            finale_scores_frames = 0u;
        }
        if (finale_frames == 0u && finale_scores_frames == 0u) {
            if (recomp_arcade_vacation_base()) end_visit(); /* on to the title */
            else if (!answered) answer_results(RESULTS_QUIT);
        } else {
            hold_results();
        }
        mask_results(scene == SCENE_MATCH);
        show(scene);
        return;
    }
    finale_shot(scene == SCENE_MATCH &&
                ((run.state == ARCADE_NAME_ENTRY && run.rounds != 0u && arcade_run_cleared(&run) >= run.rounds) ||
                 (run.state == ARCADE_ATTRACT && (finale_frames > 0u || finale_scores_frames > 0u))));
    watch_movie();
    if (scene != rating_scene) {
        if (rating_scene != 0xFFu && run.state == ARCADE_ATTRACT && scene == SCENE_TITLE) {
            rating_frames = RATING_PAGE_FRAMES;
        }
        rating_scene = scene;
    }
    if (rating_frames > 0u && (run.state != ARCADE_ATTRACT || --rating_frames == 0u)) rating_frames = 0u;
    if (operator_open) {
        operator_menu();
        show(scene);
        return;
    }
    if (run.state == ARCADE_ATTRACT && service_pressed) {
        operator_open = true;
        operator_row = 0u;
        hide = HIDE_ALL;
        show(scene);
        return;
    }

    if (vac.step == VAC_LEAVE && scene == SCENE_TITLE) vac_go(VAC_OFF);
    if (recomp_arcade_vacation_base() && vac.step != VAC_OFF && scene == SCENE_ISLAND) {
        vac_island();
        show(scene);
        return;
    }

    switch (run.state) {
    case ARCADE_ATTRACT:
        /* Without a credit A leaves the title as START does, so hide every
           button. With one, START leaves the movie or demo for the title,
           and on the title it opens the picker over the turning island
           instead of the game's menus. */
        /* Without a credit START still skips the movies and the CPU demo
           to the island (the game's own skip); on the island it does
           nothing but bring back the plain coin page (see attract_page). */
        hide = arcade_has_credit(&coins, &config) ? HIDE_NONE
             : scene == SCENE_ATTRACT_MOVIE || scene == SCENE_ATTRACT ? HIDE_ALL_BUT_START
                                                                      : HIDE_ALL;
        if (scene != SCENE_MATCH) answered = false; /* the last run's results are gone */
        if (scene == SCENE_TITLE && !arcade_has_credit(&coins, &config) && (pressed_buttons & BUTTON_START) != 0u) {
            attract_skip = true;
        }
        if (scene == SCENE_ATTRACT_MOVIE && (pressed_buttons & BUTTON_START) != 0u) {
            movie_skip_frames = MOVIE_SKIP_FRAMES;
        }
        if ((config.clean_attract && (scene == SCENE_ATTRACT_MOVIE || demo_is_movie(scene))) ||
            (!config.attract_demo && scene == SCENE_ATTRACT)) {
            /* Clean attract: the game's own START skip (auto presses are
               pulsed) passes over the attract movie (on to the CPU demo)
               and, when switched off, the demo (back to the island); the
               overlay covers the frames before it lands. */
            hide = HIDE_ALL;
            auto_buttons = BUTTON_START;
        }
        if (movie_skip_frames > 0u) {
            --movie_skip_frames;
            if (scene == SCENE_TITLE) movie_skip_frames = 0u;
            else if (scene == SCENE_ATTRACT) auto_buttons = BUTTON_START;
        }
        if (scene == SCENE_TITLE && hide == HIDE_NONE && !game_select()) {
            hide = HIDE_ALL;
            if ((pressed_buttons & BUTTON_START) != 0u && arcade_run_start(&run, &coins, &config)) {
                begin_pick();
                ++progress.total_runs;
                save_progress();
            }
        } else if (scene == SCENE_MENU) {
            /* After GAME OVER the results quit to the main menu: back out to
               the title, under the cover. Coins and credits are untouched;
               a new run starts from the title with START. */
            hide = HIDE_ALL;
            if (game_select() && arcade_run_start(&run, &coins, &config)) {
                begin_pick(); /* the old walk through the game's menus */
                ++progress.total_runs;
                save_progress();
            } else if (!game_select() && menu_frames >= MENU_SETTLE_FRAMES && menu_idle()) {
                auto_b = true;
            }
        }
        break;
    case ARCADE_SELECT:
        hide = HIDE_ALL;
        if (scene == SCENE_TITLE) {
            if (game_select()) {
                auto_buttons = BUTTON_START; /* back on the title: the run's credit still holds */
            } else {
                hold_title();
                pick_team();
            }
        } else if (scene == SCENE_MENU) {
            if (game_select()) walk_menus();
            else pick_team();
        }
        break;
    case ARCADE_MATCH:
        if (scene == SCENE_TITLE) {
            /* Picked on the title: leave it for the menus as START would;
               the round starts from the main menu under the transition. */
            hide = HIDE_ALL;
            leave_title();
        } else if (scene == SCENE_MENU && recomp_arcade_vacation_base()) {
            vac_menus();
        } else if (scene == SCENE_MENU) {
            hide = HIDE_ALL;
            result_taken = false;
            answered = false;
            if (!match_asked && menu_frames >= MENU_SETTLE_FRAMES && menu_idle()) {
                /* Leaving the title marks every slot as a person, which
                   pauses round 1 asking for controllers: write ours again. */
                if (!game_select()) set_people();
                start_round();
            }
        } else if (scene == SCENE_MATCH) {
            match_asked = false;
            if (!result_taken) {
                /* Play, but START and BACK would open the pause menu, whose
                   quit option leaves the run: the cabinet has no way out. */
                hide = HIDE_START;
                set_points();
                if (*recomp_memory_u32(RESULTS_OPEN) != 0u && mem8(MATCH_OVER) == 0u &&
                    (mem8(TEAM_WON) != 0u || mem8(TEAM_WON + 1u) != 0u)) {
                    hide = HIDE_ALL;
                    take_result();
                }
            } else if (run.state == ARCADE_MATCH) {
                /* Won: show the results, then on to the next round. */
                hide = HIDE_ALL;
                if (answered) {
                    /* From round 2 on the results wait can stick at 1200
                       after the answer; keep it at 0 until they close. */
                    if ((int32_t)*recomp_memory_u32(RESULTS_WAIT) > 0) *recomp_memory_u32(RESULTS_WAIT) = 0u;
                } else if (++results_frames >= RESULTS_SHOW_FRAMES) {
                    answer_results(RESULTS_CHARACTER_SELECT);
                } else {
                    hold_results();
                }
            }
        }
        break;
    case ARCADE_CONTINUE:
        hide = HIDE_ALL;
        hold_results();
        if (!answered) {
            arcade_run_continue_frame(&run, &coins, &config, (pressed_buttons & BUTTON_START) != 0u);
        }
        if (run.state == ARCADE_MATCH) {
            answer_results(RESULTS_CHARACTER_SELECT); /* retry the round */
        }
        results_frames = 0;
        break;
    case ARCADE_NAME_ENTRY:
        hide = HIDE_ALL;
        hold_results();
        name_entry();
        break;
    default:
        hide = HIDE_ALL;
        break;
    }
    mask_results(scene == SCENE_MATCH && result_taken);
    show(scene);
}
#else
void recomp_arcade_set_source(RecompInputSampleSource source) { (void)source; }
bool recomp_arcade_sample(uint32_t port, RecompInputGamepad *gamepad)
{
    (void)port;
    (void)gamepad;
    return false;
}
void recomp_arcade_frame(void) {}
#endif
