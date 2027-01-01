/**
 * @file snake.c
 * @brief Lightweight Snake game for 128x160 NV3029 TFT with 2-deep FIFO turn
 *        queue and compact single-burst 8x8 pixel-art sprites (reuses buffer[0..255]).
 *
 * Layout (128 x 160, strict non-overlapping zones):
 *   y =   0.. 11 : Navy header bar (SCORE + BEST)
 *   y =  14..145 : 2 px border around 15x16 grid (8x8 px cells -> x=4..123, y=16..143)
 *   y = 147..159 : Footer divider + control hints ("1x:L  2x:R  3s:Exit")
 */

#include "snake.h"
#include "main.h"
#include "nv3029.h"
#include "spi_flash.h"
#include "settings.h"
#include "button.h"
#include "sleep_wake.h"
#include "n32g031_spi.h"
#include <stdio.h>
#include <string.h>

#define SNAKE_HDR_H             12U
#define SNAKE_WALL_X            2U
#define SNAKE_WALL_Y            14U
#define SNAKE_WALL_W            124U    /* 2 + 120 + 2 */
#define SNAKE_WALL_H            132U    /* 2 + 128 + 2 */
#define SNAKE_FIELD_X           4U
#define SNAKE_FIELD_Y           16U
#define SNAKE_FOOTER_LINE_Y     147U
#define SNAKE_FOOTER_TXT_Y      150U

#define SNAKE_RING_MASK         0xFFU   /* 256-entry ring inside buffer[0..255] */
#define SNAKE_PACK(x, y)        ((uint8_t)((((y) & 0x0FU) << 4) | ((x) & 0x0FU)))
#define SNAKE_X(p)              ((uint8_t)((p) & 0x0FU))
#define SNAKE_Y(p)              ((uint8_t)(((p) >> 4) & 0x0FU))

/* ============================================================================
 * Compact 4-bit-Indexed 8x8 Pixel-Art Sprites (const Flash, ~276 B total)
 *   0 = Black BG            5 = Dark pupil (#081010)
 *   1 = Dark green outline  6 = Bright red (apple body / tongue)
 *   2 = Vibrant green fill  7 = Deep crimson (apple shading)
 *   3 = Bright lime sheen   8 = Warm brown (apple stem)
 *   4 = Crisp white (eyes)  9 = Soft pink specular highlight (apple)
 * ============================================================================ */

static const uint16_t k_snake_palette[10] = {
    0x0000U, /* 0: Black background */
    0x0360U, /* 1: Dark forest green border/outline */
    0x0660U, /* 2: Vibrant snake green */
    0x8FE4U, /* 3: Bright lime scale highlight / apple leaf tip */
    0xFFFFU, /* 4: Crisp white (eye sclera / apple gleam) */
    0x0841U, /* 5: Near-black eye pupil */
    0xF800U, /* 6: Bright red (apple body & nose tongue) */
    0xA800U, /* 7: Deep crimson (apple shading & dimple) */
    0x8280U, /* 8: Warm brown (apple stem) */
    0xFDBEU  /* 9: Soft pink specular highlight */
};

/* Directional Head template facing RIGHT (nose at col 6..7, eyes at col 3..4) */
static const uint8_t k_spr_head_r[8][8] = {
    { 0, 1, 1, 1, 1, 0, 0, 0 },
    { 1, 2, 3, 4, 5, 1, 0, 0 },
    { 1, 2, 3, 2, 2, 2, 1, 0 },
    { 1, 2, 2, 3, 2, 2, 6, 6 }, /* col 6..7 = red tongue (col 7 flickers) */
    { 1, 2, 2, 3, 2, 2, 1, 0 },
    { 1, 2, 3, 2, 2, 2, 1, 0 },
    { 1, 2, 3, 4, 5, 1, 0, 0 },
    { 0, 1, 1, 1, 1, 0, 0, 0 }
};

/* Jointed/scaly rounded Body Segment */
static const uint8_t k_spr_body[8][8] = {
    { 0, 0, 1, 1, 1, 1, 0, 0 },
    { 0, 1, 2, 2, 2, 2, 1, 0 },
    { 1, 2, 3, 3, 2, 2, 2, 1 },
    { 1, 2, 3, 2, 2, 2, 2, 1 },
    { 1, 2, 2, 2, 2, 3, 2, 1 },
    { 1, 2, 2, 2, 3, 3, 2, 1 },
    { 0, 1, 2, 2, 2, 2, 1, 0 },
    { 0, 0, 1, 1, 1, 1, 0, 0 }
};

/* Tapered Tail Tip oriented toward RIGHT (thick base at col 7, tapered tip at col 1) */
static const uint8_t k_spr_tail_r[8][8] = {
    { 0, 0, 0, 0, 0, 0, 1, 0 },
    { 0, 0, 0, 0, 1, 1, 2, 1 },
    { 0, 0, 1, 1, 2, 2, 3, 1 },
    { 0, 1, 2, 3, 2, 2, 2, 1 },
    { 0, 1, 2, 2, 2, 2, 2, 1 },
    { 0, 0, 1, 1, 2, 2, 2, 1 },
    { 0, 0, 0, 0, 1, 1, 2, 1 },
    { 0, 0, 0, 0, 0, 0, 1, 0 }
};

/* Stereotypical Red Apple with brown stem, bright green leaf, dimple & highlight */
static const uint8_t k_spr_apple[8][8] = {
    { 0, 0, 0, 8, 0, 3, 0, 0 },
    { 0, 0, 0, 8, 3, 2, 0, 0 },
    { 0, 7, 6, 7, 6, 6, 7, 0 },
    { 7, 6, 4, 6, 6, 6, 6, 7 },
    { 7, 6, 9, 6, 6, 6, 6, 7 },
    { 7, 6, 6, 6, 6, 6, 7, 7 },
    { 0, 7, 6, 6, 6, 7, 7, 0 },
    { 0, 0, 7, 7, 7, 7, 0, 0 }
};

static bool                s_active       = false;
static bool                s_game_over    = false;
static uint8_t             s_head_idx     = 0U;
static uint8_t             s_tail_idx     = 0U;
static uint8_t             s_len          = 0U;
static SnakeDir_t          s_dir          = SNAKE_DIR_RIGHT;
static int8_t              s_turn_queue[SNAKE_TURN_QUEUE_CAP];
static uint8_t             s_turn_q_len   = 0U;
static uint8_t             s_food_pos     = 0U;
static uint16_t            s_score        = 0U;
static uint8_t             s_tick_phase   = 0U;
static int8_t              s_last_rank    = -1;
static uint32_t            s_last_step_ms = 0U;
static uint32_t            s_rng_state    = 0x13579BDFUL;
static SnakeHiScoreTable_t s_hiscores;

static uint8_t *snake_ring(void) { return buffer; }

static uint32_t snake_rand_next(void)
{
    uint32_t x = s_rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s_rng_state = x ? x : 0xA5A55A5AUL;
    return s_rng_state;
}

static void snake_enqueue_turn(int8_t turn_dir)
{
    if (s_turn_q_len < SNAKE_TURN_QUEUE_CAP) {
        s_turn_queue[s_turn_q_len++] = turn_dir;
    } else {
        /* Overwrite oldest safely if player queues >2 turns within one step */
        s_turn_queue[0] = s_turn_queue[1];
        s_turn_queue[1] = turn_dir;
    }
}

static int8_t snake_dequeue_turn(void)
{
    if (s_turn_q_len == 0U) {
        return 0;
    }
    int8_t t = s_turn_queue[0];
    if (s_turn_q_len > 1U) {
        s_turn_queue[0] = s_turn_queue[1];
    }
    s_turn_q_len--;
    return t;
}

SnakeDir_t Snake_ApplyRelativeTurn(SnakeDir_t cur, int8_t turn_dir)
{
    uint8_t d = (uint8_t)cur & 3U;
    if (turn_dir < 0) {
        return (SnakeDir_t)((d + 3U) & 3U); /* 90 deg CCW (Left) */
    }
    if (turn_dir > 0) {
        return (SnakeDir_t)((d + 1U) & 3U); /* 90 deg CW (Right) */
    }
    return (SnakeDir_t)d;
}

int8_t Snake_InsertHiScore(SnakeHiScoreTable_t *tbl, uint16_t score,
                           uint8_t month, uint8_t day, uint8_t hour, uint8_t minute)
{
    if (!tbl || score == 0U) {
        return -1;
    }

    int8_t pos = -1;
    for (uint8_t i = 0U; i < SNAKE_TOP_COUNT; i++) {
        if (score > tbl->entries[i].score) {
            pos = (int8_t)i;
            break;
        }
    }
    if (pos < 0) {
        return -1;
    }

    for (int8_t j = (int8_t)(SNAKE_TOP_COUNT - 1U); j > pos; j--) {
        tbl->entries[j] = tbl->entries[j - 1];
    }

    tbl->entries[pos].score  = score;
    tbl->entries[pos].month  = month;
    tbl->entries[pos].day    = day;
    tbl->entries[pos].hour   = hour;
    tbl->entries[pos].minute = minute;
    tbl->magic    = SNAKE_HISCORE_MAGIC;
    tbl->version  = SNAKE_HISCORE_VERSION;
    tbl->reserved = 0U;
    return pos;
}

void Snake_FormatHiScoreRow(uint8_t rank_1based, const SnakeScoreEntry_t *entry,
                            char *out, size_t out_sz)
{
    if (!out || out_sz == 0U) {
        return;
    }
    if (!entry || entry->score == 0U) {
        snprintf(out, out_sz, "%u. --- --/-- --:--", (unsigned int)rank_1based);
    } else {
        snprintf(out, out_sz, "%u.%4u %02u/%02u %02u:%02u",
                 (unsigned int)rank_1based,
                 (unsigned int)entry->score,
                 (unsigned int)entry->month,
                 (unsigned int)entry->day,
                 (unsigned int)entry->hour,
                 (unsigned int)entry->minute);
    }
}

static void snake_hiscores_load(void)
{
    SnakeHiScoreTable_t tmp;
    memset(&tmp, 0, sizeof(tmp));
    sFLASH_ReadBuffer((uint8_t *)&tmp, SNAKE_HISCORE_FLASH_ADDR, (uint16_t)sizeof(tmp));

    if (tmp.magic == SNAKE_HISCORE_MAGIC && tmp.version == SNAKE_HISCORE_VERSION) {
        s_hiscores = tmp;
        for (uint8_t i = 0U; i < SNAKE_TOP_COUNT; i++) {
            if (s_hiscores.entries[i].score == 0xFFFFU) {
                memset(&s_hiscores.entries[i], 0, sizeof(SnakeScoreEntry_t));
            }
        }
    } else {
        memset(&s_hiscores, 0, sizeof(s_hiscores));
        s_hiscores.magic   = SNAKE_HISCORE_MAGIC;
        s_hiscores.version = SNAKE_HISCORE_VERSION;
    }
}

static void snake_hiscores_save(void)
{
    s_hiscores.magic   = SNAKE_HISCORE_MAGIC;
    s_hiscores.version = SNAKE_HISCORE_VERSION;
    Settings_WriteHiScoreBlock((const uint8_t *)&s_hiscores, (uint16_t)sizeof(s_hiscores));
}

static bool snake_occupies(uint8_t pos)
{
    const uint8_t *ring = snake_ring();
    uint8_t idx = s_tail_idx;
    for (uint8_t i = 0U; i < s_len; i++) {
        if (ring[idx] == pos) {
            return true;
        }
        idx = (uint8_t)((idx + 1U) & SNAKE_RING_MASK);
    }
    return false;
}

/* ============================================================================
 * Fast Single-Window SPI1 8x8 Cell Blitter (Zero Full-Screen Flicker)
 * ============================================================================ */

static void snake_spi1_tx_pixel(uint16_t color)
{
    uint8_t hi = (uint8_t)(color >> 8);
    uint8_t lo = (uint8_t)(color & 0xFFU);

    while (SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_TE_FLAG) == RESET) {}
    SPI_I2S_TransmitData(NV3029_SPI, hi);
    while (SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_TE_FLAG) == RESET) {}
    SPI_I2S_TransmitData(NV3029_SPI, lo);
}

static void snake_spi1_wait_done(void)
{
    while (SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_TE_FLAG) == RESET) {}
    while (SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_BUSY_FLAG) == SET) {}
}

/**
 * @brief Blit an 8x8 palette-indexed sprite into one grid cell in a single
 *        LCD_SetWindow + 64-pixel SPI1 burst, rotating a RIGHT-facing template
 *        into any SnakeDir_t orientation on the fly.
 */
static void snake_blit_sprite(uint8_t pos, const uint8_t spr[8][8],
                              SnakeDir_t dir, bool hide_tongue_tip)
{
    uint8_t px = (uint8_t)(SNAKE_FIELD_X + SNAKE_X(pos) * SNAKE_CELL_PX);
    uint8_t py = (uint8_t)(SNAKE_FIELD_Y + SNAKE_Y(pos) * SNAKE_CELL_PX);

    spi1_config(false);
    LCD_cs_low();
    LCD_SetWindow(px, py, (uint8_t)(px + 7U), (uint8_t)(py + 7U));
    LCD_dc_data();

    for (uint8_t r = 0U; r < 8U; r++) {
        for (uint8_t c = 0U; c < 8U; c++) {
            uint8_t sr, sc;
            switch (dir) {
            case SNAKE_DIR_RIGHT: sr = r;                  sc = c;                  break;
            case SNAKE_DIR_DOWN:  sr = (uint8_t)(7U - c);  sc = r;                  break;
            case SNAKE_DIR_LEFT:  sr = r;                  sc = (uint8_t)(7U - c);  break;
            case SNAKE_DIR_UP:
            default:              sr = c;                  sc = (uint8_t)(7U - r);  break;
            }
            uint8_t idx = spr[sr][sc];
            if (hide_tongue_tip && (sr == 3U) && (sc == 7U)) {
                idx = 0U; /* Subtle 1 px <-> 2 px tongue flicker */
            }
            snake_spi1_tx_pixel(k_snake_palette[idx]);
        }
    }

    snake_spi1_wait_done();
    LCD_cs_high();
}

static void snake_erase_cell(uint8_t pos)
{
    uint8_t px = (uint8_t)(SNAKE_FIELD_X + SNAKE_X(pos) * SNAKE_CELL_PX);
    uint8_t py = (uint8_t)(SNAKE_FIELD_Y + SNAKE_Y(pos) * SNAKE_CELL_PX);
    LCD_FillRect(px, py, SNAKE_CELL_PX, SNAKE_CELL_PX, COLOR_BLACK);
}

static SnakeDir_t snake_dir_between(uint8_t from_pos, uint8_t to_pos)
{
    int8_t dx = (int8_t)SNAKE_X(to_pos) - (int8_t)SNAKE_X(from_pos);
    int8_t dy = (int8_t)SNAKE_Y(to_pos) - (int8_t)SNAKE_Y(from_pos);
    if (dx > 0) return SNAKE_DIR_RIGHT;
    if (dx < 0) return SNAKE_DIR_LEFT;
    if (dy > 0) return SNAKE_DIR_DOWN;
    return SNAKE_DIR_UP;
}

static void snake_draw_tail_cell(void)
{
    if (s_len < 2U) {
        return;
    }
    const uint8_t *ring = snake_ring();
    uint8_t tail_pos = ring[s_tail_idx];
    uint8_t next_pos = ring[(uint8_t)((s_tail_idx + 1U) & SNAKE_RING_MASK)];
    SnakeDir_t tdir  = snake_dir_between(tail_pos, next_pos);
    snake_blit_sprite(tail_pos, k_spr_tail_r, tdir, false);
}

static void snake_draw_header(void)
{
    char line[24];
    uint16_t best = Snake_GetBestScore();
    if (s_score > best) {
        best = s_score;
    }
    LCD_FillRect(0U, 0U, NV3029_WIDTH, SNAKE_HDR_H, COLOR_NAVY);
    snprintf(line, sizeof(line), "SC:%-4u     HI:%-4u",
             (unsigned int)s_score, (unsigned int)best);
    LCD_draw_string(4U, 2U, line, COLOR_WHITE, COLOR_NAVY, 1U);
}

static void snake_spawn_food(void)
{
    uint16_t total = (uint16_t)(SNAKE_GRID_COLS * SNAKE_GRID_ROWS);
    uint16_t start = (uint16_t)(snake_rand_next() % total);
    for (uint16_t tries = 0U; tries < total; tries++) {
        uint16_t cell = (uint16_t)((start + tries) % total);
        uint8_t  fx   = (uint8_t)(cell % SNAKE_GRID_COLS);
        uint8_t  fy   = (uint8_t)(cell / SNAKE_GRID_COLS);
        uint8_t  pos  = SNAKE_PACK(fx, fy);
        if (!snake_occupies(pos)) {
            s_food_pos = pos;
            snake_blit_sprite(pos, k_spr_apple, SNAKE_DIR_RIGHT, false);
            return;
        }
    }
}

static void snake_start_round(void)
{
    uint8_t *ring = snake_ring();
    s_game_over   = false;
    s_score       = 0U;
    s_last_rank   = -1;
    s_dir         = SNAKE_DIR_RIGHT;
    s_turn_q_len  = 0U;
    s_tick_phase  = 0U;
    s_tail_idx    = 0U;
    s_len         = 3U;

    ring[0] = SNAKE_PACK(4U, 8U);
    ring[1] = SNAKE_PACK(5U, 8U);
    ring[2] = SNAKE_PACK(6U, 8U);
    s_head_idx = 2U;

    s_rng_state ^= (Button_GetTicks() + 0x9E3779B9UL);

    LCD_fill_screen(COLOR_BLACK);
    snake_draw_header();

    /* 2 px darkcyan arena wall border */
    LCD_FillRect(SNAKE_WALL_X, SNAKE_WALL_Y, SNAKE_WALL_W, 2U, COLOR_DARKCYAN);
    LCD_FillRect(SNAKE_WALL_X, (uint8_t)(SNAKE_WALL_Y + SNAKE_WALL_H - 2U), SNAKE_WALL_W, 2U, COLOR_DARKCYAN);
    LCD_FillRect(SNAKE_WALL_X, SNAKE_WALL_Y, 2U, SNAKE_WALL_H, COLOR_DARKCYAN);
    LCD_FillRect((uint8_t)(SNAKE_WALL_X + SNAKE_WALL_W - 2U), SNAKE_WALL_Y, 2U, SNAKE_WALL_H, COLOR_DARKCYAN);

    /* Initial 3-segment snake: tapered tail + scaly body + directional head */
    snake_draw_tail_cell();
    snake_blit_sprite(ring[1], k_spr_body, SNAKE_DIR_RIGHT, false);
    snake_blit_sprite(ring[2], k_spr_head_r, s_dir, false);
    snake_spawn_food();

    /* Footer hint */
    LCD_FillRect(0U, SNAKE_FOOTER_LINE_Y, NV3029_WIDTH, 1U, COLOR_DARKGREY);
    LCD_draw_string(10U, SNAKE_FOOTER_TXT_Y, "1x:L  2x:R  3s:Exit", COLOR_DARKGREY, COLOR_BLACK, 1U);

    s_last_step_ms = Button_GetTicks();
}

static void snake_show_game_over(void)
{
    uint8_t ry, rmo, rd, rh, rmi, rs;
    rtcGetDateTime(&ry, &rmo, &rd, &rh, &rmi, &rs);

    s_last_rank = Snake_InsertHiScore(&s_hiscores, s_score, rmo, rd, rh, rmi);
    if (s_last_rank >= 0) {
        snake_hiscores_save();
    }

    s_game_over  = true;
    s_turn_q_len = 0U;
    LCD_fill_screen(COLOR_BLACK);

    LCD_FillRect(0U, 0U, NV3029_WIDTH, 18U, COLOR_MAROON);
    LCD_draw_string(10U, 2U, "GAME OVER", COLOR_YELLOW, COLOR_MAROON, 2U);

    char buf[24];
    snprintf(buf, sizeof(buf), "SCORE: %u", (unsigned int)s_score);
    LCD_draw_string(28U, 24U, buf, COLOR_WHITE, COLOR_BLACK, 1U);

    if (s_last_rank >= 0) {
        LCD_draw_string(16U, 36U, "NEW HIGH SCORE!", COLOR_GREEN, COLOR_BLACK, 1U);
    }

    LCD_FillRect(0U, 49U, NV3029_WIDTH, 1U, COLOR_DARKGREY);
    LCD_draw_string(16U, 53U, "TOP 5 HIGH SCORES", COLOR_CYAN, COLOR_BLACK, 1U);

    for (uint8_t i = 0U; i < SNAKE_TOP_COUNT; i++) {
        Snake_FormatHiScoreRow((uint8_t)(i + 1U), &s_hiscores.entries[i], buf, sizeof(buf));
        uint16_t col = ((int8_t)i == s_last_rank) ? COLOR_YELLOW
                     : (s_hiscores.entries[i].score > 0U) ? COLOR_WHITE
                     : COLOR_DARKGREY;
        LCD_draw_string(4U, (uint16_t)(67U + i * 14U), buf, col, COLOR_BLACK, 1U);
    }

    LCD_FillRect(0U, SNAKE_FOOTER_LINE_Y, NV3029_WIDTH, 1U, COLOR_DARKGREY);
    LCD_draw_string(10U, SNAKE_FOOTER_TXT_Y, "1x:Play    3s:Home", COLOR_LIGHTGREY, COLOR_BLACK, 1U);
}

/* ============================================================================
 * Public API
 * ============================================================================ */

void Snake_Enter(void)
{
    if (s_active) {
        return;
    }
    s_active = true;
    snake_hiscores_load();
    Button_SetMultiClickMax(2U);
    Button_SetMultiClickWindow(SNAKE_MULTICLICK_WINDOW_MS);
    snake_start_round();
    SleepWake_ResetTimer();
}

void Snake_Exit(void)
{
    if (!s_active) {
        return;
    }
    s_active     = false;
    s_game_over  = false;
    s_turn_q_len = 0U;
    Button_SetMultiClickMax(BUTTON_MULTICLICK_MAX);
    Button_SetMultiClickWindow(BUTTON_MULTICLICK_WINDOW_MS);
    LCD_fill_screen(COLOR_BLACK);
    SleepWake_ResetTimer();
}

bool Snake_IsActive(void)
{
    return s_active;
}

bool Snake_IsGameOver(void)
{
    return s_active && s_game_over;
}

void Snake_TurnLeft(void)
{
    if (!s_active) return;
    if (s_game_over) {
        snake_start_round();
        return;
    }
    snake_enqueue_turn(-1);
}

void Snake_TurnRight(void)
{
    if (!s_active || s_game_over) return;
    snake_enqueue_turn(+1);
}

void Snake_Update(void)
{
    if (!s_active || s_game_over) {
        return;
    }

    uint32_t step_ms = SNAKE_BASE_STEP_MS;
    uint32_t reduce  = (uint32_t)s_score * (uint32_t)SNAKE_SPEEDUP_PER_FOOD_MS;
    if (reduce >= (SNAKE_BASE_STEP_MS - SNAKE_MIN_STEP_MS)) {
        step_ms = SNAKE_MIN_STEP_MS;
    } else {
        step_ms -= reduce;
    }

    uint32_t now = Button_GetTicks();
    if ((now - s_last_step_ms) < step_ms) {
        return;
    }
    s_last_step_ms = now;
    s_tick_phase++;

    /* Pop at most ONE queued turn per movement tick (enables crisp 1-cell U-turns) */
    int8_t turn = snake_dequeue_turn();
    if (turn != 0) {
        s_dir = Snake_ApplyRelativeTurn(s_dir, turn);
    }

    uint8_t *ring = snake_ring();
    uint8_t  head = ring[s_head_idx];
    int8_t   nx   = (int8_t)SNAKE_X(head);
    int8_t   ny   = (int8_t)SNAKE_Y(head);

    if (s_dir == SNAKE_DIR_UP)         ny--;
    else if (s_dir == SNAKE_DIR_RIGHT) nx++;
    else if (s_dir == SNAKE_DIR_DOWN)  ny++;
    else                               nx--;

    /* Wall collision */
    if (nx < 0 || nx >= (int8_t)SNAKE_GRID_COLS ||
        ny < 0 || ny >= (int8_t)SNAKE_GRID_ROWS) {
        snake_show_game_over();
        return;
    }

    uint8_t next_pos = SNAKE_PACK((uint8_t)nx, (uint8_t)ny);
    bool    ate_food = (next_pos == s_food_pos);

    /* Free tail cell first when not growing so moving into vacated tail is legal */
    uint8_t old_tail = ring[s_tail_idx];
    if (!ate_food) {
        s_tail_idx = (uint8_t)((s_tail_idx + 1U) & SNAKE_RING_MASK);
        s_len--;
    }

    /* Self collision check */
    if (snake_occupies(next_pos)) {
        snake_show_game_over();
        return;
    }

    /* Push new head into ring buffer */
    s_head_idx       = (uint8_t)((s_head_idx + 1U) & SNAKE_RING_MASK);
    ring[s_head_idx] = next_pos;
    if (s_len < 240U) {
        s_len++;
    }

    /* Incremental cell-only sprite redraw (3-4 cells total, zero flicker):
     *   1. Erase vacated tail cell (if not growing)
     *   2. Redraw new tail cell as a tapered directional tail tip
     *   3. Convert previous head cell into a scaly body segment
     *   4. Draw new directional head with eyes & flickering red tongue */
    if (!ate_food) {
        snake_erase_cell(old_tail);
        snake_draw_tail_cell();
    }
    snake_blit_sprite(head, k_spr_body, SNAKE_DIR_RIGHT, false);
    snake_blit_sprite(next_pos, k_spr_head_r, s_dir, ((s_tick_phase & 1U) != 0U));

    if (ate_food) {
        s_score++;
        snake_draw_header();
        snake_spawn_food();
    }
}

uint16_t   Snake_GetScore(void)        { return s_score; }
uint16_t   Snake_GetBestScore(void)    { return s_hiscores.entries[0].score; }
uint8_t    Snake_GetTurnQueueLen(void) { return s_turn_q_len; }
SnakeDir_t Snake_GetDir(void)          { return s_dir; }
uint8_t    Snake_GetHeadPos(void)      { return snake_ring()[s_head_idx]; }
