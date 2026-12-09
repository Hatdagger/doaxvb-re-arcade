#include "arcade_model.h"

#include <string.h>

/* See arcade_model.h. Plain rules: no guest memory, no host calls. */

static const uint8_t ALL_GIRLS = 0xFFu;

void arcade_config_default(ArcadeConfig *config)
{
    /* Points to win, opponent attitudes and the partner's: mostly easy,
       longer matches near the end, and a Confident opponent only in the
       last two rounds, never two. The partner starts Confident and is then
       left to the game, which lowers her after close games or losses. */
    memset(config, 0, sizeof *config);
    config->coins_per_credit = 1;
    config->free_play = false;
    config->clean_attract = true;
    config->attract_demo = true;
    config->continue_seconds = 10;
    config->suits_per_round = 1;
    config->continue_penalty_percent = 0;
    config->runs_offered = ARCADE_RUN_ALL;
    arcade_config_set_rounds(config, ARCADE_ROUNDS_REGULAR);
}

uint8_t arcade_run_bit(uint8_t rounds)
{
    return rounds == ARCADE_ROUNDS_SHORT ? ARCADE_RUN_SHORT
         : rounds == ARCADE_ROUNDS_REGULAR ? ARCADE_RUN_REGULAR
         : rounds == ARCADE_ROUNDS ? ARCADE_RUN_EXTENDED : 0u;
}

void arcade_config_set_offered(ArcadeConfig *config, uint8_t runs_offered)
{
    config->runs_offered = runs_offered & ARCADE_RUN_ALL;
    /* One length offered: that one is played, whatever was preselected;
       with several, the preselected one must be among them. */
    if (config->runs_offered != 0u && (config->runs_offered & arcade_run_bit(config->rounds)) == 0u) {
        arcade_config_set_rounds(config, arcade_run_length_move(config, config->rounds, 1));
    }
}

bool arcade_config_offers_choice(const ArcadeConfig *config)
{
    const uint8_t m = config->runs_offered & ARCADE_RUN_ALL;

    return m != 0u && (m & (m - 1u)) != 0u;
}

uint8_t arcade_run_length_move(const ArcadeConfig *config, uint8_t rounds, int step)
{
    static const uint8_t order[3] = {ARCADE_ROUNDS_SHORT, ARCADE_ROUNDS_REGULAR, ARCADE_ROUNDS};
    int at = rounds == ARCADE_ROUNDS_SHORT ? 0 : rounds == ARCADE_ROUNDS ? 2 : 1;

    for (int n = 0; n < 3; ++n) {
        at = (at + (step < 0 ? 2 : 1)) % 3;
        if (config->runs_offered & arcade_run_bit(order[at])) return order[at];
    }
    return rounds;
}

bool arcade_run_choose_length(ArcadeRun *run, ArcadeConfig *config, uint8_t rounds)
{
    if (run->state != ARCADE_SELECT || (config->runs_offered & arcade_run_bit(rounds)) == 0u) return false;
    arcade_config_set_rounds(config, rounds);
    run->rounds = config->rounds;
    return true;
}

void arcade_config_set_rounds(ArcadeConfig *config, uint8_t rounds)
{
    enum { U = ARCADE_UNWILLING, N = ARCADE_NORMAL, C = ARCADE_CONFIDENT, G = ARCADE_GAME_OWN };
    static const ArcadeRoundSetup extended[ARCADE_ROUNDS] = {
        {7, {U, U}, C}, {7, {U, U}, G}, {7, {U, N}, G},  {9, {U, N}, G},
        {9, {U, N}, G}, {11, {N, N}, G}, {11, {C, U}, G}, {15, {C, N}, G},
    };
    static const ArcadeRoundSetup regular[ARCADE_ROUNDS_REGULAR] = {
        {7, {U, U}, C}, {7, {U, N}, G}, {7, {U, N}, G}, {7, {N, N}, G}, {11, {C, U}, G}, {11, {C, N}, G},
    };
    static const ArcadeRoundSetup shorter[ARCADE_ROUNDS_SHORT] = {
        {7, {U, U}, C}, {7, {U, N}, G}, {7, {C, N}, G},
    };
    const ArcadeRoundSetup *ladder = regular;

    if (rounds == ARCADE_ROUNDS) ladder = extended;
    else if (rounds == ARCADE_ROUNDS_SHORT) ladder = shorter;
    else rounds = ARCADE_ROUNDS_REGULAR;
    config->rounds = rounds;
    memset(config->ladder, 0, sizeof config->ladder);
    memcpy(config->ladder, ladder, rounds * sizeof *ladder);
}

ArcadeTimeOfDay arcade_round_time_of_day(uint8_t rounds, uint8_t round)
{
    static const uint8_t extended[ARCADE_ROUNDS] = {0, 0, 0, 1, 1, 1, 2, 2};
    static const uint8_t regular[ARCADE_ROUNDS_REGULAR] = {0, 0, 1, 1, 2, 2};
    static const uint8_t shorter[ARCADE_ROUNDS_SHORT] = {0, 1, 2};

    if (rounds == ARCADE_ROUNDS) return (ArcadeTimeOfDay)extended[round < rounds ? round : rounds - 1u];
    if (rounds == ARCADE_ROUNDS_SHORT) return (ArcadeTimeOfDay)shorter[round < rounds ? round : rounds - 1u];
    return (ArcadeTimeOfDay)regular[round < ARCADE_ROUNDS_REGULAR ? round : ARCADE_ROUNDS_REGULAR - 1u];
}

ArcadeBonus arcade_bonus_after_round(uint8_t rounds, uint8_t cleared)
{
    if (rounds == ARCADE_ROUNDS) {
        return cleared == 4u ? ARCADE_BONUS_HOPPING : cleared == 6u ? ARCADE_BONUS_CASINO : ARCADE_BONUS_NONE;
    }
    if (rounds == ARCADE_ROUNDS_SHORT) return cleared == 2u ? ARCADE_BONUS_HOPPING : ARCADE_BONUS_NONE;
    return cleared == 2u ? ARCADE_BONUS_HOPPING : cleared == 4u ? ARCADE_BONUS_CASINO : ARCADE_BONUS_NONE;
}

uint32_t arcade_hopping_bonus(uint32_t nice_points, bool fell)
{
    return fell ? nice_points : nice_points + ARCADE_HOPPING_CLEAR_POINTS;
}

uint32_t arcade_casino_stake(uint32_t score, uint8_t hands)
{
    return hands == 3u ? score / 3u : hands == 1u ? score : 0u;
}

uint32_t arcade_casino_winnings(uint32_t stake, uint32_t money_after)
{
    /* Back on the table: the stake in hand plus the bet's return. A won
       hand returns twice the bet, a doubled one four times, a blackjack two
       and a half; the stake in hand and the bet itself are not winnings. */
    const uint64_t spent = 2u * (uint64_t)stake;

    return money_after > spent ? (uint32_t)(money_after - spent) : 0u;
}

static uint8_t run_length(uint8_t rounds)
{
    return rounds == ARCADE_ROUNDS || rounds == ARCADE_ROUNDS_SHORT ? rounds : ARCADE_ROUNDS_REGULAR;
}

/* ---- Coins and credits ---------------------------------------------- */

bool arcade_coin_sample(ArcadeCoins *coins, const ArcadeConfig *config, bool closed, uint32_t now_ms)
{
    const bool rising = closed && !coins->switch_closed;

    coins->switch_closed = closed;
    if (!rising) {
        return false;
    }
    if (coins->any_coin && (uint32_t)(now_ms - coins->last_coin_ms) < ARCADE_COIN_DEBOUNCE_MS) {
        return false;
    }
    coins->any_coin = true;
    coins->last_coin_ms = now_ms;
    ++coins->total_coins;
    if (++coins->coins >= (config->coins_per_credit ? config->coins_per_credit : 1u)) {
        coins->coins = 0;
        if (coins->credits < UINT16_MAX) {
            ++coins->credits;
        }
    }
    return true;
}

bool arcade_has_credit(const ArcadeCoins *coins, const ArcadeConfig *config)
{
    return config->free_play || coins->credits > 0;
}

bool arcade_spend_credit(ArcadeCoins *coins, const ArcadeConfig *config)
{
    if (config->free_play) {
        return true;
    }
    if (coins->credits == 0) {
        return false;
    }
    --coins->credits;
    return true;
}

/* ---- Swimsuits --------------------------------------------------------- */

static bool owns(const ArcadeWardrobe *wardrobe, uint16_t suit, uint8_t girl)
{
    return (wardrobe->owned[suit] >> girl) & 1u;
}

static bool can_wear(const ArcadeSuitCatalog *catalog, uint16_t suit, uint8_t girl)
{
    return (catalog->wear[suit] >> girl) & 1u;
}

/* The `random`-th (modulo the count) suit for which `want` holds, or
   ARCADE_NO_SUIT. */
typedef bool (*SuitTest)(const ArcadeWardrobe *, const ArcadeSuitCatalog *, uint16_t, uint8_t, uint8_t);

static uint16_t pick(const ArcadeWardrobe *wardrobe, const ArcadeSuitCatalog *catalog, uint8_t girl,
                     uint8_t partner, uint32_t random, SuitTest want)
{
    unsigned count = 0;

    for (uint16_t suit = 1; suit < ARCADE_SUIT_END; ++suit) {
        count += want(wardrobe, catalog, suit, girl, partner);
    }
    if (count == 0) {
        return ARCADE_NO_SUIT;
    }
    random %= count;
    for (uint16_t suit = 1; suit < ARCADE_SUIT_END; ++suit) {
        if (want(wardrobe, catalog, suit, girl, partner) && random-- == 0) {
            return suit;
        }
    }
    return ARCADE_NO_SUIT;
}

static bool shared_neither_owns(const ArcadeWardrobe *w, const ArcadeSuitCatalog *c, uint16_t suit, uint8_t a,
                                uint8_t b)
{
    return c->wear[suit] == ALL_GIRLS && !owns(w, suit, a) && !owns(w, suit, b);
}

static bool shared_one_lacks(const ArcadeWardrobe *w, const ArcadeSuitCatalog *c, uint16_t suit, uint8_t a,
                             uint8_t b)
{
    return c->wear[suit] == ALL_GIRLS && (!owns(w, suit, a) || !owns(w, suit, b));
}

static bool exclusive_lacking(const ArcadeWardrobe *w, const ArcadeSuitCatalog *c, uint16_t suit, uint8_t a,
                              uint8_t unused)
{
    (void)unused;
    return c->wear[suit] != 0 && c->wear[suit] != ALL_GIRLS && can_wear(c, suit, a) && !owns(w, suit, a);
}

static bool is_top(const ArcadeSuitCatalog *c, uint16_t suit)
{
    return c->price[suit] >= ARCADE_TOP_PRICE;
}

/* Every shared suit she could be given now: the top tier counts only when
   it is open to her (`with_top`). */
static bool owns_every_shared(const ArcadeWardrobe *w, const ArcadeSuitCatalog *c, uint8_t girl, bool with_top)
{
    for (uint16_t suit = 1; suit < ARCADE_SUIT_END; ++suit) {
        if (c->wear[suit] == ALL_GIRLS && (with_top || !is_top(c, suit)) && !owns(w, suit, girl)) {
            return false;
        }
    }
    return true;
}

/* The cheapest suit passing `want` within [low, high] (random among equal
   prices), or ARCADE_NO_SUIT. */
static uint16_t pick_cheapest(const ArcadeWardrobe *w, const ArcadeSuitCatalog *c, uint8_t a, uint8_t b,
                              uint32_t random, SuitTest want, uint32_t low, uint32_t high)
{
    uint32_t best = UINT32_MAX;
    unsigned count = 0;

    for (uint16_t suit = 1; suit < ARCADE_SUIT_END; ++suit) {
        const uint32_t price = c->price[suit];

        if (price < low || price > high || !want(w, c, suit, a, b)) continue;
        if (price < best) {
            best = price;
            count = 0;
        }
        count += price == best;
    }
    if (count == 0) return ARCADE_NO_SUIT;
    random %= count;
    for (uint16_t suit = 1; suit < ARCADE_SUIT_END; ++suit) {
        if (c->price[suit] == best && want(w, c, suit, a, b) && random-- == 0) return suit;
    }
    return ARCADE_NO_SUIT;
}

ArcadeAwardRules arcade_award_rules(uint8_t rounds, uint8_t round, uint8_t runs_offered, bool first)
{
    ArcadeAwardRules rules;
    const bool extended_offered = runs_offered != 0u ? (runs_offered & ARCADE_RUN_EXTENDED) != 0u
                                                     : rounds == ARCADE_ROUNDS;

    rules.floor = rounds == ARCADE_ROUNDS ? 200000u : rounds == ARCADE_ROUNDS_SHORT ? 0u : 50000u;
    rules.top_now = first && rounds == ARCADE_ROUNDS && round + 1u == rounds;
    rules.top_after_rest = !extended_offered;
    return rules;
}

bool arcade_award_round(ArcadeWardrobe *wardrobe, const ArcadeSuitCatalog *catalog, uint8_t girl,
                        uint8_t partner, uint32_t random, ArcadeAward *award)
{
    const ArcadeAwardRules rules = {0u, false, true};

    return arcade_award_round_by_value(wardrobe, catalog, girl, partner, random, &rules, award);
}

bool arcade_award_round_by_value(ArcadeWardrobe *wardrobe, const ArcadeSuitCatalog *catalog, uint8_t girl,
                                 uint8_t partner, uint32_t random, const ArcadeAwardRules *rules,
                                 ArcadeAward *award)
{
    const uint8_t girls[2] = {girl, partner};
    const uint32_t below_top = ARCADE_TOP_PRICE - 1u;
    bool had_shared[2] = {false, false};
    uint16_t suit = ARCADE_NO_SUIT;

    memset(award, 0, sizeof *award);
    if (rules->top_now) {
        suit = pick_cheapest(wardrobe, catalog, girl, partner, random, shared_neither_owns, ARCADE_TOP_PRICE, UINT32_MAX);
        if (suit == ARCADE_NO_SUIT) {
            suit = pick_cheapest(wardrobe, catalog, girl, partner, random, shared_one_lacks, ARCADE_TOP_PRICE, UINT32_MAX);
        }
    }
    /* Below the top tier: from the floor up, then under it; new to both
       first, then one either lacks. */
    if (suit == ARCADE_NO_SUIT) suit = pick_cheapest(wardrobe, catalog, girl, partner, random, shared_neither_owns, rules->floor, below_top);
    if (suit == ARCADE_NO_SUIT) suit = pick_cheapest(wardrobe, catalog, girl, partner, random, shared_neither_owns, 0u, below_top);
    if (suit == ARCADE_NO_SUIT) suit = pick_cheapest(wardrobe, catalog, girl, partner, random, shared_one_lacks, rules->floor, below_top);
    if (suit == ARCADE_NO_SUIT) suit = pick_cheapest(wardrobe, catalog, girl, partner, random, shared_one_lacks, 0u, below_top);
    if (suit == ARCADE_NO_SUIT && rules->top_after_rest) {
        suit = pick_cheapest(wardrobe, catalog, girl, partner, random, shared_neither_owns, ARCADE_TOP_PRICE, UINT32_MAX);
        if (suit == ARCADE_NO_SUIT) {
            suit = pick_cheapest(wardrobe, catalog, girl, partner, random, shared_one_lacks, ARCADE_TOP_PRICE, UINT32_MAX);
        }
    }
    award->shared = suit;
    if (award->shared != ARCADE_NO_SUIT) {
        had_shared[0] = owns(wardrobe, award->shared, girl);
        had_shared[1] = owns(wardrobe, award->shared, partner);
        wardrobe->owned[award->shared] |= (uint8_t)((1u << girl) | (1u << partner));
    }
    /* A girl who now owns every shared suit she can get, and got nothing
       new from the shared one, gets one only she can wear instead. */
    for (unsigned i = 0; i < 2; ++i) {
        if (i == 1 && partner == girl) {
            break;
        }
        if (!owns_every_shared(wardrobe, catalog, girls[i], rules->top_after_rest) ||
            (award->shared != ARCADE_NO_SUIT && !had_shared[i])) {
            continue;
        }
        award->exclusive[i] = pick(wardrobe, catalog, girls[i], girls[i], random, exclusive_lacking);
        if (award->exclusive[i] != ARCADE_NO_SUIT) {
            wardrobe->owned[award->exclusive[i]] |= (uint8_t)(1u << girls[i]);
        }
    }
    return award->shared != ARCADE_NO_SUIT || award->exclusive[0] != ARCADE_NO_SUIT ||
           award->exclusive[1] != ARCADE_NO_SUIT;
}

void arcade_share_suits(ArcadeWardrobe *wardrobe, const ArcadeSuitCatalog *catalog, const uint16_t *suits,
                        size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        const uint16_t suit = suits[i];

        if (suit > ARCADE_NO_SUIT && suit < ARCADE_SUIT_END) {
            wardrobe->owned[suit] |= catalog->wear[suit];
        }
    }
}

unsigned arcade_owned_count(const ArcadeWardrobe *wardrobe, uint8_t girl)
{
    unsigned count = 0;

    for (uint16_t suit = 1; suit < ARCADE_SUIT_END; ++suit) {
        count += owns(wardrobe, suit, girl);
    }
    return count;
}

/* ---- High scores ------------------------------------------------------- */

int arcade_high_score_rank(const ArcadeHighScores *table, uint32_t score)
{
    if (score == 0u) {
        return -1; /* a run that won nothing does not enter the table */
    }
    for (unsigned rank = 0; rank < table->count; ++rank) {
        if (score > table->entry[rank].score) {
            return (int)rank;
        }
    }
    return table->count < ARCADE_HIGH_SCORES ? (int)table->count : -1;
}

int arcade_high_score_insert(ArcadeHighScores *table, const ArcadeHighScore *entry)
{
    const int rank = arcade_high_score_rank(table, entry->score);
    unsigned last;

    if (rank < 0) {
        return -1;
    }
    last = table->count < ARCADE_HIGH_SCORES ? table->count : ARCADE_HIGH_SCORES - 1u;
    memmove(&table->entry[rank + 1], &table->entry[rank], (last - (unsigned)rank) * sizeof table->entry[0]);
    table->entry[rank] = *entry;
    table->entry[rank].name[ARCADE_NAME_LENGTH] = '\0';
    if (table->count < ARCADE_HIGH_SCORES) {
        ++table->count;
    }
    return rank;
}

/* ---- Name entry -------------------------------------------------------- */

static const char LETTERS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ ";
enum { LETTER_COUNT = sizeof LETTERS - 1 };

static unsigned letter_index(char c)
{
    const char *at = strchr(LETTERS, c);

    return at && c ? (unsigned)(at - LETTERS) : 0u;
}

void arcade_name_begin(ArcadeNameEntry *entry)
{
    memset(entry, 0, sizeof *entry);
    memset(entry->name, 'A', ARCADE_NAME_LENGTH);
}

void arcade_name_input(ArcadeNameEntry *entry, ArcadeNameInput input)
{
    char *letter;

    if (entry->done) {
        return;
    }
    letter = &entry->name[entry->cursor];
    switch (input) {
    case ARCADE_NAME_UP:
        *letter = LETTERS[(letter_index(*letter) + 1u) % LETTER_COUNT];
        break;
    case ARCADE_NAME_DOWN:
        *letter = LETTERS[(letter_index(*letter) + LETTER_COUNT - 1u) % LETTER_COUNT];
        break;
    case ARCADE_NAME_CONFIRM:
        if (++entry->cursor >= ARCADE_NAME_LENGTH) {
            entry->cursor = ARCADE_NAME_LENGTH - 1;
            entry->done = true;
        }
        break;
    case ARCADE_NAME_BACK:
        if (entry->cursor > 0) {
            --entry->cursor;
        }
        break;
    }
}

/* ---- A run --------------------------------------------------------------- */

void arcade_run_reset(ArcadeRun *run)
{
    memset(run, 0, sizeof *run);
    run->state = ARCADE_ATTRACT;
    run->girl = ARCADE_NO_GIRL;
    run->partner = ARCADE_NO_GIRL;
}

bool arcade_run_start(ArcadeRun *run, ArcadeCoins *coins, const ArcadeConfig *config)
{
    if (run->state != ARCADE_ATTRACT || !arcade_spend_credit(coins, config)) {
        return false;
    }
    arcade_run_reset(run);
    run->state = ARCADE_SELECT;
    run->rounds = run_length(config->rounds);
    return true;
}

void arcade_run_team(ArcadeRun *run, uint8_t girl, uint8_t partner)
{
    if (run->state != ARCADE_SELECT) {
        return;
    }
    run->girl = girl;
    run->partner = partner;
    run->state = ARCADE_MATCH;
}

static uint32_t schedule_random(uint32_t *state)
{
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

bool arcade_opponent_schedule(uint8_t girl, uint8_t partner, uint32_t seed, uint8_t out[ARCADE_ROUNDS][2])
{
    uint8_t pool[ARCADE_GIRLS], pairs[ARCADE_GIRLS * ARCADE_GIRLS / 2][2];
    unsigned pool_count = 0, pair_count = 0;
    uint32_t state = seed != 0u ? seed : 0x9E3779B9u;

    if (girl >= ARCADE_GIRLS || partner >= ARCADE_GIRLS || girl == partner) return false;
    for (uint8_t g = 0; g < ARCADE_GIRLS; ++g) {
        if (g != girl && g != partner) pool[pool_count++] = g;
    }
    for (unsigned a = 0; a < pool_count; ++a) {
        for (unsigned b = a + 1u; b < pool_count; ++b) {
            pairs[pair_count][0] = pool[a];
            pairs[pair_count][1] = pool[b];
            ++pair_count;
        }
    }
    /* Random greedy draws; with 6 girls and 15 pairs one almost always
       works at once. The last attempt drops the three-times limit. */
    for (unsigned attempt = 0; attempt < 400u; ++attempt) {
        const unsigned limit = attempt < 399u ? 3u : ARCADE_ROUNDS;
        bool used[ARCADE_GIRLS * ARCADE_GIRLS / 2] = {false};
        unsigned uses[ARCADE_GIRLS] = {0};
        unsigned round;

        for (round = 0; round < ARCADE_ROUNDS; ++round) {
            unsigned candidates[ARCADE_GIRLS * ARCADE_GIRLS / 2], count = 0;

            for (unsigned p = 0; p < pair_count; ++p) {
                const uint8_t a = pairs[p][0], b = pairs[p][1];

                if (used[p] || uses[a] >= limit || uses[b] >= limit) continue;
                if (round > 0u && (a == out[round - 1u][0] || a == out[round - 1u][1] ||
                                   b == out[round - 1u][0] || b == out[round - 1u][1])) {
                    continue;
                }
                candidates[count++] = p;
            }
            if (count == 0u) break;
            {
                const unsigned p = candidates[schedule_random(&state) % count];
                const bool swap = (schedule_random(&state) & 1u) != 0u;

                used[p] = true;
                ++uses[pairs[p][0]];
                ++uses[pairs[p][1]];
                out[round][0] = pairs[p][swap ? 1 : 0];
                out[round][1] = pairs[p][swap ? 0 : 1];
            }
        }
        if (round == ARCADE_ROUNDS) return true;
    }
    return false;
}

const ArcadeRoundSetup *arcade_run_round(const ArcadeRun *run, const ArcadeConfig *config)
{
    const uint8_t rounds = run_length(run->rounds);

    return &config->ladder[run->round < rounds ? run->round : rounds - 1u];
}

static void begin_name_entry(ArcadeRun *run)
{
    run->state = ARCADE_NAME_ENTRY;
    arcade_name_begin(&run->name);
}

void arcade_run_match_over(ArcadeRun *run, const ArcadeConfig *config, const ArcadeMatchResult *result,
                           ArcadeWardrobe *wardrobe, const ArcadeSuitCatalog *catalog, uint32_t random,
                           unsigned fps)
{
    if (run->state != ARCADE_MATCH) {
        return;
    }
    if (!result->won) {
        run->state = ARCADE_CONTINUE;
        run->continue_frames_left = (uint32_t)config->continue_seconds * (fps ? fps : 60u);
        return;
    }
    run->score += result->prize;
    for (unsigned n = 0; n < (config->suits_per_round ? config->suits_per_round : 1u); ++n) {
        ArcadeAward award;
        ArcadeWardrobe before = *wardrobe;

        const ArcadeAwardRules rules = arcade_award_rules(run_length(run->rounds), run->round, config->runs_offered, n == 0u);

        if (!arcade_award_round_by_value(wardrobe, catalog, run->girl, run->partner, random + n * 7919u, &rules,
                                         &award)) {
            break;
        }
        if (award.shared != ARCADE_NO_SUIT && run->awarded_count < ARCADE_ROUNDS * 2) {
            run->awarded[run->awarded_count++] = award.shared;
        }
        /* Suits nobody owned before: this run unlocked them first. */
        {
            const uint16_t got[3] = {award.shared, award.exclusive[0], award.exclusive[1]};

            for (unsigned i = 0; i < 3u; ++i) {
                if (got[i] != ARCADE_NO_SUIT && before.owned[got[i]] == 0u &&
                    run->firsts_count < sizeof run->firsts / sizeof run->firsts[0]) {
                    run->firsts[run->firsts_count++] = got[i];
                }
            }
        }
    }
    if (++run->round >= run_length(run->rounds)) {
        run->state = ARCADE_ENDING;
    }
}

void arcade_run_continue_frame(ArcadeRun *run, ArcadeCoins *coins, const ArcadeConfig *config, bool start)
{
    if (run->state != ARCADE_CONTINUE) {
        return;
    }
    if (start && arcade_spend_credit(coins, config)) {
        ++run->continues;
        run->score -= (uint32_t)((uint64_t)run->score * config->continue_penalty_percent / 100u);
        run->state = ARCADE_MATCH;
        return;
    }
    if (run->continue_frames_left > 0) {
        --run->continue_frames_left;
    }
    if (run->continue_frames_left == 0) {
        begin_name_entry(run);
    }
}

void arcade_run_ending_done(ArcadeRun *run, ArcadeWardrobe *wardrobe, const ArcadeSuitCatalog *catalog)
{
    if (run->state != ARCADE_ENDING) {
        return;
    }
    arcade_share_suits(wardrobe, catalog, run->awarded, run->awarded_count);
    begin_name_entry(run);
}

bool arcade_run_wants_name(const ArcadeRun *run, const ArcadeHighScores *table)
{
    return arcade_high_score_rank(table, run->score) >= 0 || run->firsts_count > 0u;
}

void arcade_run_sign_unlocks(const ArcadeRun *run, char unlocked_by[][ARCADE_NAME_LENGTH])
{
    for (unsigned i = 0; i < run->firsts_count; ++i) {
        const uint16_t suit = run->firsts[i];

        if (suit > ARCADE_NO_SUIT && suit < ARCADE_SUIT_END && unlocked_by[suit][0] == 0) {
            memcpy(unlocked_by[suit], run->name.name, ARCADE_NAME_LENGTH);
        }
    }
}

uint8_t arcade_run_cleared(const ArcadeRun *run)
{
    return run->round;
}

int arcade_run_finish(ArcadeRun *run, ArcadeHighScores *table)
{
    ArcadeHighScore entry;
    int rank;

    if (run->state != ARCADE_NAME_ENTRY || !run->name.done) {
        return -1;
    }
    memset(&entry, 0, sizeof entry);
    memcpy(entry.name, run->name.name, ARCADE_NAME_LENGTH);
    entry.girl = run->girl;
    entry.partner = run->partner;
    entry.rounds_cleared = run->round;
    entry.rounds_total = run_length(run->rounds);
    entry.score = run->score;
    rank = arcade_high_score_insert(table, &entry);
    arcade_run_reset(run);
    return rank;
}

/* ---- Second player ----------------------------------------------------- */

ArcadeVersusOutcome arcade_versus_match_over(ArcadeVersus *versus, bool owner_won)
{
    if (owner_won) {
        versus->rematch_used = false;
        return ARCADE_VS_OWNER_CONTINUES;
    }
    if (!versus->rematch_used) {
        return ARCADE_VS_REMATCH_OFFERED;
    }
    versus->rematch_used = false;
    return ARCADE_VS_HANDOVER;
}

ArcadeVersusOutcome arcade_versus_rematch_answer(ArcadeVersus *versus, bool taken)
{
    if (taken) {
        versus->rematch_used = true;
        return ARCADE_VS_REMATCH;
    }
    versus->rematch_used = false;
    return ARCADE_VS_HANDOVER;
}

/* ---- The arcade file ---------------------------------------------------- */

/* Layout, little-endian:
     magic "DXAR", u32 version, u32 body size,
     body: owned[ARCADE_SUIT_END], u8 score count, then ARCADE_HIGH_SCORES
           entries of name[4], girl, partner, rounds cleared, run length (0 = 8), u32 score,
           u32 coins, u32 runs, u32 clears,
           (version 2) u16 credits, u8 coins towards the next credit, pad,
           (version 3) unlocked_by[ARCADE_SUIT_END][3] initials, 0 = none,
           (version 4) operator settings: saved, coins per credit, free play,
           continue seconds, suits per round, rounds, runs offered,
           clean attract (0 unset, 1 on, 2 off), attract demo (same), pad[3],
     u32 checksum of the body (FNV-1a). */
enum {
    FILE_VERSION = 4,
    HEADER_SIZE = 12,
    ENTRY_SIZE = 12,
    BODY_SIZE_V1 = ARCADE_SUIT_END + 1 + ARCADE_HIGH_SCORES * ENTRY_SIZE + 12,
    BODY_SIZE_V2 = BODY_SIZE_V1 + 4,
    BODY_SIZE_V3 = BODY_SIZE_V2 + ARCADE_SUIT_END * ARCADE_NAME_LENGTH,
    SETTINGS_AT = BODY_SIZE_V3,
    BODY_SIZE = BODY_SIZE_V3 + 12,
    FILE_SIZE_V1 = HEADER_SIZE + BODY_SIZE_V1 + 4,
    FILE_SIZE = HEADER_SIZE + BODY_SIZE + 4
};

static void put32(uint8_t *at, uint32_t value)
{
    at[0] = (uint8_t)value;
    at[1] = (uint8_t)(value >> 8);
    at[2] = (uint8_t)(value >> 16);
    at[3] = (uint8_t)(value >> 24);
}

static uint32_t get32(const uint8_t *at)
{
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;
}

static uint32_t checksum(const uint8_t *data, size_t size)
{
    uint32_t hash = 2166136261u;

    for (size_t i = 0; i < size; ++i) {
        hash = (hash ^ data[i]) * 16777619u;
    }
    return hash;
}

size_t arcade_progress_size(void)
{
    return FILE_SIZE;
}

void arcade_progress_write(const ArcadeProgress *progress, uint8_t *out)
{
    uint8_t *body = out + HEADER_SIZE;
    uint8_t *at = body;

    memset(out, 0, FILE_SIZE);
    memcpy(out, "DXAR", 4);
    put32(out + 4, FILE_VERSION);
    put32(out + 8, BODY_SIZE);
    memcpy(at, progress->wardrobe.owned, ARCADE_SUIT_END);
    at += ARCADE_SUIT_END;
    *at++ = progress->scores.count;
    for (unsigned i = 0; i < ARCADE_HIGH_SCORES; ++i) {
        const ArcadeHighScore *entry = &progress->scores.entry[i];

        if (i < progress->scores.count) {
            memcpy(at, entry->name, ARCADE_NAME_LENGTH);
            at[4] = entry->girl;
            at[5] = entry->partner;
            at[6] = entry->rounds_cleared;
            at[7] = entry->rounds_total;
            put32(at + 8, entry->score);
        }
        at += ENTRY_SIZE;
    }
    put32(at, progress->total_coins);
    put32(at + 4, progress->total_runs);
    put32(at + 8, progress->total_clears);
    at[12] = (uint8_t)progress->credits;
    at[13] = (uint8_t)(progress->credits >> 8);
    at[14] = progress->coins;
    memcpy(at + 16, progress->unlocked_by, sizeof progress->unlocked_by);
    {
        const ArcadeSettings *set = &progress->settings;
        uint8_t *field = body + SETTINGS_AT;

        field[0] = set->saved ? 1u : 0u;
        field[1] = set->coins_per_credit;
        field[2] = set->free_play ? 1u : 0u;
        field[3] = set->continue_seconds;
        field[4] = set->suits_per_round;
        field[5] = set->rounds;
        field[6] = set->runs_offered;
        field[7] = set->saved ? (set->clean_attract ? 1u : 2u) : 0u;
        field[8] = set->saved ? (set->attract_demo ? 1u : 2u) : 0u;
    }
    put32(body + BODY_SIZE, checksum(body, BODY_SIZE));
}

bool arcade_progress_read(ArcadeProgress *progress, const uint8_t *in, size_t size)
{
    const uint8_t *body = in + HEADER_SIZE;
    const uint8_t *at = body;

    memset(progress, 0, sizeof *progress);
    if (size < HEADER_SIZE || memcmp(in, "DXAR", 4) != 0) return false;
    const uint32_t version = get32(in + 4);
    const size_t body_size = version == 1u ? BODY_SIZE_V1 : version == 2u ? BODY_SIZE_V2
                           : version == 3u ? BODY_SIZE_V3 : BODY_SIZE;
    if (version < 1u || version > FILE_VERSION || size != HEADER_SIZE + body_size + 4u ||
        get32(in + 8) != body_size || get32(body + body_size) != checksum(body, body_size) ||
        body[ARCADE_SUIT_END] > ARCADE_HIGH_SCORES) {
        return false;
    }
    memcpy(progress->wardrobe.owned, at, ARCADE_SUIT_END);
    at += ARCADE_SUIT_END;
    progress->scores.count = *at++;
    for (unsigned i = 0; i < progress->scores.count; ++i) {
        ArcadeHighScore *entry = &progress->scores.entry[i];
        const uint8_t *record = at + i * ENTRY_SIZE;

        memcpy(entry->name, record, ARCADE_NAME_LENGTH);
        entry->name[ARCADE_NAME_LENGTH] = '\0';
        entry->girl = record[4];
        entry->partner = record[5];
        entry->rounds_cleared = record[6];
        entry->rounds_total = record[7] != 0u ? record[7] : ARCADE_ROUNDS; /* older files: 8 */
        entry->score = get32(record + 8);
    }
    at += ARCADE_HIGH_SCORES * ENTRY_SIZE;
    progress->total_coins = get32(at);
    progress->total_runs = get32(at + 4);
    progress->total_clears = get32(at + 8);
    if (version >= 2u) {
        progress->credits = (uint16_t)(at[12] | at[13] << 8);
        progress->coins = at[14];
    }
    if (version >= 3u) memcpy(progress->unlocked_by, at + 16, sizeof progress->unlocked_by);
    if (version >= 4u) {
        ArcadeSettings *set = &progress->settings;
        const uint8_t *field = body + SETTINGS_AT;

        set->saved = field[0] != 0u;
        set->coins_per_credit = field[1];
        set->free_play = field[2] != 0u;
        set->continue_seconds = field[3];
        set->suits_per_round = field[4];
        set->rounds = field[5];
        set->runs_offered = field[6];
        set->clean_attract = field[7] != 2u;
        set->attract_demo = field[8] != 2u;
    }
    return true;
}

void arcade_settings_store(ArcadeSettings *settings, const ArcadeConfig *config)
{
    settings->saved = true;
    settings->coins_per_credit = config->coins_per_credit;
    settings->free_play = config->free_play;
    settings->continue_seconds = config->continue_seconds;
    settings->suits_per_round = config->suits_per_round;
    settings->rounds = config->rounds;
    settings->runs_offered = config->runs_offered;
    settings->clean_attract = config->clean_attract;
    settings->attract_demo = config->attract_demo;
}

void arcade_settings_apply(const ArcadeSettings *settings, ArcadeConfig *config)
{
    if (!settings->saved) return;
    if (settings->coins_per_credit >= 1u && settings->coins_per_credit <= 9u) {
        config->coins_per_credit = settings->coins_per_credit;
    }
    config->free_play = settings->free_play;
    config->clean_attract = settings->clean_attract;
    config->attract_demo = settings->attract_demo;
    if (settings->continue_seconds >= 5u && settings->continue_seconds <= 60u) {
        config->continue_seconds = settings->continue_seconds;
    }
    if (settings->suits_per_round == 1u || settings->suits_per_round == 2u) {
        config->suits_per_round = settings->suits_per_round;
    }
    if (settings->rounds == ARCADE_ROUNDS_SHORT || settings->rounds == ARCADE_ROUNDS_REGULAR ||
        settings->rounds == ARCADE_ROUNDS) {
        arcade_config_set_rounds(config, settings->rounds);
    }
    arcade_config_set_offered(config, (uint8_t)(settings->runs_offered & ARCADE_RUN_ALL));
}
