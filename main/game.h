/**
 * @file game.h
 * @author Martin Raček
 * @brief Header file consisting of all constants, structures and enum
 *        used for my skier game.
 * @version 0.1
 * @date 2026-12-13
 * 
 * @copyright Copyright (c) 2026
 * 
 */

#ifndef _SKIER_GAME_H_
#define _SKIER_GAME_H_

// Jumper cable wiring
#define JOY_X_CHANNEL ADC_CHANNEL_0   // VRx, IO36
#define JOY_Y_CHANNEL ADC_CHANNEL_3   // VRy, IO39
#define JOY_BUTTON GPIO_NUM_27        // SW, IO27

// Joystick
#define JOYSTICK_MAX 4095
#define JOYSTICK_MIN 0

// Game settings
#define FRAME_MS 40           // results in approximately 25 fps 
#define DEAD_ZONE 200         // ignored range - voltage fluctuates in idle state 
#define SPEED_MIN 0.2f        // minimal speed
#define SPEED_NORMAL 0.6f     // idel speed
#define SPEED_MAX 1.6f        // maximal speed
#define TURN_SPEED 1.2f       // turn speed
#define CHANGE_MODEL_FRAMES 3 // frame count between changes of skier model

#define SCREEN_W 128
#define SCREEN_H 64
#define PIXELS (SCREEN_W * SCREEN_H)

#define SKIER_W 11
#define SKIER_H 11
#define SKIER_Y 51        // skiers y position - stays put while the enviroment is moving

#define LEFT_MODEL_LIMIT -0.2f
#define RIGHT_MODEL_LIMIT 0.2f

#define BUMP_W 5
#define BUMP_H 2
#define BUMP_COUNT 8      // amount of snow bumps in one frame

#define TREE_W 9
#define TREE_H 11
#define TREE_GAP 32       // gap between pixel rows with trees
#define TREE_APART 30     // smallest gap between two trees in one row
#define MAX_TREES 10      // amount of trees in one frame

// Hitboxes
#define SKIER_HIT_LEFT 2
#define SKIER_HIT_RIGHT 8
#define SKIER_HIT_TOP 3
#define SKIER_HIT_BOTTOM 10
#define TREE_HIT_LEFT 1
#define TREE_HIT_RIGHT 7
#define TREE_HIT_TOP 2
#define TREE_HIT_BOTTOM 10

// skier model - idle
static const char *MODEL_IDLE[SKIER_H] = {
    "....###....",
    "....###....",
    ".....#.....",
    "...#####...",
    "..#..#..#..",
    ".....#.....",
    "....#.#....",
    "..#.#.#.#..",
    "..#.....#..",
    "..#.....#..",
    "..#.....#..",
};

// skier model - left
static const char *MODEL_LEFT[SKIER_H] = {
    "....###....",
    "....###....",
    ".....#.....",
    "...#####...",
    "..#..#..#..",
    ".....#.....",
    "....#.#....",
    ".#.#...#...",
    "..#.....#..",
    "...#.....#.",
    "....#.....#",
};

// skier model - right
static const char *MODEL_RIGHT[SKIER_H] = {
    "....###....",
    "....###....",
    ".....#.....",
    "...#####...",
    "..#..#..#..",
    ".....#.....",
    "....#.#....",
    "...#...#.#.",
    "..#.....#..",
    ".#.....#...",
    "#.....#....",
};

// snow bump model
static const char *SNOW_BUMP[BUMP_H] = {
    ".###.",
    "#...#",
};

// tree model
static const char *TREE[TREE_H] = {
    "....#....",
    "...###...",
    "..#####..",
    "...###...",
    "..#####..",
    ".#######.",
    "..#####..",
    ".#######.",
    "#########",
    "....#....",
    "....#....",
};

typedef enum { SKIER_LEFT = -1, SKIER_NORMAL, SKIER_RIGHT } skier_state_t;

typedef enum { STATE_START, STATE_PLAY, STATE_PAUSE, STATE_OVER } game_state_t;

typedef struct {
    bool active;   // flag: this tree slot is taken
    bool counted;  // flag: player obtained score by passing this tree 
    int x;         // stays still
    float y;       // changes by fractions of a pixel
} tree_t;

// Array of trees
static tree_t trees_array[MAX_TREES];
// Each pixel is represented by one bit
static const uint8_t empty_screen[PIXELS / 8];

static SSD1306_t display;
static adc_oneshot_unit_handle_t adc;
// Measured at start because the joystick idle state is not exactly in the middle
static int center_x, center_y;

// Game state info
static float skier_x;                // skier position
static skier_state_t skier_model;    // current skier model
static int frames;                   // frames left until the skier model may change again
static int snow_bumps_x[BUMP_COUNT]; // snow bumps coors
static float snow_bumps_y[BUMP_COUNT];
/**
 * @note Obstacle generating algorithm:
 *       - every other row with obstacles spawns a tree diretly where the skier
 *         is currently located, so that the user has to control the skiers movements
 *       - targer_skier is true for every other tree row
 *       - last_tree_row calculates how many pixels has passed since previous tree row
 */
static bool targer_skier;
static float last_tree_row;
static int score;               // calculates the score
static int session_frame_count;         // used for calculating the real game time

#endif
