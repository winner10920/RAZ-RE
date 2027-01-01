/**
 * @file snake.h
 * @brief 128x160 Snake game app with instant 2x turns, 2-deep FIFO turn queue,
 *        single-burst 8x8 pixel-art sprites, buffer[] ring storage, and
 *        SPI Flash Top-5 high scores.
 */

#ifndef __SNAKE_H__
#define __SNAKE_H__

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SNAKE_HISCORE_MAGIC         0x314B4E53UL /* "SNK1" */
#define SNAKE_HISCORE_VERSION       1U
#define SNAKE_TOP_COUNT             5U

#define SNAKE_GRID_COLS             15U
#define SNAKE_GRID_ROWS             16U
#define SNAKE_CELL_PX               8U
#define SNAKE_EXIT_HOLD_MS          3000U   /* 3.0 s hold exits Snake to Home Screen */

/* Responsive turning & balanced pace configuration */
#define SNAKE_MULTICLICK_WINDOW_MS  180U    /* Fast 1x Left + instant max=2 Right    */
#define SNAKE_CLICK_WINDOW_MS       SNAKE_MULTICLICK_WINDOW_MS
#define SNAKE_TURN_QUEUE_CAP        2U      /* 2-deep FIFO for crisp 1-cell U-turns  */
#define SNAKE_BASE_STEP_MS          350U    /* Starting movement tick (340..360 ms)  */
#define SNAKE_MIN_STEP_MS           215U    /* Playable high-score floor (210..220)  */
#define SNAKE_SPEEDUP_PER_FOOD_MS   6U      /* Step acceleration per apple eaten     */

typedef enum {
    SNAKE_DIR_UP    = 0U,
    SNAKE_DIR_RIGHT = 1U,
    SNAKE_DIR_DOWN  = 2U,
    SNAKE_DIR_LEFT  = 3U
} SnakeDir_t;

typedef struct __attribute__((packed)) {
    uint16_t score;
    uint8_t  month;   /* 1..12 */
    uint8_t  day;     /* 1..31 */
    uint8_t  hour;    /* 0..23 */
    uint8_t  minute;  /* 0..59 */
} SnakeScoreEntry_t;

typedef struct __attribute__((packed)) {
    uint32_t          magic;
    uint16_t          version;
    uint16_t          reserved;
    SnakeScoreEntry_t entries[SNAKE_TOP_COUNT];
} SnakeHiScoreTable_t;

void       Snake_Enter(void);
void       Snake_Exit(void);
bool       Snake_IsActive(void);
bool       Snake_IsGameOver(void);

void       Snake_TurnLeft(void);    /* 1x click: push Left turn (or restart on Game Over) */
void       Snake_TurnRight(void);   /* 2x click: push Right turn (instant with max=2)     */
void       Snake_Update(void);

uint16_t   Snake_GetScore(void);
uint16_t   Snake_GetBestScore(void);
uint8_t    Snake_GetTurnQueueLen(void);
SnakeDir_t Snake_GetDir(void);
uint8_t    Snake_GetHeadPos(void);

/* Exposed pure helpers for host unit tests & simulator verification */
SnakeDir_t Snake_ApplyRelativeTurn(SnakeDir_t cur, int8_t turn_dir);
int8_t     Snake_InsertHiScore(SnakeHiScoreTable_t *tbl, uint16_t score,
                               uint8_t month, uint8_t day, uint8_t hour, uint8_t minute);
void       Snake_FormatHiScoreRow(uint8_t rank_1based, const SnakeScoreEntry_t *entry,
                                  char *out, size_t out_sz);

#ifdef __cplusplus
}
#endif

#endif /* __SNAKE_H__ */
