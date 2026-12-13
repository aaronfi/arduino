#include <array>
#include <cstring>
#include <map>
#include <utility>
#include <vector>

#include "test_helpers.h"
#include "conways_game_of_life/conways_game_of_life.ino"

typedef std::array<uint32_t, HEIGHT> Board;

static Board currentBoard()
{
    Board b;
    memcpy(b.data(), board, sizeof board);
    return b;
}

static void loadBoard(const Board &b)
{
    memcpy(board, b.data(), sizeof board);
}

// Reference implementation: counts each cell's neighbors one at a time. Off-board cells are dead.
static Board naiveStep(const Board &b)
{
    auto alive = [&](int x, int y) {
        return x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT && ((b[y] >> x) & 1);
    };
    Board next{};
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            int neighbors = 0;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++)
                    if (dx || dy) neighbors += alive(x + dx, y + dy);
            if (neighbors == 3 || (neighbors == 2 && alive(x, y))) next[y] |= 1u << x;
        }
    }
    return next;
}

// The exact answer, by remembering every board: the generation where the cycle starts, and its period.
static std::pair<int, int> findCycle(Board b)
{
    std::map<Board, int> seen;
    for (int gen = 0; gen < 20000; gen++) {
        auto it = seen.find(b);
        if (it != seen.end()) return {it->second, gen - it->second};
        seen[b] = gen;
        b = naiveStep(b);
    }
    return {-1, -1};
}

// The generation where repeatsRecentGeneration() first returns true, or -1.
static int detectCycle(const Board &start, int maxGenerations)
{
    loadBoard(start);
    forgetHistory();
    for (int gen = 0; gen < maxGenerations; gen++) {
        if (repeatsRecentGeneration()) return gen;
        stepBoard();
    }
    return -1;
}

static uint32_t rngState = 12345;
static uint32_t nextRandom()
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return rngState;
}

static void testStepMatchesNaiveRules()
{
    for (int trial = 0; trial < 3000; trial++) {
        Board b;
        for (auto &row : b) {
            row = nextRandom();
            switch (trial % 4) {  // vary the density
                case 1: row &= nextRandom(); break;
                case 2: row |= nextRandom(); break;
                case 3: row &= nextRandom() & nextRandom(); break;
            }
        }
        loadBoard(b);
        for (int gen = 0; gen < 20; gen++) {
            b = naiveStep(b);
            stepBoard();
            if (currentBoard() != b) {
                CHECK(false, "stepBoard differs from the naive rules (trial %d, generation %d)", trial, gen);
                break;
            }
        }
    }
}

static void testKnownOscillators()
{
    struct Pattern {
        const char *name;
        int period;
        std::vector<std::pair<int, int>> cells;  // (x, y)
    };
    std::vector<Pattern> patterns = {
        {"block", 1, {{10, 10}, {11, 10}, {10, 11}, {11, 11}}},
        {"blinker", 2, {{9, 10}, {10, 10}, {11, 10}}},
        {"pulsar", 3, {}},
        {"pentadecathlon", 15, {}},
    };
    for (int a : {2, 7, 9, 14})
        for (int b : {4, 5, 6, 10, 11, 12}) {
            patterns[2].cells.push_back({a + 8, b + 8});
            patterns[2].cells.push_back({b + 8, a + 8});
        }
    for (int x = 11; x < 21; x++) patterns[3].cells.push_back({x, 15});

    for (auto &pattern : patterns) {
        Board b{};
        for (auto &cell : pattern.cells) b[cell.second] |= 1u << cell.first;
        auto cycle = findCycle(b);
        int detectedAt = detectCycle(b, 500);
        printf("  %-15s period %2d, cycle starts at generation %d, detected at generation %d\n",
               pattern.name, cycle.second, cycle.first, detectedAt);
        CHECK(cycle.second == pattern.period, "%s: expected period %d", pattern.name, pattern.period);
        CHECK(detectedAt == cycle.first + cycle.second, "%s: detected late or early", pattern.name);
    }
}

// Starting from real randomizeBoard() boards, detection happens exactly when the first board repeats.
static void testRandomBoardsDetectedExactly()
{
    const int BOARDS = 1000;
    std::map<int, int> periodCounts;
    for (int i = 0; i < BOARDS; i++) {
        srandom(1000 + i);
        randomizeBoard();
        Board start = currentBoard();
        auto cycle = findCycle(start);
        if (cycle.second < 0) continue;
        periodCounts[cycle.second]++;

        int expected = cycle.second <= HISTORY_LENGTH ? cycle.first + cycle.second : -1;
        int detectedAt = detectCycle(start, cycle.first + cycle.second + HISTORY_LENGTH + 1);
        CHECK(detectedAt == expected, "random board %d: period %d starting at %d, detected at %d",
              i, cycle.second, cycle.first, detectedAt);
    }
    printf("  periods across %d random boards:", BOARDS);
    for (auto &entry : periodCounts) printf("  %d (x%d)", entry.first, entry.second);
    printf("\n");
}

static void testDrawBoard()
{
    Board b{};
    b[3] = 1u << 30;
    b[31] = 1u;
    loadBoard(b);
    fakeMillis = COLOR_SCROLL_MS * 7;
    drawBoard();
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            bool lit = (b[y] >> x) & 1;
            CRGB expected = lit ? ColorFromPalette(colorPalette, x * (256 / WIDTH) + 7, 255) : CRGB(CRGB::Black);
            CHECK(leds[x + y * WIDTH] == expected, "pixel (%d, %d) has the wrong color", x, y);
        }
    }
}

// A full run ends SHOWCASE_GENERATIONS after the cycle is found, or at MAX_GENERATIONS.
static void testLoopRunLength()
{
    srandom(42);
    randomizeBoard();
    Board start = currentBoard();
    auto cycle = findCycle(start);
    int expected = cycle.first + cycle.second < MAX_GENERATIONS ? cycle.first + cycle.second + SHOWCASE_GENERATIONS
                                                                : MAX_GENERATIONS;
    srandom(42);
    FastLED.showCount = 0;
    loop();
    int generations = FastLED.showCount / FRAMES_PER_GENERATION;
    printf("  one loop() ran %d generations\n", generations);
    CHECK(generations == expected, "loop() ran %d generations, expected %d", generations, expected);
}

int main()
{
    testStepMatchesNaiveRules();
    testKnownOscillators();
    testRandomBoardsDetectedExactly();
    testDrawBoard();
    testLoopRunLength();
    return finishTests();
}
