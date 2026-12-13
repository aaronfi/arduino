#include "config.h"           // defines NUM_LEDS; used here and also in our custom library, CustomCRGBArray
#include "FastLED.h"          // FastLED library to control the LEDs
#include "CustomCRGBArray.h"

#define DATA_PIN 2

const uint8_t WIDTH = 32;
const uint8_t HEIGHT = 32;
static_assert(WIDTH * HEIGHT == NUM_LEDS, "display size must match the LED panel");

// ---- Tuning knobs. Times are counted in ticks of TICK_MS milliseconds. ----

const uint8_t TICK_MS = 10;
const uint8_t BRIGHTNESS = 25;
const uint8_t LINES_PER_LEVEL = 10;

// Ticks for gravity to pull the piece down one row, starting at level 1. Levels past the end of
// the table keep its last entry.
const uint8_t GRAVITY_TICKS[] PROGMEM = {48, 36, 27, 21, 17, 14, 12, 11, 10, 9, 9, 8, 8, 7, 7, 6, 6, 5, 5, 4, 4, 3, 2, 1};
const uint8_t GRAVITY_LEVELS = sizeof GRAVITY_TICKS;

// The computer player's reflexes. These stay fixed while gravity speeds up, so eventually the
// player can no longer reach the far side of the well in time, and the stack overflows.
const uint8_t THINK_TICKS = 15;      // pause after a piece appears, before its first move
const uint8_t MOVE_TICKS = 7;        // between rotations and sideways steps
const uint8_t SOFT_DROP_TICKS = 3;   // per row, once the piece is lined up

// The computer player's judgment: it scores every placement it can reach (higher is better).
// It stacks up the left nine columns and keeps the rightmost one open for an I piece, aiming to
// clear four rows at a time, unless the stack gets dangerously high.
const uint8_t JUDGMENT_NOISE = 40;    // random fuzz added to each placement's score
const uint8_t BLUNDER_PERCENT = 2;   // chance of taking the second-best placement instead
const uint8_t SHORTLIST_SIZE = 4;    // how many placements get a second look, considering the next piece
const uint8_t PATIENT_HEIGHT = 6;    // stack height (in rows) up to which it holds out for four-row clears
const uint8_t DANGER_HEIGHT = 11;    // stack height where clearing any rows takes priority
const int16_t W_LANDING_HEIGHT = 45; // per row above the floor where the piece's bottom lands
const int16_t W_ROW_TRANSITION = 32;
const int16_t W_COL_TRANSITION = 93;
const int16_t W_HOLE = 79;           // per empty cell with a block somewhere above it
const int16_t W_WELL_DEPTH = 34;     // per unit of cumulative well depth
const int16_t W_WELL_FILLED = 150;   // per block in the I-piece well
const int16_t W_TETRIS = 800;        // for clearing four rows at once
const int16_t W_SURVIVAL_LINE = 150; // per row cleared, while in danger
const int16_t W_WASTED_LINE = 250;   // per row cleared fewer than four at a time; tapers off to nothing
                                     // as the stack rises from PATIENT_HEIGHT to DANGER_HEIGHT
const int16_t W_TOPPED_OUT = 10000;  // for blocking the spot where new pieces appear

// Animation lengths.
const uint8_t LOCK_FLASH_TICKS = 10;      // a piece glows briefly as it locks into place
const uint8_t CLEAR_FLASH_TICKS = 24;     // full rows blink...
const uint8_t CLEAR_WIPE_STEP_TICKS = 5;  // ...then vanish from the middle outward, a column pair per step
const uint8_t CELEBRATE_TICKS = 150;      // the walls go rainbow after a four-row clear
const uint8_t LEVEL_FLASH_TICKS = 100;    // the level number blinks after it goes up
const uint8_t GAME_OVER_BLINK_TICKS = 100;      // when the stack overflows, it blinks...
const uint8_t GAME_OVER_CURTAIN_STEP_TICKS = 4;  // ...the well fills with gray from the bottom, a row per step...
const uint16_t GAME_OVER_HOLD_TICKS = 300;       // ...stays that way for a few seconds...
const uint8_t GAME_OVER_WIPE_STEP_TICKS = 3;     // ...then empties from the top, and the next game begins

// Colors. The *_SCALE values are out of 255.
const uint8_t GHOST_SCALE = 45;       // outline of where the falling piece would land
const uint8_t CELL_SHADE_SCALE = 150; // the bottom-right pixel of each block, for a beveled look
const uint8_t WALL_SCALE = 90;
const uint8_t METER_EMPTY_SCALE = 25;
const uint8_t GAME_OVER_DIM_SCALE = 50;
const CRGB GAME_OVER_GRAY(70, 70, 70);

// ---- Layout ----

const uint8_t COLS = 10;
const uint8_t VISIBLE_ROWS = 15;
const uint8_t HIDDEN_ROWS = 2;  // above the visible well; new pieces appear here and slide into view
const uint8_t ROWS = HIDDEN_ROWS + VISIBLE_ROWS;
const uint8_t SPAWN_ROW = 0;        // where the top of each new piece appears
const uint8_t WELL_COL = COLS - 1;  // the column the player keeps open for I pieces

const uint8_t CELL = 2;  // each block is 2x2 pixels
const uint8_t FIELD_LEFT = 1;                          // pixel x of column 0, inside the left wall
const int8_t FIELD_TOP = 1 - CELL * HIDDEN_ROWS;       // pixel y of row 0; only the lowest pixel row of the hidden rows shows
const uint8_t FIELD_RIGHT = FIELD_LEFT + CELL * COLS;  // pixel x of the right wall
const uint8_t FIELD_BOTTOM = FIELD_TOP + CELL * ROWS;  // pixel y of the floor
const uint8_t PANEL_LEFT = FIELD_RIGHT + 1;            // the side panel: next piece, level, lines
const uint8_t PANEL_WIDTH = WIDTH - PANEL_LEFT;
const uint8_t NEXT_PIECE_TOP = 2;
const uint8_t LEVEL_TOP = 9;
const uint8_t METER_BOTTOM = HEIGHT - 2;
static_assert(FIELD_BOTTOM == HEIGHT - 1, "the well should fill the display's height");
static_assert(LINES_PER_LEVEL <= METER_BOTTOM - LEVEL_TOP - 6, "the lines meter must fit below the level number");

// ---- Pieces ----

// Spawn orientation of each piece: the top two rows of its rotation box, '#' = block.
const uint8_t PIECE_TYPES = 7;
const char SPAWN_ART[PIECE_TYPES][9] PROGMEM = {
    "....####",  // I
    "##..##..",  // O
    ".#..###.",  // T
    ".##.##..",  // S
    "##...##.",  // Z
    "#...###.",  // J
    "..#.###.",  // L
};
const uint8_t BOX_SIZE[PIECE_TYPES] = {4, 2, 3, 3, 3, 3, 3};
const CRGB PIECE_COLORS[PIECE_TYPES] = {
    CRGB(0, 255, 255),  // I: cyan
    CRGB(255, 190, 0),  // O: yellow
    CRGB(170, 0, 255),  // T: purple
    CRGB(0, 255, 0),    // S: green
    CRGB(255, 0, 0),    // Z: red
    CRGB(0, 40, 255),   // J: blue
    CRGB(255, 80, 0),   // L: orange
};

// 3x5 digits for the level number, row by row, '#' = lit.
const char DIGIT_FONT[10][16] PROGMEM = {
    "####.##.##.####", ".#.##..#..#.###", "###..#####..###", "###..####..####", "#.##.####..#..#",
    "####..###..####", "####..####.####", "###..#..#..#..#", "####.#####.####", "####.####..####",
};

CustomCRGBArray<NUM_LEDS> leds;

// Each rotation of each piece as a 4x4 bitmap: bit 4 * row + column.
uint16_t shapes[PIECE_TYPES][4];

// ---- The well ----
// One uint16_t per row, with column c at bit c + WALL_BITS. The bits outside the well are always
// set, so a piece poking past either side collides with them like it would with a block.
const uint8_t WALL_BITS = 2;
const uint16_t EMPTY_ROW = 0xF003;
const uint16_t FULL_ROW = 0xFFFF;
static_assert(COLS + WALL_BITS + 4 == 16, "a row and the wall bits on each side must fill a uint16_t");

uint16_t field[ROWS];
uint8_t cellColor[ROWS][COLS];  // piece type + 1 of each settled block; 0 = empty

struct Falling {
    uint8_t type, rot;
    int8_t x, y;  // position of the piece's rotation box, in columns and rows
    uint8_t targetRot;
    int8_t targetX;
    bool dropping;      // lined up (or stuck), so soft dropping
    uint8_t inputWait;  // ticks until the player's next move
    uint8_t fallWait;   // ticks until gravity next pulls the piece down
};

enum State : uint8_t { PLAYING, CLEARING, GAME_OVER };

State state;
uint16_t stateTicks;  // ticks spent in the current state
Falling piece;        // while GAME_OVER, the piece that overflowed
Falling lastLocked;
uint8_t nextType;
uint8_t bag[PIECE_TYPES];
uint8_t bagLeft;
uint8_t level;
uint16_t lines;
uint8_t gravityTicks;
uint32_t clearingRows;  // bit r is set for each full row being cleared
uint16_t animationTicks;
uint8_t lockFlashLeft, celebrateLeft, levelFlashLeft;

const uint16_t CLEAR_TICKS = CLEAR_FLASH_TICKS + (COLS / 2) * CLEAR_WIPE_STEP_TICKS;
const uint16_t GAME_OVER_CURTAIN_START = GAME_OVER_BLINK_TICKS;
const uint16_t GAME_OVER_WIPE_START = GAME_OVER_CURTAIN_START + ROWS * GAME_OVER_CURTAIN_STEP_TICKS + GAME_OVER_HOLD_TICKS;
const uint16_t GAME_OVER_TICKS = GAME_OVER_WIPE_START + ROWS * GAME_OVER_WIPE_STEP_TICKS;
static_assert(ROWS <= 32, "clearingRows has one bit per row");

void buildShapes()
{
    for (uint8_t type = 0; type < PIECE_TYPES; type++) {
        uint16_t shape = 0;
        for (uint8_t i = 0; i < 8; i++) {
            if (pgm_read_byte(&SPAWN_ART[type][i]) == '#') {
                shape |= 1 << i;
            }
        }
        uint8_t n = BOX_SIZE[type];
        for (uint8_t rot = 0; rot < 4; rot++) {
            shapes[type][rot] = shape;
            uint16_t turned = 0;  // clockwise within the n x n box: (row, col) -> (col, n - 1 - row)
            for (uint8_t row = 0; row < n; row++) {
                for (uint8_t col = 0; col < n; col++) {
                    if (shape & (1 << (4 * row + col))) {
                        turned |= 1 << (4 * col + (n - 1 - row));
                    }
                }
            }
            shape = turned;
        }
    }
}

uint16_t pieceRowBits(uint8_t type, uint8_t rot, uint8_t row)
{
    return (shapes[type][rot] >> (4 * row)) & 0xF;
}

bool fitsIn(const uint16_t *board, uint8_t type, uint8_t rot, int8_t x, int8_t y)
{
    if (x < -WALL_BITS || x > COLS) {
        return false;
    }
    uint16_t shape = shapes[type][rot];
    for (int8_t row = y; shape; row++, shape >>= 4) {
        uint16_t bits = (shape & 0xF) << (x + WALL_BITS);
        if (bits == 0) {
            continue;
        }
        if (row >= ROWS || ((row < 0 ? EMPTY_ROW : board[row]) & bits)) {
            return false;
        }
    }
    return true;
}

bool fits(uint8_t type, uint8_t rot, int8_t x, int8_t y)
{
    return fitsIn(field, type, rot, x, y);
}

int8_t spawnX(uint8_t type)
{
    return (COLS - BOX_SIZE[type]) / 2;
}

int8_t spawnY(uint8_t type)
{
    return (shapes[type][0] & 0xF) ? SPAWN_ROW : SPAWN_ROW - 1;
}

bool fitsBetweenWalls(uint8_t type, uint8_t rot, int8_t x)
{
    if (x < -WALL_BITS || x > COLS) {
        return false;
    }
    uint16_t shape = shapes[type][rot];
    uint16_t columns = (shape | shape >> 4 | shape >> 8 | shape >> 12) & 0xF;
    return !((columns << (x + WALL_BITS)) & EMPTY_ROW);
}

// Rotates by a quarter turn (dir = 1 clockwise, -1 counterclockwise), nudging the piece sideways
// if it's up against a wall or block.
bool tryRotate(Falling &f, int8_t dir)
{
    static const int8_t KICKS[] = {0, 1, -1, 2, -2};
    uint8_t rot = (f.rot + dir) & 3;
    for (uint8_t i = 0; i < sizeof KICKS; i++) {
        if (fits(f.type, rot, f.x + KICKS[i], f.y)) {
            f.rot = rot;
            f.x += KICKS[i];
            return true;
        }
    }
    return false;
}

// The player's next input: rotate toward the target orientation first, then step toward the
// target column. Returns false once lined up, or if both are blocked.
bool makeMove(Falling &f)
{
    if (f.rot != f.targetRot && tryRotate(f, ((f.targetRot - f.rot) & 3) == 3 ? -1 : 1)) {
        return true;
    }
    if (f.x != f.targetX) {
        int8_t dir = f.targetX > f.x ? 1 : -1;
        if (fits(f.type, f.rot, f.x + dir, f.y)) {
            f.x += dir;
            return true;
        }
    }
    return false;
}

uint8_t fallInterval(const Falling &f)
{
    return (f.dropping && gravityTicks > SOFT_DROP_TICKS) ? SOFT_DROP_TICKS : gravityTicks;
}

// Advances the falling piece by one tick. Returns true when it locks: that happens when gravity
// (or the soft drop) tries to pull it down and it's resting on something.
bool stepFalling(Falling &f)
{
    if (!f.dropping && --f.inputWait == 0) {
        f.inputWait = MOVE_TICKS;
        if (!makeMove(f)) {
            f.dropping = true;
            if (f.fallWait > SOFT_DROP_TICKS) {
                f.fallWait = SOFT_DROP_TICKS;
            }
        }
    }
    if (--f.fallWait == 0) {
        f.fallWait = fallInterval(f);
        if (!fits(f.type, f.rot, f.x, f.y + 1)) {
            return true;
        }
        f.y++;
    }
    return false;
}

uint8_t stackHeight()
{
    for (uint8_t r = 0; r < ROWS; r++) {
        if (field[r] != EMPTY_ROW) {
            return ROWS - r;
        }
    }
    return 0;
}

// Finds the topmost block in each column: its row, or ROWS if the column is empty.
void findSurface(const uint16_t *board, uint8_t *surface)
{
    memset(surface, ROWS, COLS);
    uint16_t covered = EMPTY_ROW;
    for (uint8_t r = 0; r < ROWS && covered != FULL_ROW; r++) {
        uint16_t newlyCovered = board[r] & ~covered;
        if (newlyCovered) {
            for (uint8_t c = 0; c < COLS; c++) {
                if (newlyCovered & (1 << (c + WALL_BITS))) {
                    surface[c] = r;
                }
            }
            covered |= newlyCovered;
        }
    }
}

// The row a piece lands on when dropped straight down from above the stack.
int8_t dropRow(const uint8_t *surface, uint8_t type, uint8_t rot, int8_t x)
{
    uint16_t shape = shapes[type][rot];
    int8_t y = ROWS;
    for (uint8_t c = 0; c < 4; c++, shape >>= 1) {
        uint16_t column = shape & 0x1111;  // rows 0-3 of this column, at bits 0, 4, 8, and 12
        if (column) {
            int8_t bottom = (column & 0x1000) ? 3 : (column & 0x0100) ? 2 : (column & 0x0010) ? 1 : 0;
            int8_t landing = surface[x + c] - 1 - bottom;
            if (landing < y) {
                y = landing;
            }
        }
    }
    return y;
}

// Number of set bits in each 4-bit value.
const uint8_t NIBBLE_BITS[16] = {0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4};

uint8_t popcount16(uint16_t bits)
{
    return NIBBLE_BITS[bits & 0xF] + NIBBLE_BITS[(bits >> 4) & 0xF] + NIBBLE_BITS[(bits >> 8) & 0xF] + NIBBLE_BITS[bits >> 12];
}

// Scores the shape of the stack; higher is better. These are Pierre Dellacherie's features for
// evaluating a Tetris board, adapted to keep the I-piece well open.
int32_t scoreShape(const uint16_t *board, uint8_t stack)
{
    const uint16_t INSIDE = (uint16_t)~EMPTY_ROW;
    const uint16_t WELL_BIT = 1 << (WELL_COL + WALL_BITS);

    // Empty rows above the stack add nothing but their two transitions, one by each wall.
    uint8_t top = 0;
    while (top < ROWS && board[top] == EMPTY_ROW) {
        top++;
    }
    uint8_t rowTransitions = 2 * top;  // filled/empty changes along each row, counting the walls as filled
    uint8_t colTransitions = 0;        // and down each column, counting the floor as filled
    if (top == ROWS) {
        colTransitions = COLS;
    } else if (top > 0) {
        colTransitions = popcount16(board[top] & INSIDE);
    }
    uint8_t holes = 0;       // empty cells with a block somewhere above
    uint8_t wellBlocks = 0;  // blocks in the I-piece well
    uint16_t covered = 0;
    for (uint8_t r = top; r < ROWS; r++) {
        uint16_t row = board[r];
        rowTransitions += popcount16((row ^ (row >> 1)) & 0x0FFE);
        uint16_t below = r + 1 < ROWS ? board[r + 1] : FULL_ROW;
        colTransitions += popcount16((row ^ below) & INSIDE);
        holes += popcount16(covered & ~row & INSIDE);
        covered |= row;
        wellBlocks += (row & WELL_BIT) != 0;
    }

    // Cumulative well depth: a gap two deep counts 1 + 2, three deep 1 + 2 + 3, and so on. Next to
    // the I-piece well, a gap counts as walled in on that side.
    uint8_t surface[COLS];
    findSurface(board, surface);
    uint16_t wellSums = 0;
    for (uint8_t c = 0; c < WELL_COL; c++) {
        uint8_t left = c == 0 ? 0 : surface[c - 1];
        uint8_t right = c + 1 == WELL_COL ? 0 : surface[c + 1];
        uint8_t higher = left > right ? left : right;
        if (surface[c] > higher) {
            uint8_t depth = surface[c] - higher;
            wellSums += depth * (depth + 1) / 2;
        }
    }

    int32_t score = -(int32_t)rowTransitions * W_ROW_TRANSITION - (int32_t)colTransitions * W_COL_TRANSITION
                    - (int32_t)holes * W_HOLE - (int32_t)wellSums * W_WELL_DEPTH;
    if (stack < DANGER_HEIGHT) {
        score -= wellBlocks * W_WELL_FILLED;
    }
    const uint16_t spawnArea = 0xF << (spawnX(0) + WALL_BITS);  // the four columns where an I piece appears
    if ((board[SPAWN_ROW] | board[SPAWN_ROW + 1]) & spawnArea) {
        score -= W_TOPPED_OUT;
    }
    return score;
}

// Locks a piece into `board` and clears any full rows. Returns the score for the placement
// itself: how high the piece landed, and the rows it cleared.
int32_t placeAndScore(uint16_t *board, uint8_t type, uint8_t rot, int8_t x, int8_t y, uint8_t stack)
{
    uint8_t landingHeight = 0;
    uint16_t shape = shapes[type][rot];
    for (int8_t row = y; shape; row++, shape >>= 4) {
        if ((shape & 0xF) && row >= 0) {
            board[row] |= (shape & 0xF) << (x + WALL_BITS);
            landingHeight = ROWS - row;
        }
    }
    uint8_t linesCleared = 0;
    for (int8_t row = ROWS - 1; row >= 0; row--) {
        if (board[row] == FULL_ROW) {
            linesCleared++;
        } else if (linesCleared > 0) {
            board[row + linesCleared] = board[row];
        }
    }
    for (uint8_t row = 0; row < linesCleared; row++) {
        board[row] = EMPTY_ROW;
    }

    int32_t score = -(int32_t)landingHeight * W_LANDING_HEIGHT;
    if (linesCleared == 4) {
        score += W_TETRIS;
    } else if (stack >= DANGER_HEIGHT) {
        score += linesCleared * W_SURVIVAL_LINE;
    } else {
        uint8_t patience = stack <= PATIENT_HEIGHT ? DANGER_HEIGHT - PATIENT_HEIGHT : DANGER_HEIGHT - stack;
        score -= (int32_t)linesCleared * W_WASTED_LINE * patience / (DANGER_HEIGHT - PATIENT_HEIGHT);
    }
    return score;
}

// The best score for dropping this piece straight down from the top, in any column and rotation.
int32_t bestDrop(const uint16_t *board, uint8_t type, uint8_t stack)
{
    int32_t best = -2L * W_TOPPED_OUT;
    uint8_t surface[COLS];
    findSurface(board, surface);
    uint16_t after[ROWS];
    uint8_t rotations = BOX_SIZE[type] == 2 ? 1 : 4;
    for (uint8_t rot = 0; rot < rotations; rot++) {
        for (int8_t x = -WALL_BITS; x <= COLS; x++) {
            if (!fitsBetweenWalls(type, rot, x)) {
                continue;
            }
            int8_t y = dropRow(surface, type, rot, x);
            if (y < spawnY(type)) {
                continue;
            }
            memcpy(after, board, sizeof after);
            int32_t score = placeAndScore(after, type, rot, x, y, stack);
            score += scoreShape(after, stack);
            if (score > best) {
                best = score;
            }
        }
    }
    return best;
}

// Plays out the player's moves until the piece locks, leaving it where it lands. Once the piece
// is lined up (or stuck), it falls straight down, so unless it has slid in under an overhang,
// where it lands follows from the column heights.
void playOut(Falling &f, const uint8_t *surface)
{
    while (!f.dropping) {
        if (stepFalling(f)) {
            return;
        }
    }
    int8_t landing = dropRow(surface, f.type, f.rot, f.x);
    if (landing >= f.y) {
        f.y = landing;
        return;
    }
    while (!stepFalling(f)) {
    }
}

// Identifies the cells a landed piece covers, regardless of the rotation that got it there.
uint32_t placementKey(const Falling &f)
{
    uint16_t shape = shapes[f.type][f.rot];
    uint8_t top = f.y;
    while (!(shape & 0xF)) {
        shape >>= 4;
        top++;
    }
    uint8_t left = f.x + WALL_BITS;
    while (!(shape & 0x1111)) {
        shape >>= 1;
        left++;
    }
    return (uint32_t)shape << 16 | left << 8 | top;
}

// Picks where the newly spawned piece should go. Each candidate target is tried by playing out
// the player's exact moves against gravity, so the player only commits to placements it can
// actually reach. Targets are tried nearest first, so of the ways to reach the same spot, the
// one with the fewest moves wins. The most promising few placements then get a second look,
// considering where the next piece (shown in the preview) could go after them.
void planMove(Falling &f)
{
    static const uint8_t ROTATION_ORDER[4] = {0, 1, 3, 2};
    const uint8_t MAX_PLACEMENTS = 4 * (COLS + 3);
    struct Candidate {
        Falling move;
        int32_t score;
    };
    uint32_t seen[MAX_PLACEMENTS];
    uint8_t seenCount = 0;
    Candidate shortlist[SHORTLIST_SIZE];  // best first
    uint8_t listed = 0;
    uint16_t board[ROWS];
    uint8_t stack = stackHeight();
    uint8_t surface[COLS];
    findSurface(field, surface);

    uint8_t rotations = BOX_SIZE[f.type] == 2 ? 1 : 4;
    for (uint8_t i = 0; i < rotations; i++) {
        uint8_t rot = ROTATION_ORDER[i];
        for (uint8_t k = 0; k <= 2 * (COLS + WALL_BITS); k++) {
            int8_t x = f.x + ((k & 1) ? -(int8_t)((k + 1) / 2) : (int8_t)(k / 2));
            if (!fitsBetweenWalls(f.type, rot, x)) {
                continue;
            }
            Falling trial = f;
            trial.targetRot = rot;
            trial.targetX = x;
            playOut(trial, surface);

            uint32_t key = placementKey(trial);
            bool duplicate = false;
            for (uint8_t j = 0; j < seenCount; j++) {
                duplicate |= seen[j] == key;
            }
            if (duplicate || seenCount == MAX_PLACEMENTS) {
                continue;
            }
            seen[seenCount++] = key;

            memcpy(board, field, sizeof board);
            int32_t score = placeAndScore(board, trial.type, trial.rot, trial.x, trial.y, stack);
            score += scoreShape(board, stack);
            if (listed == SHORTLIST_SIZE && score <= shortlist[SHORTLIST_SIZE - 1].score) {
                continue;
            }
            uint8_t slot = listed < SHORTLIST_SIZE ? listed++ : SHORTLIST_SIZE - 1;
            while (slot > 0 && shortlist[slot - 1].score < score) {
                shortlist[slot] = shortlist[slot - 1];
                slot--;
            }
            shortlist[slot].move = trial;
            shortlist[slot].score = score;
        }
    }

    uint8_t best = 0, second = 0;
    int32_t bestScore = 0, secondScore = 0;
    for (uint8_t i = 0; i < listed; i++) {
        memcpy(board, field, sizeof board);
        const Falling &move = shortlist[i].move;
        int32_t score = placeAndScore(board, move.type, move.rot, move.x, move.y, stack);
        score += bestDrop(board, nextType, stack) + random(JUDGMENT_NOISE);
        if (i == 0 || score > bestScore) {
            second = best;
            secondScore = bestScore;
            best = i;
            bestScore = score;
        } else if (i == 1 || score > secondScore) {
            second = i;
            secondScore = score;
        }
    }
    const Falling &choice = shortlist[random(100) < BLUNDER_PERCENT ? second : best].move;
    f.targetRot = choice.targetRot;
    f.targetX = choice.targetX;
}

uint8_t drawFromBag()
{
    if (bagLeft == 0) {
        for (uint8_t i = 0; i < PIECE_TYPES; i++) {
            bag[i] = i;
        }
        bagLeft = PIECE_TYPES;
    }
    uint8_t i = random(bagLeft);
    uint8_t type = bag[i];
    bag[i] = bag[--bagLeft];
    return type;
}

void spawnPiece()
{
    piece.type = nextType;
    nextType = drawFromBag();
    piece.rot = 0;
    piece.x = spawnX(piece.type);
    piece.y = spawnY(piece.type);
    piece.dropping = false;
    piece.inputWait = THINK_TICKS;
    piece.fallWait = gravityTicks;
    if (!fits(piece.type, piece.rot, piece.x, piece.y)) {
        state = GAME_OVER;
        stateTicks = 0;
        return;
    }
    planMove(piece);
}

void setLevel(uint8_t newLevel)
{
    level = newLevel;
    gravityTicks = pgm_read_byte(&GRAVITY_TICKS[level <= GRAVITY_LEVELS ? level - 1 : GRAVITY_LEVELS - 1]);
}

void startGame()
{
    for (uint8_t r = 0; r < ROWS; r++) {
        field[r] = EMPTY_ROW;
    }
    memset(cellColor, 0, sizeof cellColor);
    lines = 0;
    setLevel(1);
    bagLeft = 0;
    nextType = drawFromBag();
    lockFlashLeft = celebrateLeft = levelFlashLeft = 0;
    state = PLAYING;
    stateTicks = 0;
    spawnPiece();
}

void lockPiece()
{
    bool lockedOut = false;  // part of the piece is stuck above the top of the well
    for (uint8_t r = 0; r < 4; r++) {
        int8_t row = piece.y + r;
        uint8_t bits = pieceRowBits(piece.type, piece.rot, r);
        if (bits == 0) {
            continue;
        }
        if (row < 0) {
            lockedOut = true;
            continue;
        }
        field[row] |= bits << (piece.x + WALL_BITS);
        for (uint8_t c = 0; c < 4; c++) {
            if (bits & (1 << c)) {
                cellColor[row][piece.x + c] = piece.type + 1;
            }
        }
    }
    lastLocked = piece;
    lockFlashLeft = LOCK_FLASH_TICKS;
    if (lockedOut) {
        state = GAME_OVER;
        stateTicks = 0;
        return;
    }

    clearingRows = 0;
    uint8_t full = 0;
    for (uint8_t r = 0; r < ROWS; r++) {
        if (field[r] == FULL_ROW) {
            clearingRows |= 1UL << r;
            full++;
        }
    }
    if (full == 0) {
        spawnPiece();
        return;
    }
    if (full == 4) {
        celebrateLeft = CELEBRATE_TICKS;
    }
    state = CLEARING;
    stateTicks = 0;
}

void finishClearing()
{
    int8_t dst = ROWS - 1;
    for (int8_t src = ROWS - 1; src >= 0; src--) {
        if (clearingRows & (1UL << src)) {
            lines++;
            continue;
        }
        field[dst] = field[src];
        memmove(cellColor[dst], cellColor[src], COLS);
        dst--;
    }
    for (; dst >= 0; dst--) {
        field[dst] = EMPTY_ROW;
        memset(cellColor[dst], 0, COLS);
    }
    clearingRows = 0;

    uint8_t newLevel = 1 + lines / LINES_PER_LEVEL;
    if (newLevel > level) {
        setLevel(newLevel);
        levelFlashLeft = LEVEL_FLASH_TICKS;
    }
    state = PLAYING;
    stateTicks = 0;
    spawnPiece();
}

void tick()
{
    animationTicks++;
    if (lockFlashLeft > 0) lockFlashLeft--;
    if (celebrateLeft > 0) celebrateLeft--;
    if (levelFlashLeft > 0) levelFlashLeft--;
    stateTicks++;

    switch (state) {
        case PLAYING:
            if (stepFalling(piece)) {
                lockPiece();
            }
            break;
        case CLEARING:
            if (stateTicks >= CLEAR_TICKS) {
                finishClearing();
            }
            break;
        case GAME_OVER:
            if (stateTicks >= GAME_OVER_TICKS) {
                startGame();
            }
            break;
    }
}

// ---- Drawing ----

CRGB scaled(CRGB c, uint8_t scale)
{
    return CRGB(c.r * (scale + 1) >> 8, c.g * (scale + 1) >> 8, c.b * (scale + 1) >> 8);
}

CRGB whitened(CRGB c, uint8_t amount)
{
    return CRGB(c.r + ((255 - c.r) * amount >> 8), c.g + ((255 - c.g) * amount >> 8), c.b + ((255 - c.b) * amount >> 8));
}

CRGB levelColor()
{
    return ColorFromPalette(RainbowColors_p, (level - 1) * 40, 255);
}

void setPixel(int8_t x, int8_t y, CRGB color)
{
    if (x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT) {
        leds[x + y * WIDTH] = color;
    }
}

// Draws a 2x2 block with its top-left pixel at (px, py), skipping pixel rows outside [minY, maxY).
void drawBlock(int8_t px, int8_t py, CRGB color, int8_t minY = 0, int8_t maxY = HEIGHT)
{
    CRGB shade = scaled(color, CELL_SHADE_SCALE);
    for (uint8_t dy = 0; dy < CELL; dy++) {
        if (py + dy < minY || py + dy >= maxY) {
            continue;
        }
        for (uint8_t dx = 0; dx < CELL; dx++) {
            setPixel(px + dx, py + dy, (dx == CELL - 1 && dy == CELL - 1) ? shade : color);
        }
    }
}

void drawCell(int8_t col, int8_t row, CRGB color, int8_t yShift = 0)
{
    drawBlock(FIELD_LEFT + col * CELL, FIELD_TOP + row * CELL + yShift, color, 0, FIELD_BOTTOM);
}

void drawPiece(const Falling &f, int8_t y, CRGB color, int8_t yShift = 0)
{
    for (uint8_t r = 0; r < 4; r++) {
        uint8_t bits = pieceRowBits(f.type, f.rot, r);
        for (uint8_t c = 0; c < 4; c++) {
            if (bits & (1 << c)) {
                drawCell(f.x + c, y + r, color, yShift);
            }
        }
    }
}

// While celebrating, a rainbow runs along the wall: down the left side, across the floor, and up
// the right side. `distance` is how far along the wall the pixel is.
CRGB wallColor(uint8_t distance)
{
    if (celebrateLeft) {
        return ColorFromPalette(RainbowColors_p, distance * 8 - animationTicks * 6, 255);
    }
    return scaled(levelColor(), WALL_SCALE);
}

void drawWalls()
{
    uint8_t distance = 0;
    for (int8_t y = 0; y <= FIELD_BOTTOM; y++) {
        setPixel(0, y, wallColor(distance++));
    }
    for (uint8_t x = 1; x < FIELD_RIGHT; x++) {
        setPixel(x, FIELD_BOTTOM, wallColor(distance++));
    }
    for (int8_t y = FIELD_BOTTOM; y >= 0; y--) {
        setPixel(FIELD_RIGHT, y, wallColor(distance++));
    }
}

// While the overflowing stack blinks, whether it's in the dim half of the blink.
bool gameOverDimmed()
{
    return state == GAME_OVER && stateTicks < GAME_OVER_CURTAIN_START && (stateTicks / 10) % 2 == 1;
}

void drawField()
{
    uint8_t curtainRows = 0, wipedRows = 0;
    if (state == GAME_OVER && stateTicks >= GAME_OVER_CURTAIN_START) {
        curtainRows = (stateTicks - GAME_OVER_CURTAIN_START) / GAME_OVER_CURTAIN_STEP_TICKS;
        if (stateTicks >= GAME_OVER_WIPE_START) {
            wipedRows = (stateTicks - GAME_OVER_WIPE_START) / GAME_OVER_WIPE_STEP_TICKS;
        }
    }
    for (uint8_t row = wipedRows; row < ROWS; row++) {
        bool clearing = state == CLEARING && (clearingRows & (1UL << row));
        for (uint8_t col = 0; col < COLS; col++) {
            if (row + curtainRows >= ROWS) {
                drawCell(col, row, GAME_OVER_GRAY);
                continue;
            }
            uint8_t colorIndex = cellColor[row][col];
            if (colorIndex == 0) {
                continue;
            }
            CRGB color = PIECE_COLORS[colorIndex - 1];
            if (gameOverDimmed()) {
                color = scaled(color, GAME_OVER_DIM_SCALE);
            }
            if (clearing) {
                if (stateTicks < CLEAR_FLASH_TICKS) {
                    if ((stateTicks / 6) % 2 == 0) {
                        color = CRGB(255, 255, 255);
                    }
                } else {
                    uint8_t step = 1 + (stateTicks - CLEAR_FLASH_TICKS) / CLEAR_WIPE_STEP_TICKS;
                    if (col + step >= COLS / 2 && col < COLS / 2 + step) {
                        continue;
                    }
                }
            }
            drawCell(col, row, color);
        }
    }
}

void drawFallingPiece()
{
    CRGB color = PIECE_COLORS[piece.type];
    int8_t ghostY = piece.y;
    while (fits(piece.type, piece.rot, piece.x, ghostY + 1)) {
        ghostY++;
    }
    if (ghostY != piece.y) {
        drawPiece(piece, ghostY, scaled(color, GHOST_SCALE));
    }
    // Slide down half a block between rows, so falling looks smooth.
    bool halfway = ghostY != piece.y && piece.fallWait * 2 <= fallInterval(piece);
    drawPiece(piece, piece.y, color, halfway ? 1 : 0);
}

void drawLockFlash()
{
    if (lockFlashLeft == 0 || state == GAME_OVER) {
        return;
    }
    uint8_t amount = lockFlashLeft * (200 / LOCK_FLASH_TICKS);
    drawPiece(lastLocked, lastLocked.y, whitened(PIECE_COLORS[lastLocked.type], amount));
}

void drawDigit(uint8_t digit, int8_t left, int8_t top, CRGB color)
{
    for (uint8_t i = 0; i < 15; i++) {
        if (pgm_read_byte(&DIGIT_FONT[digit][i]) == '#') {
            setPixel(left + i % 3, top + i / 3, color);
        }
    }
}

void drawPanel()
{
    // Next piece, centered.
    uint16_t shape = shapes[nextType][0];
    uint8_t top = (shape & 0xF) ? 0 : 1;
    uint8_t rows = (shape >> (4 * (top + 1))) & 0xF ? 2 : 1;
    uint8_t cols = BOX_SIZE[nextType];
    int8_t left = PANEL_LEFT + (PANEL_WIDTH - cols * CELL) / 2;
    int8_t upper = NEXT_PIECE_TOP + (2 - rows) * CELL / 2 - top * CELL;
    for (uint8_t i = 0; i < 16; i++) {
        if (shape & (1 << i)) {
            drawBlock(left + (i % 4) * CELL, upper + (i / 4) * CELL, PIECE_COLORS[nextType]);
        }
    }

    // Level number, blinking for a moment after it goes up.
    CRGB color = levelColor();
    if (!levelFlashLeft || (levelFlashLeft / 10) % 2 == 0) {
        CRGB digitColor = levelFlashLeft ? CRGB(255, 255, 255) : color;
        uint8_t shown = level > 99 ? 99 : level;
        if (shown >= 10) {
            int8_t x = PANEL_LEFT + (PANEL_WIDTH - 7) / 2;
            drawDigit(shown / 10, x, LEVEL_TOP, digitColor);
            drawDigit(shown % 10, x + 4, LEVEL_TOP, digitColor);
        } else {
            drawDigit(shown, PANEL_LEFT + (PANEL_WIDTH - 3) / 2, LEVEL_TOP, digitColor);
        }
    }

    // Lines toward the next level, filling up from the bottom like a little well.
    uint8_t filled = lines % LINES_PER_LEVEL;
    CRGB emptyColor = scaled(color, METER_EMPTY_SCALE);
    for (uint8_t i = 0; i < LINES_PER_LEVEL; i++) {
        for (uint8_t x = PANEL_LEFT + 1; x < WIDTH - 1; x++) {
            setPixel(x, METER_BOTTOM - i, i < filled ? color : emptyColor);
        }
    }
}

void drawFrame()
{
    for (uint16_t i = 0; i < NUM_LEDS; i++) {
        leds[i] = CRGB::Black;
    }
    drawWalls();
    drawField();
    if (state == PLAYING) {
        drawFallingPiece();
    }
    drawLockFlash();
    if (state == GAME_OVER && stateTicks < GAME_OVER_CURTAIN_START) {
        CRGB color = PIECE_COLORS[piece.type];
        drawPiece(piece, piece.y, gameOverDimmed() ? scaled(color, GAME_OVER_DIM_SCALE) : color);
    }
    drawPanel();
}

uint32_t lastTickMs;

void setup()
{
    FastLED.addLeds<NEOPIXEL, DATA_PIN>(leds, NUM_LEDS);  // initializes the FastLED library
    FastLED.setBrightness(BRIGHTNESS);
    FastLED.clear(true);

    // An unconnected analog pin reads as noise, but a single reading has only 1024 possible
    // values, so fold several readings into the seed.
    uint32_t seed = 0;
    for (uint8_t i = 0; i < 32; i++) {
        seed = (seed << 1) ^ analogRead(A0);
    }
    randomSeed(seed);

    buildShapes();
    startGame();
    lastTickMs = millis();
}

void loop()
{
    // Sending a frame to 1024 LEDs takes about 31 ms, so each frame runs the game a few ticks.
    // After a long stall (like planning a move), skip ahead rather than racing to catch up.
    const uint8_t MAX_TICKS_PER_FRAME = 8;
    uint32_t now = millis();
    for (uint8_t i = 0; i < MAX_TICKS_PER_FRAME && now - lastTickMs >= TICK_MS; i++) {
        tick();
        lastTickMs += TICK_MS;
    }
    if (now - lastTickMs >= TICK_MS) {
        lastTickMs = now;
    }
    drawFrame();
    FastLED.show();
}
