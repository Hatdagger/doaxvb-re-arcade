/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "arcade_ui.h"

#include <stdio.h>
#include <string.h>

static int failures;
static RecompCanvas canvas;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "arcade ui test failed: %s\n", what);
        ++failures;
    }
}

/* True when some text item on the canvas reads exactly `wanted`. */
static bool shows(const char *wanted)
{
    for (uint32_t i = 0u; i < canvas.count; ++i) {
        if (canvas.item[i].kind == RECOMP_CANVAS_TEXT && strcmp(recomp_canvas_text(&canvas, &canvas.item[i]), wanted) == 0) {
            return true;
        }
    }
    return false;
}

static unsigned clip_depth_at_end(void)
{
    int depth = 0;
    for (uint32_t i = 0u; i < canvas.count; ++i) {
        if (canvas.item[i].kind == RECOMP_CANVAS_CLIP) depth += canvas.item[i].w > 0.0f ? 1 : -1;
        if (depth < 0) return 99u;
    }
    return (unsigned)depth;
}

int main(void)
{
    char number[16];
    arcade_ui_format_number(number, 0u);
    check(strcmp(number, "0") == 0, "zero formats as 0");
    arcade_ui_format_number(number, 1840000u);
    check(strcmp(number, "1,840,000") == 0, "thousands are grouped");
    arcade_ui_format_number(number, 4294967295u);
    check(strcmp(number, "4,294,967,295") == 0, "the largest score fits");

    /* The row runs Kasumi, Hitomi, Helena, Leifang, Christie, Lisa, Tina, Ayane. */
    check(arcade_ui_pick_girl_at(0u) == 1u && arcade_ui_pick_girl_at(7u) == 4u, "the row is in character select order");
    check(arcade_ui_pick_slot_of(6u) == 5u, "Lisa sits in the sixth slot");
    check(arcade_ui_pick_move(1u, 1, ARCADE_NO_GIRL) == 5u, "right of Kasumi is Hitomi");
    check(arcade_ui_pick_move(1u, 1, 5u) == 2u, "the pick cursor skips the taken girl");
    check(arcade_ui_pick_move(1u, -1, ARCADE_NO_GIRL) == 4u, "the pick cursor wraps left to Ayane");
    check(arcade_ui_pick_move(4u, 1, 1u) == 5u, "the pick cursor wraps right past the taken girl");

    check(arcade_ui_bet_step(0u, 1, 615000u) == 62000u, "a bet step is a tenth of the score, rounded");
    check(arcade_ui_bet_step(600000u, 1, 615000u) == 615000u, "a bet stops at the score");
    check(arcade_ui_bet_step(500u, -1, 615000u) == 0u, "a bet stops at zero");
    check(arcade_ui_bet_step(0u, 1, 3000u) == 1000u, "small scores bet in steps of 1,000");
    check(arcade_ui_bet_step(0u, 1, 0u) == 0u, "no score, no bet");

    ArcadeConfig config;
    arcade_config_default(&config);
    ArcadeHighScores scores;
    memset(&scores, 0, sizeof scores);
    ArcadeHighScore best = {"KAS", 1u, 5u, ARCADE_ROUNDS, 1840000u, ARCADE_ROUNDS};
    arcade_high_score_insert(&scores, &best);
    ArcadeWardrobe wardrobe;
    ArcadeSuitCatalog catalog;
    memset(&wardrobe, 0, sizeof wardrobe);
    memset(&catalog, 0, sizeof catalog);
    for (unsigned id = 1u; id < 200u; ++id) catalog.wear[id] = 0xFFu;
    wardrobe.owned[3] = 0x02u;
    ArcadeNameEntry name;
    arcade_name_begin(&name);

    ArcadeUiView view;
    arcade_ui_view_init(&view);
    view.config = &config;
    view.scores = &scores;
    view.wardrobe = &wardrobe;
    view.catalog = &catalog;
    view.name = &name;
    view.girl = 1u;
    view.partner = 5u;
    view.opponent[0] = 6u;
    view.opponent[1] = 7u;
    view.score = 615000u;
    view.prize = 70000u;
    view.new_suit = 3u;
    view.rank = 2;
    view.bet = 62000u;
    view.nice_points = 900u;
    view.clear_points = 3900u;
    view.seconds_left = 8u;
    view.seconds_total = 10u;
    view.points_to_win = 9u;
    view.round = 4u;

    /* Every screen, at several moments of its animation, fits the canvas,
       keeps its clips balanced and stays within sight. */
    for (int screen = ARCADE_UI_NONE; screen < ARCADE_UI_SCREEN_COUNT; ++screen) {
        for (uint32_t frame = 0u; frame < 2000u; frame += 97u) {
            view.screen = (ArcadeUiScreen)screen;
            view.frame = frame;
            arcade_ui_draw(&view, &canvas);
            check(canvas.count < RECOMP_CANVAS_MAX_ITEMS, "a screen fits the canvas");
            check(canvas.text_used < RECOMP_CANVAS_TEXT_BYTES, "a screen's text fits the canvas");
            check(clip_depth_at_end() == 0u, "clips are balanced");
            for (uint32_t i = 0u; i < canvas.count; ++i) {
                const RecompCanvasItem *it = &canvas.item[i];
                /* Screens slide in; once settled their text is in sight. */
                if (it->kind != RECOMP_CANVAS_TEXT || frame < 120u) continue;
                check(it->y > -60.0f && it->y < 480.0f && it->x > -100.0f && it->x < 740.0f, "text stays on screen");
            }
        }
        /* The title blinks its only item, so it may be empty on a frame. */
        check(screen == ARCADE_UI_NONE || screen == ARCADE_UI_TITLE || canvas.count != 0u, "every screen draws something");
    }

    /* The attract screens ask for a coin, or START once there is a credit;
       never a press-start prompt without a credit. */
    view.screen = ARCADE_UI_TITLE;
    view.frame = 72u;
    arcade_ui_draw(&view, &canvas);
    check(shows("INSERT COIN") && !shows("PUSH START"), "no credit: INSERT COIN");
    check(canvas.count == 1u, "the title shows the coin prompt and nothing else");
    view.frame = 36u;
    arcade_ui_draw(&view, &canvas);
    check(canvas.count == 0u, "the coin prompt blinks");
    view.frame = 72u;
    view.credits = 2u;
    arcade_ui_draw(&view, &canvas);
    check(shows("PUSH START") && !shows("INSERT COIN"), "a credit: PUSH START");
    view.screen = ARCADE_UI_CONTINUE;
    view.free_play = true;
    arcade_ui_draw(&view, &canvas);
    check(shows("FREE PLAY"), "free play is shown");
    view.free_play = false;
    view.credits = 0u;

    view.screen = ARCADE_UI_HIGH_SCORES;
    view.frame = 600u;
    arcade_ui_draw(&view, &canvas);
    check(shows("KAS") && shows("Kasumi & Hitomi") && shows("ALL 8") && shows("1,840,000"), "a high score row");

    view.screen = ARCADE_UI_UNLOCKS;
    view.unlock_girl = 1u;
    arcade_ui_draw(&view, &canvas);
    check(shows("1 / 199"), "the unlock grid counts her suits");

    view.screen = ARCADE_UI_PICK_PARTNER;
    view.cursor = 5u;
    arcade_ui_draw(&view, &canvas);
    check(shows("CHOOSE YOUR PARTNER") && shows("Hitomi") && shows("YOU"), "the partner pick marks the player's girl");
    check(shows("PROFILE") && shows("Ratings to come") && shows("?"), "ratings not read yet show as unknown");
    const uint8_t ratings[ARCADE_UI_STATS] = {6u, 9u, 2u, 9u};
    memcpy(view.rating, ratings, sizeof ratings);
    view.ratings_known = true;
    arcade_ui_draw(&view, &canvas);
    check(shows("Strong: Serve") && shows("Weak: Reach"), "the profile names her best and worst");
    unsigned top = 99u, worst = 99u;
    arcade_ui_profile_extremes(ratings, &top, &worst);
    check(top == ARCADE_UI_SERVE && worst == ARCADE_UI_REACH, "a tie goes to the first stat");
    view.ratings_known = false;

    view.screen = ARCADE_UI_MATCH;
    arcade_ui_draw(&view, &canvas);
    check(shows("615,000") && shows("R5/8"), "the match shows the score and the round");
    for (uint32_t i = 0u; i < canvas.count; ++i) check(canvas.item[i].kind == RECOMP_CANVAS_TEXT, "the match tag has no backing");

    view.screen = ARCADE_UI_ROUND_INTRO;
    view.frame = 60u;
    arcade_ui_draw(&view, &canvas);
    check(shows("ROUND 5") && shows("FIRST TO 9 POINTS") && shows("VS  Lisa & Christie"), "the round intro");
    view.round = ARCADE_ROUNDS - 1u;
    arcade_ui_draw(&view, &canvas);
    check(shows("FINAL ROUND"), "the last round is the final round");
    view.round = 4u;

    view.screen = ARCADE_UI_ROUND_CLEAR;
    view.frame = 600u;
    arcade_ui_draw(&view, &canvas);
    check(shows("+70,000") && shows("615,000") && shows("NEW SWIMSUIT No.3 for Kasumi & Hitomi"),
        "a round clear counts up to its prize");
    for (uint32_t i = 0u; i < canvas.count; ++i) {
        const RecompCanvasItem *it = &canvas.item[i];
        const float bottom = it->kind == RECOMP_CANVAS_TEXT ? it->y + it->size : it->y + it->h;
        check(it->y >= 280.0f && bottom <= 420.0f, "a round clear covers the score panel, not the subtitles");
    }

    view.screen = ARCADE_UI_CONTINUE;
    view.frame = 600u;
    arcade_ui_draw(&view, &canvas);
    check(shows("CONTINUE?") && shows("8"), "the continue countdown");

    view.screen = ARCADE_UI_BONUS_HOPPING;
    view.fell = true;
    arcade_ui_draw(&view, &canvas);
    check(shows("+900") && shows("FELL IN! NICE POINTS KEPT"), "a fall keeps only the Nice Points");
    view.fell = false;
    arcade_ui_draw(&view, &canvas);
    check(shows("+4,800"), "a cleared course adds the Clear Points");

    view.screen = ARCADE_UI_BONUS_BET;
    arcade_ui_draw(&view, &canvas);
    check(shows("ALL ON ONE HAND") && shows("SPLIT INTO THREE") && shows("A LOSS NEVER COSTS YOUR SCORE"),
        "the casino offers one hand or three");
    {
        const uint32_t was = view.score;
        view.score = 600000u;
        arcade_ui_draw(&view, &canvas);
        check(shows("600,000") && shows("200,000 x3"), "the stake is the score, whole or in thirds");
        view.score = was;
    }
    view.screen = ARCADE_UI_BONUS_PAYOUT;
    view.payout = 0u;
    view.hands = 1u;
    arcade_ui_draw(&view, &canvas);
    check(shows("YOUR SCORE IS SAFE") && !shows("BONUS SO FAR"), "a lost hand keeps the score");
    view.hands = 3u;
    view.hand = 2u;
    view.payout = 200000u;
    view.bonus_total = 200000u;
    view.frame = 200u;
    arcade_ui_draw(&view, &canvas);
    check(shows("HAND 2 / 3") && shows("BONUS SO FAR") && shows("+200,000"), "a split hand shows its count and total");
    view.hands = 0u;
    view.hand = 0u;

    view.screen = ARCADE_UI_NAME_ENTRY;
    view.cleared = true;
    arcade_ui_draw(&view, &canvas);
    check(shows("CONGRATULATIONS!") && shows("RANK 3") && shows("A"), "name entry");

    view.screen = ARCADE_UI_TRANSITION;
    view.frame = 0u;
    arcade_ui_draw(&view, &canvas);
    check(canvas.count == 1u && (canvas.item[0].argb >> 24) == 0u, "a transition starts clear");
    view.frame = 30u;
    arcade_ui_draw(&view, &canvas);
    check(canvas.item[0].argb == 0xFF000000u && (canvas.item[0].flags & RECOMP_CANVAS_FULL_WIDTH) != 0u,
        "a transition holds opaque black over the whole window");

    /* How to Play: four lessons, each titled, its text inside the panel
       and clear of the coin prompt once it has settled. */
    static const char *const topics[ARCADE_UI_LESSONS] = {"SERVING", "RECEIVE & TOSS", "SPIKE & BLOCK",
        "RULES & SCORING"};
    for (unsigned n = 0u; n < ARCADE_UI_LESSONS; ++n) {
        view.screen = (ArcadeUiScreen)(ARCADE_UI_LESSON_SERVE + n);
        check(arcade_ui_lesson_of(view.screen) == n, "a lesson screen knows its lesson");
        for (uint32_t frame = 200u; frame < 1800u; frame += 37u) {
            view.frame = frame;
            arcade_ui_draw(&view, &canvas);
            check(shows("HOW TO PLAY") && shows(topics[n]), "a lesson is titled");
            for (uint32_t i = 0u; i < canvas.count; ++i) {
                const RecompCanvasItem *it = &canvas.item[i];
                if (it->kind != RECOMP_CANVAS_TEXT || it->y < 40.0f) continue;
                check(it->y < 420.0f || it->y >= 430.0f, "lesson text stays in the panel");
            }
        }
    }
    check(arcade_ui_lesson_of(ARCADE_UI_TITLE) == ARCADE_UI_LESSONS, "the title is no lesson");
    view.screen = ARCADE_UI_LESSON_SERVE;
    view.frame = 72u;
    arcade_ui_draw(&view, &canvas);
    check(shows("JUMP SERVE") && shows("UNDERHAND") && shows("OVERHAND"), "the three serves");

    /* The pick screen shows the girl under the cursor as a big 4:5 portrait,
       left of the profile. */
    {
        const ArcadeUiScreen was_screen = view.screen;
        const uint8_t was_cursor = view.cursor;
        view.screen = ARCADE_UI_PICK_GIRL;
        view.cursor = 2u;
        view.frame = 120u;
        arcade_ui_draw(&view, &canvas);
        bool big = false;
        for (uint32_t i = 0u; i < canvas.count; ++i) {
            const RecompCanvasItem *it = &canvas.item[i];
            if (it->kind == RECOMP_CANVAS_SPRITE && it->sprite == RECOMP_CANVAS_SPRITE_GIRL && it->index == 2u &&
                it->w >= 180.0f && it->h * 4.0f == it->w * 5.0f && it->x + it->w < 430.0f) {
                big = true;
            }
        }
        check(big, "the pick screen shows a big 4:5 portrait left of the profile");
        view.screen = was_screen;
        view.cursor = was_cursor;
    }

    /* Over the CPU demo: a caption in the lower third, no dimming and no
       drawn court, every step shown on some page. */
    static const char *const steps[ARCADE_UI_LESSONS][7] = {
        {"LINE UP", "TOSS", "SERVE", "OVERHAND", "UNDERHAND", "JUMP SERVE", NULL},
        {"RECEIVE", "TOSS", "SET UP A SPIKE", "PLACE THE TOSS", NULL},
        {"SPIKE", "AIM", "FEINT", "BACK ATTACK", "BLOCK", NULL},
        {"RALLY POINT", "SERVE", "NO LINES", "WIN BY TWO", "ROUND CLEAR", NULL},
    };
    view.live = true;
    for (unsigned n = 0u; n < ARCADE_UI_LESSONS; ++n) {
        view.screen = (ArcadeUiScreen)(ARCADE_UI_LESSON_SERVE + n);
        bool seen[8] = {false};
        for (uint32_t frame = 0u; frame < 1200u; frame += 20u) {
            view.frame = frame;
            arcade_ui_draw(&view, &canvas);
            check(shows(topics[n]), "a live lesson is titled");
            for (uint32_t i = 0u; i < canvas.count; ++i) {
                const RecompCanvasItem *it = &canvas.item[i];
                check(it->kind != RECOMP_CANVAS_FILL || (it->h < 70.0f && it->x + it->w <= 480.0f),
                    "a live lesson never dims the match and keeps clear of the demo's logo");
                if (frame >= 30u && it->kind == RECOMP_CANVAS_TEXT) {
                    check(it->y >= 405.0f, "a live lesson stays below the players' feet");
                    check(it->x < 470.0f, "live lesson text stays in its strip, clear of the logo");
                }
            }
            for (unsigned r = 0u; steps[n][r] != NULL; ++r) seen[r] = seen[r] || shows(steps[n][r]);
        }
        for (unsigned r = 0u; steps[n][r] != NULL; ++r) check(seen[r], "a live lesson shows every step");
    }
    view.live = false;

    /* The operator menu shows the run length by name. */
    {
        static ArcadeConfig op;
        arcade_config_default(&op);
        arcade_config_set_rounds(&op, 3u);
        const ArcadeConfig *was = view.config;
        view.config = &op;
        view.screen = ARCADE_UI_OPERATOR;
        view.cursor = ARCADE_UI_OP_RUN_LENGTH;
        arcade_ui_draw(&view, &canvas);
        check(shows("FIXED TRIP") && shows("WEEKEND 3 ROUNDS") && shows("ALL THREE"), "the operator menu shows the run length");
        view.config = was;
    }

    /* The credits roll, then hold the final score to the song's end. */
    view.screen = ARCADE_UI_CREDITS;
    view.girl = 1u;
    view.partner = 5u;
    view.score = 1234000u;
    bool saw_cast = false;
    for (uint32_t frame = 0u; frame < arcade_ui_credits_frames(); frame += 30u) {
        view.frame = frame;
        arcade_ui_draw(&view, &canvas);
        check(canvas.count < RECOMP_CANVAS_MAX_ITEMS / 2u, "the credits keep only what is on screen");
        for (uint32_t i = 0u; i < canvas.count; ++i) {
            const RecompCanvasItem *it = &canvas.item[i];
            if (it->kind == RECOMP_CANVAS_TEXT) check(it->y > -60.0f && it->y < 480.0f, "credit text is on screen");
        }
        saw_cast = saw_cast || shows("Christie");
    }
    check(saw_cast, "the cast rolls by");
    /* The roll stops for the QR codes: the prompt stays put a while. */
    {
        float last_y = -1000.0f;
        unsigned still = 0u, best_still = 0u;
        bool saw_notice = false;
        for (uint32_t frame = 0u; frame < arcade_ui_credits_frames(); frame += 30u) {
            view.frame = frame;
            arcade_ui_draw(&view, &canvas);
            saw_notice = saw_notice || shows("Koei Tecmo Games or Team NINJA.");
            float y = -1000.0f;
            for (uint32_t i = 0u; i < canvas.count; ++i) {
                if (canvas.item[i].kind == RECOMP_CANVAS_TEXT &&
                    strcmp(recomp_canvas_text(&canvas, &canvas.item[i]), "SCAN TO VISIT ON GITHUB") == 0) {
                    y = canvas.item[i].y;
                }
            }
            still = y > -1000.0f && y == last_y ? still + 1u : 0u;
            if (still > best_still) best_still = still;
            last_y = y;
        }
        check(best_still * 30u >= 14u * 60u, "the roll pauses on the QR codes");
        check(saw_notice, "the credits carry the fan project notice");
    }
    check(arcade_ui_credits_frames() > 40u * 60u && arcade_ui_credits_frames() < 120u * 60u, "the roll is about a minute");
    view.frame = 8u * 60u; /* the card leads, right after name entry */
    arcade_ui_draw(&view, &canvas);
    check(shows("FINAL SCORE") && shows("1,234,000") && shows("SWIMSUITS WON") && shows("NONE!") && !shows("STARRING"),
        "the credits open on the run's accomplishments");

    /* The unlock grid lists only what is owned, signed, then what is left. */
    {
        static ArcadeWardrobe wr;
        static ArcadeSuitCatalog cat;
        static char by[ARCADE_SUIT_END][ARCADE_NAME_LENGTH];
        for (uint16_t id = 1u; id <= 20u; ++id) cat.wear[id] = 0xFFu;
        wr.owned[3] = wr.owned[7] = 0xFFu;
        by[3][0] = 'K'; by[3][1] = 'A'; by[3][2] = 'S';
        const ArcadeWardrobe *was_w = view.wardrobe;
        const ArcadeSuitCatalog *was_c = view.catalog;
        view.wardrobe = &wr;
        view.catalog = &cat;
        view.unlocked_by = (const char (*)[ARCADE_NAME_LENGTH])by;
        view.unlock_girl = 1u;
        view.screen = ARCADE_UI_UNLOCKS;
        view.frame = 60u;
        arcade_ui_draw(&view, &canvas);
        check(shows("KAS") && shows("---") && shows("18 MORE TO UNLOCK") && shows("2 / 20"),
            "the unlock grid: owned suits signed, then how many are left");
        view.wardrobe = was_w;
        view.catalog = was_c;
        view.unlocked_by = NULL;
    }
    view.screen = ARCADE_UI_NAME_ENTRY;
    view.rank = -1;
    arcade_ui_draw(&view, &canvas);
    check(shows("SIGN YOUR UNLOCKS"), "a run that did not rank signs its unlocks");

    /* Attract shows no girls: no portraits on any attract page. */
    {
        static const ArcadeUiScreen attract[] = {ARCADE_UI_TITLE, ARCADE_UI_HIGH_SCORES, ARCADE_UI_UNLOCKS,
            ARCADE_UI_LESSON_SERVE, ARCADE_UI_LESSON_PASS, ARCADE_UI_LESSON_SPIKE, ARCADE_UI_LESSON_RULES,
            ARCADE_UI_RATING};
        for (unsigned k = 0u; k < sizeof attract / sizeof attract[0]; ++k) {
            view.screen = attract[k];
            view.frame = 300u;
            arcade_ui_draw(&view, &canvas);
            for (uint32_t i = 0u; i < canvas.count; ++i) {
                check(!(canvas.item[i].kind == RECOMP_CANVAS_SPRITE && canvas.item[i].sprite == RECOMP_CANVAS_SPRITE_GIRL),
                    "no girl portraits in attract");
            }
        }
    }
    view.screen = ARCADE_UI_RATING;
    view.frame = 72u;
    arcade_ui_draw(&view, &canvas);
    check(shows("MATURE 17+") && shows("Gambling") && shows("Mature Sexual Themes") && shows("Nudity") &&
              shows("This fan-made arcade edition has not been rated."),
        "the rating card");

    /* What the game side publishes is what the presenter takes. */
    static RecompCanvas taken;
    recomp_overlay_canvas_publish(&canvas);
    check(recomp_overlay_canvas_pending(), "a published canvas is pending");
    recomp_overlay_canvas_take(&taken);
    check(taken.count == canvas.count && taken.text_used == canvas.text_used &&
              memcmp(taken.item, canvas.item, canvas.count * sizeof canvas.item[0]) == 0,
        "the presenter takes the published canvas");
    recomp_canvas_clear(&canvas);
    recomp_overlay_canvas_publish(&canvas);
    check(!recomp_overlay_canvas_pending(), "an empty canvas is not pending");

    if (failures == 0) printf("arcade ui test passed\n");
    return failures == 0 ? 0 : 1;
}
