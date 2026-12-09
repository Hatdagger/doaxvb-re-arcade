/* Arcade mode's rules on synthetic data; no retail data or generated code. */
#include "arcade_model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "Arcade line %d: %s\n", __LINE__, #c); return 1; } } while (0)

enum { FPS = 60, SHARED_FIRST = 1, SHARED_LAST = 0x130, EXCLUSIVE_FIRST = 0x131 };

/* 304 shared suits and three of her own for each girl, like the game. */
static void make_catalog(ArcadeSuitCatalog *catalog)
{
    memset(catalog, 0, sizeof *catalog);
    for (unsigned suit = SHARED_FIRST; suit <= SHARED_LAST; ++suit) {
        catalog->wear[suit] = 0xFF;
    }
    for (unsigned i = 0; i < ARCADE_GIRLS * 3; ++i) {
        catalog->wear[EXCLUSIVE_FIRST + i] = (uint8_t)(1u << (i / 3));
    }
}

/* Prices like the game's bands: suit n costs n*2000, so 1..249 are under
   500,000 and 250..304 are the top tier. */
static void price_catalog(ArcadeSuitCatalog *catalog)
{
    make_catalog(catalog);
    for (unsigned suit = SHARED_FIRST; suit <= SHARED_LAST; ++suit) catalog->price[suit] = suit * 2000u;
    for (unsigned i = 0; i < ARCADE_GIRLS * 3; ++i) catalog->price[EXCLUSIVE_FIRST + i] = 1u;
}

static int test_award_values(void)
{
    ArcadeSuitCatalog catalog;
    ArcadeWardrobe wardrobe;
    ArcadeAward award;
    ArcadeAwardRules rules;

    price_catalog(&catalog);
    memset(&wardrobe, 0, sizeof wardrobe);

    /* Weekend Trip: cheapest first. */
    rules = arcade_award_rules(ARCADE_ROUNDS_SHORT, 0, ARCADE_RUN_ALL, true);
    CHECK(rules.floor == 0 && !rules.top_now && !rules.top_after_rest);
    CHECK(arcade_award_round_by_value(&wardrobe, &catalog, 0, 1, 77, &rules, &award) && award.shared == 1);
    CHECK(arcade_award_round_by_value(&wardrobe, &catalog, 0, 1, 77, &rules, &award) && award.shared == 2);

    /* Normal Vacation: from 50,000 up (suit 25). Extended: from 200,000 (100). */
    rules = arcade_award_rules(ARCADE_ROUNDS_REGULAR, 0, ARCADE_RUN_ALL, true);
    CHECK(arcade_award_round_by_value(&wardrobe, &catalog, 0, 1, 5, &rules, &award) && award.shared == 25);
    rules = arcade_award_rules(ARCADE_ROUNDS, 3, ARCADE_RUN_ALL, true);
    CHECK(!rules.top_now);
    CHECK(arcade_award_round_by_value(&wardrobe, &catalog, 0, 1, 5, &rules, &award) && award.shared == 100);

    /* Top tier only on Extended's last round, one per trip. */
    rules = arcade_award_rules(ARCADE_ROUNDS, ARCADE_ROUNDS - 1, ARCADE_RUN_ALL, true);
    CHECK(rules.top_now);
    CHECK(arcade_award_round_by_value(&wardrobe, &catalog, 0, 1, 5, &rules, &award) && award.shared == 250);
    rules = arcade_award_rules(ARCADE_ROUNDS, ARCADE_ROUNDS - 1, ARCADE_RUN_ALL, false);
    CHECK(!rules.top_now);
    CHECK(arcade_award_round_by_value(&wardrobe, &catalog, 0, 1, 5, &rules, &award) && award.shared < 250);
    rules = arcade_award_rules(ARCADE_ROUNDS_REGULAR, ARCADE_ROUNDS_REGULAR - 1, ARCADE_RUN_ALL, true);
    CHECK(!rules.top_now);

    /* Everything below the top owned: with Extended offered, no top tier
       outside its last round, so exclusives come next. */
    for (unsigned suit = SHARED_FIRST; suit < 250; ++suit) wardrobe.owned[suit] = 0xFF;
    rules = arcade_award_rules(ARCADE_ROUNDS_SHORT, 0, ARCADE_RUN_ALL, true);
    CHECK(arcade_award_round_by_value(&wardrobe, &catalog, 0, 1, 5, &rules, &award));
    CHECK(award.shared == ARCADE_NO_SUIT && award.exclusive[0] != ARCADE_NO_SUIT);

    /* Without Extended offered, the top tier opens once the rest are owned,
       cheapest first, before exclusives. */
    rules = arcade_award_rules(ARCADE_ROUNDS_SHORT, 0, ARCADE_RUN_SHORT | ARCADE_RUN_REGULAR, true);
    CHECK(rules.top_after_rest);
    CHECK(arcade_award_round_by_value(&wardrobe, &catalog, 2, 3, 5, &rules, &award) && award.shared == 250);
    CHECK(award.exclusive[0] == ARCADE_NO_SUIT && award.exclusive[1] == ARCADE_NO_SUIT);

    /* A run's first unlocks are signed with its initials; suits someone
       already owned are not, and a signed suit keeps its first name. */
    {
        ArcadeConfig config;
        ArcadeCoins coins = {0};
        ArcadeRun run;
        ArcadeHighScores table;
        static char by[ARCADE_SUIT_END][ARCADE_NAME_LENGTH];
        const ArcadeMatchResult win = {true, 1000};

        memset(&wardrobe, 0, sizeof wardrobe);
        memset(&table, 0, sizeof table);
        memcpy(by[1], "ZZZ", 3);
        wardrobe.owned[1] = 1u << 0; /* she owns suit 1 already: skipped */
        arcade_config_default(&config);
        arcade_config_set_rounds(&config, ARCADE_ROUNDS_SHORT);
        coins.credits = 1;
        arcade_run_reset(&run);
        CHECK(arcade_run_start(&run, &coins, &config));
        arcade_run_team(&run, 0, 1);
        arcade_run_match_over(&run, &config, &win, &wardrobe, &catalog, 3, FPS);
        CHECK(run.firsts_count == 1 && run.firsts[0] == 2); /* suit 1 skipped: owned; 2 is next cheapest */
        CHECK(arcade_run_wants_name(&run, &table));
        memcpy(run.name.name, "ACE", 3);
        arcade_run_sign_unlocks(&run, by);
        CHECK(memcmp(by[2], "ACE", 3) == 0 && memcmp(by[1], "ZZZ", 3) == 0);
    }
    return 0;
}

static int test_coins(void)
{
    ArcadeConfig config;
    ArcadeCoins coins;

    arcade_config_default(&config);
    memset(&coins, 0, sizeof coins);
    CHECK(!arcade_has_credit(&coins, &config));
    CHECK(arcade_coin_sample(&coins, &config, true, 1000));
    CHECK(!arcade_coin_sample(&coins, &config, true, 1010)); /* held */
    CHECK(!arcade_coin_sample(&coins, &config, false, 1020));
    CHECK(!arcade_coin_sample(&coins, &config, true, 1021)); /* bounce */
    CHECK(!arcade_coin_sample(&coins, &config, false, 1040));
    CHECK(arcade_coin_sample(&coins, &config, true, 1200));
    CHECK(coins.credits == 2 && coins.total_coins == 2);
    CHECK(arcade_spend_credit(&coins, &config) && arcade_spend_credit(&coins, &config));
    CHECK(!arcade_spend_credit(&coins, &config));

    config.coins_per_credit = 2;
    CHECK(arcade_coin_sample(&coins, &config, false, 1300) == false);
    CHECK(arcade_coin_sample(&coins, &config, true, 1400));
    CHECK(coins.credits == 0);
    arcade_coin_sample(&coins, &config, false, 1500);
    CHECK(arcade_coin_sample(&coins, &config, true, 1600));
    CHECK(coins.credits == 1);

    config.free_play = true;
    coins.credits = 0;
    CHECK(arcade_has_credit(&coins, &config) && arcade_spend_credit(&coins, &config));
    return 0;
}

static int test_bonus_scoring(void)
{
    /* Hopping: Nice Points always count; the clear bonus needs both stages. */
    CHECK(arcade_hopping_bonus(0u, true) == 0u);
    CHECK(arcade_hopping_bonus(2500u, true) == 2500u);
    CHECK(arcade_hopping_bonus(7300u, false) == 7300u + ARCADE_HOPPING_CLEAR_POINTS);
    CHECK(ARCADE_HOPPING_STAGES == 2);

    /* Casino stakes: the whole score, or a third of it per hand. */
    CHECK(arcade_casino_stake(450000u, 1u) == 450000u);
    CHECK(arcade_casino_stake(450000u, 3u) == 150000u);
    CHECK(arcade_casino_stake(100000u, 3u) == 33333u);
    CHECK(arcade_casino_stake(0u, 1u) == 0u);
    CHECK(arcade_casino_stake(450000u, 2u) == 0u);

    /* A hand starts with the stake bet and the stake in hand. */
    {
        const uint32_t s = 150000u;

        CHECK(arcade_casino_winnings(s, s) == 0u);             /* lost: the bet is gone */
        CHECK(arcade_casino_winnings(s, 0u) == 0u);            /* doubled and lost */
        CHECK(arcade_casino_winnings(s, s + s / 2u) == 0u);    /* surrendered: half back */
        CHECK(arcade_casino_winnings(s, 2u * s) == 0u);        /* push */
        CHECK(arcade_casino_winnings(s, 3u * s) == s);         /* won 1:1 */
        CHECK(arcade_casino_winnings(s, s + 5u * s / 2u) == 3u * s / 2u); /* blackjack 3:2 */
        CHECK(arcade_casino_winnings(s, 4u * s) == 2u * s);    /* doubled and won */
        CHECK(arcade_casino_winnings(4000000000u, 4000000000u) == 0u); /* no overflow */
    }
    return 0;
}

static int test_lengths(void)
{
    static const uint8_t lengths[3] = {ARCADE_ROUNDS_SHORT, ARCADE_ROUNDS_REGULAR, ARCADE_ROUNDS};
    static const uint8_t finals[3] = {7, 11, 15};
    ArcadeConfig config;
    ArcadeCoins coins;
    ArcadeRun run;
    ArcadeWardrobe wardrobe;
    ArcadeSuitCatalog catalog;

    make_catalog(&catalog);
    arcade_config_default(&config);
    CHECK(config.rounds == ARCADE_ROUNDS_REGULAR && arcade_config_offers_choice(&config));
    CHECK(arcade_run_length_move(&config, 6, 1) == 8 && arcade_run_length_move(&config, 6, -1) == 3);
    CHECK(arcade_run_length_move(&config, 8, 1) == 3);
    config.runs_offered = ARCADE_RUN_SHORT | ARCADE_RUN_EXTENDED;
    CHECK(arcade_run_length_move(&config, 3, 1) == 8 && arcade_run_length_move(&config, 8, 1) == 3);
    memset(&coins, 0, sizeof coins);
    coins.credits = 1;
    arcade_run_reset(&run);
    CHECK(arcade_run_start(&run, &coins, &config));
    CHECK(!arcade_run_choose_length(&run, &config, 6)); /* not offered */
    CHECK(arcade_run_choose_length(&run, &config, 3) && run.rounds == 3 && config.ladder[2].points_to_win != 0);
    arcade_config_set_offered(&config, ARCADE_RUN_EXTENDED);
    CHECK(!arcade_config_offers_choice(&config) && config.rounds == ARCADE_ROUNDS);
    config.runs_offered = ARCADE_RUN_REGULAR;
    CHECK(!arcade_config_offers_choice(&config));
    config.runs_offered = 0;
    CHECK(!arcade_config_offers_choice(&config));
    config.runs_offered = ARCADE_RUN_ALL;
    arcade_config_set_rounds(&config, 4); /* not offered: regular */
    CHECK(config.rounds == ARCADE_ROUNDS_REGULAR);
    for (unsigned i = 0; i < 3u; ++i) {
        const uint8_t n = lengths[i];
        unsigned times[3] = {0};

        arcade_config_set_rounds(&config, n);
        CHECK(config.rounds == n && config.ladder[0].partner == ARCADE_CONFIDENT);
        CHECK(config.ladder[0].opponent[0] == ARCADE_UNWILLING && config.ladder[0].opponent[1] == ARCADE_UNWILLING);
        CHECK(config.ladder[n - 1].opponent[0] == ARCADE_CONFIDENT && config.ladder[n - 1].opponent[1] == ARCADE_NORMAL);
        CHECK(config.ladder[n - 1].points_to_win == finals[i]);
        for (unsigned r = 0; r < n; ++r) {
            const ArcadeRoundSetup *setup = &config.ladder[r];

            CHECK((setup->opponent[0] == ARCADE_CONFIDENT) + (setup->opponent[1] == ARCADE_CONFIDENT) <= 1);
            if (r > 0) CHECK(setup->points_to_win >= config.ladder[r - 1].points_to_win);
            ++times[arcade_round_time_of_day(n, (uint8_t)r)];
            if (r > 0) CHECK(arcade_round_time_of_day(n, (uint8_t)r) >= arcade_round_time_of_day(n, (uint8_t)(r - 1)));
        }
        {
            unsigned hopping = 0, casino = 0;

            for (uint8_t c = 0; c <= n; ++c) {
                const ArcadeBonus b = arcade_bonus_after_round(n, c);

                hopping += b == ARCADE_BONUS_HOPPING;
                casino += b == ARCADE_BONUS_CASINO;
                if (b != ARCADE_BONUS_NONE) CHECK(c >= 1 && c < n); /* never after the last round */
            }
            CHECK(hopping == 1 && casino == (n == 3 ? 0u : 1u));
        }
        if (n == 3) CHECK(times[0] == 1 && times[1] == 1 && times[2] == 1);
        if (n == 6) CHECK(times[0] == 2 && times[1] == 2 && times[2] == 2);
        if (n == 8) CHECK(times[0] == 3 && times[1] == 3 && times[2] == 2);

        /* A run keeps the length it started with. */
        memset(&coins, 0, sizeof coins);
        memset(&wardrobe, 0, sizeof wardrobe);
        coins.credits = 1;
        arcade_run_reset(&run);
        CHECK(arcade_run_start(&run, &coins, &config) && run.rounds == n);
        arcade_config_set_rounds(&config, n == 3 ? 8 : 3);
        arcade_run_team(&run, 0, 1);
        for (unsigned r = 0; r < n; ++r) {
            const ArcadeMatchResult win = {true, 1};

            CHECK(run.state == ARCADE_MATCH);
            arcade_run_match_over(&run, &config, &win, &wardrobe, &catalog, r, FPS);
        }
        CHECK(run.state == ARCADE_ENDING && arcade_run_cleared(&run) == n);
    }
    return 0;
}

static int test_ladder(void)
{
    ArcadeConfig config;
    unsigned confident_rounds = 0;

    arcade_config_default(&config);
    arcade_config_set_rounds(&config, ARCADE_ROUNDS);
    CHECK(config.ladder[0].partner == ARCADE_CONFIDENT);
    for (unsigned round = 0; round < ARCADE_ROUNDS; ++round) {
        const ArcadeRoundSetup *setup = &config.ladder[round];
        const unsigned confident =
            (setup->opponent[0] == ARCADE_CONFIDENT) + (setup->opponent[1] == ARCADE_CONFIDENT);

        CHECK(confident <= 1);
        confident_rounds += confident;
        if (round > 0) {
            CHECK(setup->points_to_win >= config.ladder[round - 1].points_to_win);
            CHECK(setup->partner == ARCADE_GAME_OWN);
        }
    }
    CHECK(confident_rounds == 2);
    CHECK(config.ladder[6].opponent[0] == ARCADE_CONFIDENT && config.ladder[6].opponent[1] == ARCADE_UNWILLING);
    CHECK(config.ladder[7].opponent[0] == ARCADE_CONFIDENT && config.ladder[7].opponent[1] == ARCADE_NORMAL);
    return 0;
}

static int test_awards(void)
{
    ArcadeSuitCatalog catalog;
    ArcadeWardrobe wardrobe;
    ArcadeAward award;
    const uint8_t girl = 2, partner = 5;

    make_catalog(&catalog);
    memset(&wardrobe, 0, sizeof wardrobe);
    /* The partner owns suit 1; the award skips suits either owns. */
    wardrobe.owned[1] = 1u << partner;
    for (uint32_t random = 0; random < 50; ++random) {
        ArcadeWardrobe copy = wardrobe;

        CHECK(arcade_award_round(&copy, &catalog, girl, partner, random, &award));
        CHECK(award.shared >= 2 && award.shared <= SHARED_LAST);
        CHECK(award.exclusive[0] == ARCADE_NO_SUIT && award.exclusive[1] == ARCADE_NO_SUIT);
        CHECK(copy.owned[award.shared] == ((1u << girl) | (1u << partner)));
    }

    /* Only suits one of them lacks are left: they still come before
       exclusives. */
    for (unsigned suit = SHARED_FIRST; suit <= SHARED_LAST; ++suit) {
        wardrobe.owned[suit] = 1u << girl;
    }
    CHECK(arcade_award_round(&wardrobe, &catalog, girl, partner, 3, &award));
    CHECK(award.shared != ARCADE_NO_SUIT);
    /* The girl already owned it and owns every shared suit: she gets one of
       her own as well. */
    CHECK(award.exclusive[0] >= EXCLUSIVE_FIRST + girl * 3 && award.exclusive[0] < EXCLUSIVE_FIRST + girl * 3 + 3);
    CHECK(award.exclusive[1] == ARCADE_NO_SUIT);

    /* Everyone owns every shared suit: exclusives only, each her own. */
    for (unsigned suit = SHARED_FIRST; suit <= SHARED_LAST; ++suit) {
        wardrobe.owned[suit] = 0xFF;
    }
    for (unsigned n = 0; n < 2; ++n) {
        CHECK(arcade_award_round(&wardrobe, &catalog, girl, partner, n, &award));
        CHECK(award.shared == ARCADE_NO_SUIT);
        CHECK(award.exclusive[1] >= EXCLUSIVE_FIRST + partner * 3 &&
              award.exclusive[1] < EXCLUSIVE_FIRST + partner * 3 + 3);
        CHECK(wardrobe.owned[award.exclusive[1]] == 1u << partner);
    }
    /* The girl had one from above; the partner two. One more each runs the
       girl's out, then the partner's. */
    CHECK(arcade_award_round(&wardrobe, &catalog, girl, partner, 0, &award));
    CHECK(award.exclusive[0] == ARCADE_NO_SUIT && award.exclusive[1] != ARCADE_NO_SUIT);
    CHECK(!arcade_award_round(&wardrobe, &catalog, girl, partner, 0, &award));
    CHECK(arcade_owned_count(&wardrobe, girl) == SHARED_LAST + 3);

    /* A cleared run shares its suits with every girl who can wear them. */
    {
        ArcadeWardrobe fresh;
        const uint16_t suits[2] = {7, EXCLUSIVE_FIRST};

        memset(&fresh, 0, sizeof fresh);
        arcade_share_suits(&fresh, &catalog, suits, 2);
        CHECK(fresh.owned[7] == 0xFF);
        CHECK(fresh.owned[EXCLUSIVE_FIRST] == 1u);
    }
    return 0;
}

static int test_high_scores(void)
{
    ArcadeHighScores table;
    ArcadeHighScore entry;

    memset(&table, 0, sizeof table);
    memset(&entry, 0, sizeof entry);
    CHECK(arcade_high_score_rank(&table, 0) == -1); /* a run that won nothing */
    CHECK(arcade_high_score_rank(&table, 1) == 0);
    for (unsigned i = 0; i < ARCADE_HIGH_SCORES; ++i) {
        entry.score = 1000u * (i + 1u);
        CHECK(arcade_high_score_insert(&table, &entry) == 0);
    }
    CHECK(table.count == ARCADE_HIGH_SCORES);
    CHECK(table.entry[0].score == 10000 && table.entry[9].score == 1000);
    CHECK(arcade_high_score_rank(&table, 500) == -1);
    CHECK(arcade_high_score_rank(&table, 1000) == -1); /* a tie ranks below */
    entry.score = 5500;
    memcpy(entry.name, "ABC", 4);
    CHECK(arcade_high_score_insert(&table, &entry) == 5);
    CHECK(table.entry[5].score == 5500 && strcmp(table.entry[5].name, "ABC") == 0);
    CHECK(table.entry[4].score == 6000 && table.entry[6].score == 5000);
    CHECK(table.entry[9].score == 2000);
    return 0;
}

static int test_name_entry(void)
{
    ArcadeNameEntry entry;

    arcade_name_begin(&entry);
    CHECK(strcmp(entry.name, "AAA") == 0);
    arcade_name_input(&entry, ARCADE_NAME_DOWN); /* wraps to the space */
    CHECK(entry.name[0] == ' ');
    arcade_name_input(&entry, ARCADE_NAME_UP);
    arcade_name_input(&entry, ARCADE_NAME_UP);
    CHECK(entry.name[0] == 'B');
    arcade_name_input(&entry, ARCADE_NAME_CONFIRM);
    arcade_name_input(&entry, ARCADE_NAME_BACK);
    CHECK(entry.cursor == 0);
    arcade_name_input(&entry, ARCADE_NAME_CONFIRM);
    arcade_name_input(&entry, ARCADE_NAME_UP);
    arcade_name_input(&entry, ARCADE_NAME_CONFIRM);
    CHECK(!entry.done);
    arcade_name_input(&entry, ARCADE_NAME_CONFIRM);
    CHECK(entry.done && strcmp(entry.name, "BBA") == 0);
    arcade_name_input(&entry, ARCADE_NAME_UP); /* ignored once done */
    CHECK(strcmp(entry.name, "BBA") == 0);
    return 0;
}

static void enter_name(ArcadeRun *run)
{
    for (unsigned i = 0; i < ARCADE_NAME_LENGTH; ++i) {
        arcade_name_input(&run->name, ARCADE_NAME_CONFIRM);
    }
}

static int test_run(void)
{
    ArcadeConfig config;
    ArcadeCoins coins;
    ArcadeRun run;
    ArcadeWardrobe wardrobe;
    ArcadeSuitCatalog catalog;
    ArcadeHighScores table;
    const ArcadeMatchResult win = {true, 1000}, loss = {false, 0};

    arcade_config_default(&config);
    arcade_config_set_rounds(&config, ARCADE_ROUNDS); /* the extended run */
    config.continue_penalty_percent = 50;
    memset(&coins, 0, sizeof coins);
    memset(&wardrobe, 0, sizeof wardrobe);
    memset(&table, 0, sizeof table);
    make_catalog(&catalog);
    arcade_run_reset(&run);

    CHECK(!arcade_run_start(&run, &coins, &config)); /* no credit */
    coins.credits = 2;
    CHECK(arcade_run_start(&run, &coins, &config) && run.state == ARCADE_SELECT && coins.credits == 1);
    arcade_run_team(&run, 1, 4);
    CHECK(run.state == ARCADE_MATCH && arcade_run_round(&run, &config)->points_to_win == 7);

    for (unsigned round = 0; round < 3; ++round) {
        arcade_run_match_over(&run, &config, &win, &wardrobe, &catalog, round, FPS);
    }
    CHECK(run.state == ARCADE_MATCH && run.round == 3 && run.score == 3000 && run.awarded_count == 3);
    CHECK(arcade_owned_count(&wardrobe, 1) == 3 && arcade_owned_count(&wardrobe, 4) == 3);
    CHECK(arcade_owned_count(&wardrobe, 0) == 0); /* not shared before a full clear */

    /* A loss, then a continue for the last credit within the countdown. */
    arcade_run_match_over(&run, &config, &loss, &wardrobe, &catalog, 0, FPS);
    CHECK(run.state == ARCADE_CONTINUE && run.continue_frames_left == 10u * FPS);
    arcade_run_continue_frame(&run, &coins, &config, false);
    arcade_run_continue_frame(&run, &coins, &config, true);
    CHECK(run.state == ARCADE_MATCH && run.round == 3 && run.continues == 1 && coins.credits == 0);
    CHECK(run.score == 1500);

    for (unsigned round = 3; round < ARCADE_ROUNDS; ++round) {
        arcade_run_match_over(&run, &config, &win, &wardrobe, &catalog, round, FPS);
    }
    CHECK(run.state == ARCADE_ENDING && arcade_run_cleared(&run) == ARCADE_ROUNDS);
    CHECK(run.awarded_count == ARCADE_ROUNDS);
    arcade_run_ending_done(&run, &wardrobe, &catalog);
    CHECK(run.state == ARCADE_NAME_ENTRY);
    CHECK(arcade_owned_count(&wardrobe, 0) == ARCADE_ROUNDS); /* shared on the clear */
    enter_name(&run);
    CHECK(arcade_run_finish(&run, &table) == 0);
    CHECK(table.entry[0].score == 6500 && table.entry[0].rounds_cleared == ARCADE_ROUNDS);
    CHECK(table.entry[0].rounds_total == ARCADE_ROUNDS);
    CHECK(table.entry[0].girl == 1 && table.entry[0].partner == 4);
    CHECK(run.state == ARCADE_ATTRACT);

    /* No credit at the continue: the countdown runs out to name entry. */
    config.free_play = true;
    CHECK(arcade_run_start(&run, &coins, &config));
    arcade_run_team(&run, 0, 1);
    arcade_run_match_over(&run, &config, &loss, &wardrobe, &catalog, 0, FPS);
    config.free_play = false;
    for (unsigned frame = 0; frame < 10u * FPS; ++frame) {
        CHECK(run.state == ARCADE_CONTINUE);
        arcade_run_continue_frame(&run, &coins, &config, true);
    }
    CHECK(run.state == ARCADE_NAME_ENTRY && arcade_run_cleared(&run) == 0);
    return 0;
}

static int test_versus(void)
{
    ArcadeVersus versus = {false};

    CHECK(arcade_versus_match_over(&versus, true) == ARCADE_VS_OWNER_CONTINUES);
    CHECK(arcade_versus_match_over(&versus, false) == ARCADE_VS_REMATCH_OFFERED);
    CHECK(arcade_versus_rematch_answer(&versus, true) == ARCADE_VS_REMATCH);
    CHECK(arcade_versus_match_over(&versus, false) == ARCADE_VS_HANDOVER);
    CHECK(!versus.rematch_used);

    CHECK(arcade_versus_match_over(&versus, false) == ARCADE_VS_REMATCH_OFFERED);
    CHECK(arcade_versus_rematch_answer(&versus, true) == ARCADE_VS_REMATCH);
    CHECK(arcade_versus_match_over(&versus, true) == ARCADE_VS_OWNER_CONTINUES);
    CHECK(arcade_versus_match_over(&versus, false) == ARCADE_VS_REMATCH_OFFERED);
    CHECK(arcade_versus_rematch_answer(&versus, false) == ARCADE_VS_HANDOVER);
    return 0;
}

static int test_file(void)
{
    ArcadeProgress progress, back;
    ArcadeHighScore entry = {"KAS", 3, 6, 8, 123456};
    uint8_t *bytes = malloc(arcade_progress_size());

    CHECK(bytes);
    memset(&progress, 0, sizeof progress);
    progress.wardrobe.owned[1] = 0xFF;
    progress.wardrobe.owned[ARCADE_SUIT_END - 1] = 0x80;
    arcade_high_score_insert(&progress.scores, &entry);
    progress.total_coins = 42;
    progress.total_runs = 17;
    progress.total_clears = 3;
    progress.credits = 513;
    progress.coins = 1;
    memcpy(progress.unlocked_by[7], "KAS", 3);
    {
        ArcadeConfig config;

        arcade_config_default(&config);
        config.coins_per_credit = 3;
        config.free_play = true;
        config.clean_attract = false;
        config.attract_demo = false;
        config.continue_seconds = 20;
        arcade_config_set_rounds(&config, ARCADE_ROUNDS_SHORT);
        arcade_config_set_offered(&config, ARCADE_RUN_SHORT);
        arcade_settings_store(&progress.settings, &config);
    }
    arcade_progress_write(&progress, bytes);
    CHECK(arcade_progress_read(&back, bytes, arcade_progress_size()));
    CHECK(back.credits == 513 && back.coins == 1);
    CHECK(memcmp(back.unlocked_by[7], "KAS", 3) == 0 && back.unlocked_by[8][0] == 0);
    CHECK(memcmp(&back.wardrobe, &progress.wardrobe, sizeof back.wardrobe) == 0);
    CHECK(back.scores.count == 1 && strcmp(back.scores.entry[0].name, "KAS") == 0);
    CHECK(back.scores.entry[0].score == 123456 && back.scores.entry[0].partner == 6);
    CHECK(back.total_coins == 42 && back.total_runs == 17 && back.total_clears == 3);
    {
        ArcadeConfig config;

        arcade_config_default(&config);
        arcade_settings_apply(&back.settings, &config);
        CHECK(config.coins_per_credit == 3 && config.free_play && config.continue_seconds == 20);
        CHECK(!config.clean_attract && !config.attract_demo);
        CHECK(config.rounds == ARCADE_ROUNDS_SHORT && config.runs_offered == ARCADE_RUN_SHORT);
        CHECK(config.ladder[2].points_to_win == 7);
        /* Nothing saved: the defaults stand. */
        ArcadeSettings none = {0};
        arcade_config_default(&config);
        arcade_settings_apply(&none, &config);
        CHECK(config.coins_per_credit == 1 && !config.free_play && config.clean_attract && config.attract_demo);
        CHECK(config.rounds == ARCADE_ROUNDS_REGULAR && config.runs_offered == ARCADE_RUN_ALL);
    }

    CHECK(!arcade_progress_read(&back, bytes, arcade_progress_size() - 1));

    /* A version 1 file (no credits) still reads, with no credits. */
    {
        const size_t v1_body = arcade_progress_size() - 16u - 4u - ARCADE_SUIT_END * ARCADE_NAME_LENGTH - 12u;
        uint8_t *old = malloc(arcade_progress_size());
        uint32_t hash = 2166136261u;

        CHECK(old);
        memcpy(old, bytes, arcade_progress_size());
        old[4] = 1u;
        old[8] = (uint8_t)v1_body;
        old[9] = (uint8_t)(v1_body >> 8);
        for (size_t i = 0; i < v1_body; ++i) hash = (hash ^ old[12 + i]) * 16777619u;
        for (unsigned b = 0; b < 4u; ++b) old[12 + v1_body + b] = (uint8_t)(hash >> (8u * b));
        CHECK(arcade_progress_read(&back, old, 12u + v1_body + 4u));
        CHECK(back.total_clears == 3 && back.credits == 0 && back.coins == 0 && !back.settings.saved);
        free(old);
    }
    bytes[20] ^= 1u; /* a flipped bit fails the checksum */
    CHECK(!arcade_progress_read(&back, bytes, arcade_progress_size()));
    CHECK(back.scores.count == 0);
    free(bytes);
    return 0;
}

static int test_schedule(void)
{
    uint8_t s[ARCADE_ROUNDS][2];

    CHECK(!arcade_opponent_schedule(1, 1, 7u, s));
    for (uint32_t seed = 1u; seed < 2000u; ++seed) {
        unsigned uses[ARCADE_GIRLS] = {0};

        CHECK(arcade_opponent_schedule(1, 5, seed, s));
        for (unsigned r = 0; r < ARCADE_ROUNDS; ++r) {
            CHECK(s[r][0] != s[r][1]);
            CHECK(s[r][0] != 1 && s[r][0] != 5 && s[r][1] != 1 && s[r][1] != 5);
            CHECK(s[r][0] < ARCADE_GIRLS && s[r][1] < ARCADE_GIRLS);
            ++uses[s[r][0]];
            ++uses[s[r][1]];
            if (r > 0u) {
                CHECK(s[r][0] != s[r - 1u][0] && s[r][0] != s[r - 1u][1]);
                CHECK(s[r][1] != s[r - 1u][0] && s[r][1] != s[r - 1u][1]);
            }
            for (unsigned q = 0; q < r; ++q) {
                const bool same = (s[q][0] == s[r][0] && s[q][1] == s[r][1]) ||
                                  (s[q][0] == s[r][1] && s[q][1] == s[r][0]);
                CHECK(!same);
            }
        }
        for (unsigned g = 0; g < ARCADE_GIRLS; ++g) CHECK(uses[g] <= 3u);
    }
    {
        uint8_t again[ARCADE_ROUNDS][2];
        CHECK(arcade_opponent_schedule(0, 7, 42u, s) && arcade_opponent_schedule(0, 7, 42u, again));
        CHECK(memcmp(s, again, sizeof s) == 0);
    }
    return 0;
}

int main(void)
{
    if (test_schedule() || test_bonus_scoring() || test_coins() || test_ladder() || test_lengths() || test_award_values() || test_awards() || test_high_scores() || test_name_entry() ||
        test_run() || test_versus() || test_file()) {
        return 1;
    }
    puts("arcade model ok");
    return 0;
}
