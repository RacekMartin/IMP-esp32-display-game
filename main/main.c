/**
 * @file main.c
 * @author Martin Raček
 * @brief Implementation of a game where you play as a skier going downhill.
 *        Each tree passed successfully results in plus points. After hitting a
 *        tree, the game ends.
 *        Palyer can start, pause and resume the game via clicking the joystick button.
 * @note The game is implemented as FSM - start, play, pause, over
 * @version 0.1
 * @date 2026-12-13
 * 
 * @copyright Copyright (c) 2026
 * 
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"      // OS running on ESP32
#include "freertos/task.h"          // waiting and timing: vTaskDelay, vTaskDelayUntil
#include "driver/gpio.h"            // read-write pin
#include "esp_adc/adc_oneshot.h"    // Joystick ADC converter
#include "esp_random.h"             // Snow bumps and tree generation
#include "ssd1306.h"                // Display library

#include "game.h"

// **************************** Joystick ****************************

/**
 * @brief Initilizes joystick
 * 
 */
static void joystick_init() {
    // Initialize ADC1 convertor
    adc_oneshot_unit_init_cfg_t unit_cfg = {0};
    unit_cfg.unit_id = ADC_UNIT_1;
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &adc));

    // Enable measuring in range of approximately 0-3.1V
    adc_oneshot_chan_cfg_t channel_cfg = {0};
    channel_cfg.atten = ADC_ATTEN_DB_12;
    channel_cfg.bitwidth = ADC_BITWIDTH_12;
    // Apply on joystick's x and y channels
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc, JOY_X_CHANNEL, &channel_cfg));
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc, JOY_Y_CHANNEL, &channel_cfg));

    // Button: idle = 1, pressed = 0
    gpio_config_t button_cfg = {0};    
    button_cfg.pin_bit_mask = 1ULL << JOY_BUTTON;
    button_cfg.mode = GPIO_MODE_INPUT;
    button_cfg.pull_up_en = GPIO_PULLUP_ENABLE;

    ESP_ERROR_CHECK(gpio_config(&button_cfg));
}

/**
 * @brief Chceks if the joystick button has been pressed
 * 
 * @note Invoked in main for every frame of one second
 * 
 * @return bool - true when button was clicked, false otherwise
 */
static bool button_clicked() {
    // Remembers the buttons state between function calls
    static bool has_been_pressed = false;

    // Checks if the button is pressed
    bool pressed = (gpio_get_level(JOY_BUTTON) == 0);
    bool clicked = pressed && !has_been_pressed;
    has_been_pressed = pressed;

    return clicked;
}

/**
 * @brief Samples and calculates the average value of joystick channel
 *        to avoid fluctuating vlotage values
 * 
 * @param channel 
 * @param samples
 * 
 * @return int - joystick's channel value
 */
static int joystick_read(adc_channel_t channel, int samples) {
    int sum = 0;
    int value = 0;
    for (int i = 0; i < samples; i++) {
        value = 0;
        ESP_ERROR_CHECK(adc_oneshot_read(adc, channel, &value));
        sum += value;
    }

    return (sum / samples);
}

/**
 * @brief Calculates the joysticks idle x, y position
 * 
 * @note Invoked once before the start screen
 * 
 */
static void joystick_calibrate(void) {
    center_x = joystick_read(JOY_X_CHANNEL, 64);
    center_y = joystick_read(JOY_Y_CHANNEL, 64);
}

/**
 * @brief Converts the values [0, ..., 4095] read by joystick into 
 *        <-1.0, 1.0> values. This either determines direction or
 *        speed based on axis
 * 
 * @param channel 
 * @param center
 * 
 * @return float - converted value
 */
static float joystick_axis(adc_channel_t channel, int center) {
    // How far off-center is the joystick
    int diff = (joystick_read(channel, 8) - center);
    // Ignore the deadzone - adc inaccuracy
    if (abs(diff) < DEAD_ZONE) {
        return 0.0f;
    }

    // calculate the range for joystick inclined to the right/left
    int range;
    if (diff > 0){
        range = (JOYSTICK_MAX - center - DEAD_ZONE);
    }
    else{
        range = (center - DEAD_ZONE);
    }

    // Convert to <-1.0, 1.0>
    float value = (float)(abs(diff) - DEAD_ZONE) / range;
    // Make sure the value doesn't overfloat
    if (value > 1.0f) {
        value = 1.0f;
    }

    return (diff > 0) ? value : -value;
}

// **************************** Drawing ****************************

/**
 * @brief Checks if the pixel belongs to the screen and turns it on
 * 
 * @param x 
 * @param y 
 */
static void draw_pixel(int x, int y) {
    if ((x >= 0) && (x < SCREEN_W) && (y >= 0) && (y < SCREEN_H)) {
        _ssd1306_pixel(&display, x, y, false);
    }
}

/**
 * @brief Draws a picture, passed as parameter, to display
 * 
 * @note The pictures are stored as strings where "#" = 1, "." = 0
 * 
 * @param left - left coor of the image in the display
 * @param top - top coor of the image in the display
 * @param image 
 * @param height 
 * @param width
 */
static void draw_image(int left, int top, const char **image, int height, int width) {
    // Iterate through each pixel of the image
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            if (image[y][x] == '#') {
                draw_pixel(left + x, top + y);
            }
        }
    }
}

// **************************** Trees Handling ****************************

/**
 * @brief Finds an empty slot within the tree array and creates a new
 *        tree right above the top edge at the given x coordinate
 * 
 * @param x 
 */
static void tree_add(int x) {
    // Adjust the x coordinate value
    if (x < 0) {
        x = 0;
    }
    if (x > (SCREEN_W - TREE_W)) {
        x = SCREEN_W - TREE_W;
    }

    // Find free slot and create a new tree
    for (int i = 0; i < MAX_TREES; i++) {
        if (!trees_array[i].active) {
            tree_t new_tree = {0};
            new_tree.active = true;
            new_tree.x = x;
            new_tree.y = -TREE_H;
            
            trees_array[i] = new_tree;
            return;
        }
    }
}

/**
 * @brief Creates a new tree row with one to two trees. Every other row
 *        contains one tree that is located at the current x coordinate of
 *        the skier, so that user can not cheat
 * 
 * @param skier_x 
 * @param should_target_skier 
 */
static void tree_spawn_row(int skier_x, bool should_target_skier) {
    // Add tree to the row
    int first_tree_x = should_target_skier ? (skier_x + 1): (int)(esp_random() % (SCREEN_W - TREE_W));
    tree_add(first_tree_x);

    /**
     * @note In order to make the tree generating algorithm a little
     *       irregular, the second tree will be spawned only when its
     *       random x coordinate is at least TREE_APART pixels away from
     *       the first tree
     */
    int second_tree_x = esp_random() % (SCREEN_W - TREE_W);
    if (abs(second_tree_x - first_tree_x) >= TREE_APART) {
        tree_add(second_tree_x);
    }
}

/**
 * @brief Calculates wheter the skier hit the specific tree passed as parameter
 * 
 * @note To make the game more playable, I decided that tree's hitbox
 *       will be smaller then its actual size
 * 
 * @param tree 
 * @param skier_x 
 * 
 * @return bool - true when skier collided with a tree, false otherwise
 */
static bool tree_hits_skier(tree_t *tree, int skier_x) {
    // Calculate skiers hitbox
    int skier_left = skier_x + SKIER_HIT_LEFT;
    int skier_right = skier_x + SKIER_HIT_RIGHT;
    int skier_top = SKIER_Y + SKIER_HIT_TOP;
    int skier_bottom = SKIER_Y + SKIER_HIT_BOTTOM;

    // Calculate trees hitbox
    int tree_left = (tree->x) + TREE_HIT_LEFT;
    int tree_right = (tree->x) + TREE_HIT_RIGHT;
    int tree_top = (int)tree->y + TREE_HIT_TOP;
    int tree_bottom = (int)tree->y + TREE_HIT_BOTTOM;

    bool overlap_x = (skier_left <= tree_right) && (skier_right >= tree_left);
    bool overlap_y = (skier_top <= tree_bottom) && (skier_bottom >= tree_top);
    
    return (overlap_x && overlap_y);
}

// **************************** Game ****************************

/**
 * @brief Sets the game to default state
 * 
 * @note Invoked before a new game is initiated
 * 
 */
static void game_reset() {
    // Set every variable representing the game state to defaul values
    memset(trees_array, 0, sizeof(trees_array));
    skier_x = (SCREEN_W - SKIER_W) / 2;
    skier_model = 0;
    frames = 0;
    last_tree_row = 0;
    targer_skier = false;
    score = 0;
    session_frame_count = 0;

    // Generate random initiall position of snow bumps
    for (int i = 0; i < BUMP_COUNT; i++) {
        snow_bumps_x[i] = esp_random() % SCREEN_W;
        snow_bumps_y[i] = esp_random() % SCREEN_H;
    }
}

/**
 * @brief Advences the game by one frame. Takes input, makes calcultation
 *        and determines whether the skier hit one of the trees or the game
 *        continues
 * 
 * @return bool - true when plazer hits a tree, false otherwise
 */
static bool game_update(void) {
    // Reads the joystick x axis value
    float turn = joystick_axis(JOY_X_CHANNEL, center_x);
    // Reads the joystick y axis value
    float pull = joystick_axis(JOY_Y_CHANNEL, center_y);
    // Set the initial speed to default value
    float speed = SPEED_NORMAL;

    /**
     * @note After testing my wiring, I figured that the joysticks behaviour as
     *       a potentiometer works contrary to what I expected.
     *       - pulled to the front, speed is increasing, the voltage keeps going lower
     *       - pulled down, speed is slowing, the voltage keeps rising higher
     */
    if (pull < 0) {
        // Adjust the speed proporionally to ist range
        float speed_range = SPEED_MAX - SPEED_NORMAL;
        speed += (-pull)*speed_range;
    } else {
        float speed_range = SPEED_NORMAL - SPEED_MIN;
        speed -= pull*speed_range;
    }

    // Adjust the skiers position proportionally to joystick x axis
    skier_x += (turn * TURN_SPEED);
    // Make sure the skier is always woth the display
    if (skier_x < 0) {
        skier_x = 0;
    }
    if (skier_x > (SCREEN_W - SKIER_W)) {
        skier_x = (SCREEN_W - SKIER_W);
    }

    // Check if the skiers model should be changed based on turns direction
    skier_state_t new_skier_model = SKIER_NORMAL;
    if (turn < LEFT_MODEL_LIMIT){
        new_skier_model = SKIER_LEFT;
    }
    if (turn > RIGHT_MODEL_LIMIT){
        new_skier_model = SKIER_RIGHT;
    }

    /**
     * @note To make the skier model changes smooth, it always goes
     *       thorugh the "normal skier" and each model has to be displayed
     *       for at least "frames" frames, so that the skier models are not
     *       flashing rapidly
     */
    if (frames > 0) {
        frames--;
    }
    else if (new_skier_model != skier_model) {
        skier_model += (new_skier_model > skier_model) ? SKIER_RIGHT : SKIER_LEFT;
        frames = CHANGE_MODEL_FRAMES;
    }

    // The environment slowly moves, not the skier
    for (int i = 0; i < BUMP_COUNT; i++) {
        snow_bumps_y[i] += speed;
        if (snow_bumps_y[i] >= SCREEN_H) {
            snow_bumps_y[i] -= SCREEN_H;
            snow_bumps_x[i] = esp_random() % SCREEN_W;
        }
    }

    last_tree_row += speed;
    if (last_tree_row >= TREE_GAP) {
        last_tree_row -= TREE_GAP;
        tree_spawn_row((int)skier_x, targer_skier);
        targer_skier = !targer_skier;
    }

    bool crashed = false;
    for (int i = 0; i < MAX_TREES; i++) {
        // Skip the empty slots
        if (!trees_array[i].active) {
            continue;
        }

        // Move the tree
        trees_array[i].y += speed;
        // Differentiate between collision and successfully passed tree
        if (tree_hits_skier(&trees_array[i], (int)skier_x)) {
            crashed = true;
        } else if (!trees_array[i].counted && (((int)trees_array[i].y + TREE_HIT_TOP) > (SKIER_Y + SKIER_HIT_BOTTOM))) {
            trees_array[i].counted = true;
            score++;
        }

        // Empty the slot within tree array
        if (trees_array[i].y > SCREEN_H) {
            trees_array[i].active = false;
        }
    }

    session_frame_count++;
    return crashed;
}

/**
 * @brief Draw all the objects of the current frame into the screen
 * 
 */
static void game_draw() {
    // Clear the pixel buffer
    ssd1306_set_buffer(&display, empty_screen);
    // Draw bumps into the local buffer
    for (int i = 0; i < BUMP_COUNT; i++) {
        draw_image(snow_bumps_x[i], (int)snow_bumps_y[i], SNOW_BUMP, BUMP_H, BUMP_W);
    }
    // Draw the skier model
    const char **image = MODEL_IDLE;
    if (skier_model == SKIER_LEFT) {
        image = MODEL_LEFT;
    }
    if (skier_model == SKIER_RIGHT) {
        image = MODEL_RIGHT;
    }
    draw_image((int)skier_x, SKIER_Y, image, SKIER_H, SKIER_W);
    // Draw trees
    for (int i = 0; i < MAX_TREES; i++) {
        if (trees_array[i].active) {
            draw_image(trees_array[i].x, (int)trees_array[i].y, TREE, TREE_H, TREE_W);
        }
    }
    // Display the local pixel buffer to the screen
    ssd1306_show_buffer(&display);
}

// **************************** Text hints ****************************
/**
 * @brief Screen can display up to 8 rows, 16 characters each
 * 
 * @param row 
 * @param text 
 */
static void show_line(int row, const char *text) {
    ssd1306_display_text(&display, row, text, strlen(text), false);
}

/**
 * @brief Used to reset the display to default state
 * 
 */
static void clear_display() {
    ssd1306_set_buffer(&display, empty_screen);
    ssd1306_show_buffer(&display);
}

/**
 * @brief Displays initial screen with hint for the player
 * 
 */
static void show_start_screen() {
    clear_display();
    show_line(1, "     SKIER");
    show_line(3, " Press joystick");
    show_line(4, "    to Start");
}

/**
 * @brief Displays pause screen
 * 
 */
static void show_pause_screen() {
    clear_display();
    show_line(1, "      PAUSE");
    show_line(3, " Press Joystick");
    show_line(4, "   to Continue");
}

/**
 * @brief Displays end screen
 * 
 */
static void show_over_screen() {
    clear_display();
    show_line(1, "   GAME OVER");

    // After the game has ended, the obtained score and game time is displayed
    char line[32];
    snprintf(line, sizeof(line), "  Time:  %d s", (session_frame_count * FRAME_MS / 1000));
    show_line(3, line);
    snprintf(line, sizeof(line), "  Score: %d", score);
    show_line(4, line);

    show_line(6, " Press Joystick");
    show_line(7, " to play again");
}

void app_main() {
    // Initialise I2C, dipslay and joystick
    i2c_master_init(&display, CONFIG_SDA_GPIO, CONFIG_SCL_GPIO, CONFIG_RESET_GPIO);
    ssd1306_init(&display, SCREEN_W, SCREEN_H);
    joystick_init();
    joystick_calibrate();

    // Set initial game state
    game_state_t state = STATE_START;
    show_start_screen();
    // Store the current time (internal clock's tick) so that frames are changed periodically
    TickType_t last_frame = xTaskGetTickCount();

    // The main program loop
    while (true) {
        // Checks if joystick button was pressed
        bool clicked = button_clicked();

        // Game's FSM
        switch (state) {
            case STATE_START:
            case STATE_OVER:
                if (clicked) {
                    game_reset();
                    state = STATE_PLAY;
                }
                break;
            case STATE_PAUSE:
                if (clicked) {
                    // no reset, continue where player ended
                    state = STATE_PLAY;
                }
                break;
            case STATE_PLAY:
                if (clicked) {
                    // Pause the game and exit the switch
                    show_pause_screen();
                    state = STATE_PAUSE;
                    break;
                }

                // After un-pausing progress the game
                bool crashed = game_update();
                game_draw();

                // Check if the game is over
                if (crashed) {
                    show_line(3, "      BUM!");
                    vTaskDelay(pdMS_TO_TICKS(1200));
                    button_clicked();
                    show_over_screen();
                    state = STATE_OVER;
                    // Store the current time once again
                    last_frame = xTaskGetTickCount();
                }
                break;
        }
        // Sleep for "last_frame" + 4 ticks and update the last_frame
        vTaskDelayUntil(&last_frame, pdMS_TO_TICKS(FRAME_MS));
    }
}
