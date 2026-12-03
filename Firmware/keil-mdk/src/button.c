/**
 * @file button.c
 * @brief Robust debounced button timing and hold/multi-click detection using TIM1 + EXTI7
 */

#include "button.h"
#include "n32g031.h"
#include "n32g031_tim.h"
#include "n32g031_rcc.h"
#include "n32g031_gpio.h"
#include "n32g031_exti.h"

/* Button GPIO configuration (PA7, active LOW with pull-up) */
#define BUTTON_PORT         GPIOA
#define BUTTON_PIN          GPIO_PIN_7
#define BUTTON_EXTI_LINE    EXTI_LINE7

/* TIM1 configuration for 1ms hardware timebase */
#define BUTTON_TIMER        TIM1
#define BUTTON_TIMER_CLK    RCC_APB2_PERIPH_TIM1

/* Shared state between EXTI7 ISR and main loop */
static volatile ButtonHandler_t g_button_handler = {0};
static volatile uint32_t s_ms_ticks = 0;
static volatile uint16_t s_last_tim_cnt = 0;

/* Critical section helpers (CMSIS Cortex-M0 PRIMASK save/restore) */
static uint32_t button_irq_lock(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

static void button_irq_unlock(uint32_t primask)
{
    __set_PRIMASK(primask);
}

/* Read live active-LOW button state from PA7 */
static bool button_read_pin_low(void)
{
    return (GPIO_ReadInputDataBit(BUTTON_PORT, BUTTON_PIN) == RESET);
}

/**
 * @brief Advance monotonic 32-bit ms counter from 16-bit TIM1 CNT
 * Must be called with IRQs locked.
 */
static uint32_t button_sync_ticks_locked(void)
{
    uint16_t now_cnt = (uint16_t)TIM_GetCnt(BUTTON_TIMER);
    uint16_t delta   = (uint16_t)(now_cnt - s_last_tim_cnt);
    s_last_tim_cnt   = now_cnt;
    s_ms_ticks      += (uint32_t)delta;
    return s_ms_ticks;
}

/**
 * @brief Begin tracking a new press cycle (called with IRQs locked)
 */
static void button_begin_press_locked(uint32_t now)
{
    g_button_handler.raw_pressed          = true;
    g_button_handler.is_pressed           = false;
    g_button_handler.release_pending      = false;
    g_button_handler.press_start_time     = now;
    g_button_handler.long_triggered       = false;
    g_button_handler.very_long_triggered  = false;
    g_button_handler.pressed_on_wakeup    = false;
    g_button_handler.ignore_until_release = false;
}

/**
 * @brief Finalize a debounced button release (called with IRQs locked)
 */
static void button_finalize_release_locked(uint32_t release_ts)
{
    uint32_t duration = release_ts - g_button_handler.press_start_time;

    g_button_handler.raw_pressed     = false;
    g_button_handler.is_pressed      = false;
    g_button_handler.release_pending = false;

    /* Ignore wakeup-hold release so it does not trigger a false short press */
    if (g_button_handler.ignore_until_release)
    {
        g_button_handler.ignore_until_release = false;
        g_button_handler.press_duration       = duration;
        g_button_handler.long_triggered       = false;
        g_button_handler.very_long_triggered  = false;
        return;
    }

    /* Reject sub-debounce noise glitches */
    if (duration < BUTTON_DEBOUNCE_MS)
    {
        return;
    }

    g_button_handler.press_duration = duration;

    /* Only emit an action on release if a live hold action did not already fire */
    if (!g_button_handler.long_triggered && !g_button_handler.very_long_triggered)
    {
        if (duration < BUTTON_SHORT_PRESS_MS)
        {
            g_button_handler.last_action = BUTTON_STATE_SHORT_PRESS;

            /* Multi-click tracking (stock btn_multiclick_timeout_tick style) */
            if (g_button_handler.click_count < 0xFFU)
            {
                g_button_handler.click_count++;
            }
            g_button_handler.last_click_time = release_ts;

            if (g_button_handler.click_count >= BUTTON_MULTICLICK_MAX)
            {
                g_button_handler.completed_clicks = g_button_handler.click_count;
                g_button_handler.click_count      = 0U;
            }
        }
        else
        {
            /* Handles the case where BUTTON_SHORT_PRESS_MS < BUTTON_LONG_PRESS_MS */
            g_button_handler.last_action = BUTTON_STATE_LONG_PRESS;
            g_button_handler.click_count = 0U;
        }
    }

    g_button_handler.long_triggered      = false;
    g_button_handler.very_long_triggered = false;
}

/**
 * @brief Initialize TIM1 (1kHz / 1ms tick) and reset button state
 */
void Button_Init(void)
{
    TIM_TimeBaseInitType TIM_TimeBaseStructure;
    uint32_t primask = button_irq_lock();

    RCC_EnableAPB2PeriphClk(BUTTON_TIMER_CLK, ENABLE);

    TIM_InitTimBaseStruct(&TIM_TimeBaseStructure);
    TIM_TimeBaseStructure.Period    = 0xFFFFU;
    TIM_TimeBaseStructure.Prescaler = (uint16_t)((BUTTON_TIMER_CLK_HZ / 1000UL) - 1UL);
    TIM_TimeBaseStructure.ClkDiv    = 0U;
    TIM_TimeBaseStructure.CntMode   = TIM_CNT_MODE_UP;
    TIM_InitTimeBase(BUTTON_TIMER, &TIM_TimeBaseStructure);
    TIM_Enable(BUTTON_TIMER, ENABLE);

    s_last_tim_cnt = (uint16_t)TIM_GetCnt(BUTTON_TIMER);
    s_ms_ticks     = 0U;

    g_button_handler.press_start_time     = 0U;
    g_button_handler.press_duration       = 0U;
    g_button_handler.release_start_time   = 0U;
    g_button_handler.last_click_time      = 0U;
    g_button_handler.last_action          = BUTTON_STATE_NONE;
    g_button_handler.click_count          = 0U;
    g_button_handler.completed_clicks     = 0U;
    g_button_handler.is_pressed           = false;
    g_button_handler.raw_pressed          = false;
    g_button_handler.release_pending      = false;
    g_button_handler.long_triggered       = false;
    g_button_handler.very_long_triggered  = false;
    g_button_handler.pressed_on_wakeup    = false;
    g_button_handler.ignore_until_release = false;

    /* If button is already held at boot, track it without firing a spurious short press */
    if (button_read_pin_low())
    {
        g_button_handler.raw_pressed          = true;
        g_button_handler.is_pressed           = true;
        g_button_handler.press_start_time     = 0U;
        g_button_handler.ignore_until_release = true;
    }

    button_irq_unlock(primask);
}

/**
 * @brief Get monotonic 32-bit millisecond tick count
 */
uint32_t Button_GetTicks(void)
{
    uint32_t primask = button_irq_lock();
    uint32_t now     = button_sync_ticks_locked();
    button_irq_unlock(primask);
    return now;
}

/**
 * @brief Poll physical PA7 state, settle debounces, trigger live holds, and close multi-click window
 */
void Button_Update(void)
{
    uint32_t primask = button_irq_lock();
    uint32_t now     = button_sync_ticks_locked();
    bool pin_low     = button_read_pin_low();

    if (pin_low)
    {
        if (!g_button_handler.raw_pressed)
        {
            /* Fallback press detection if EXTI7 did not fire */
            button_begin_press_locked(now);
        }
        else if (g_button_handler.release_pending)
        {
            /* Pin returned LOW during release debounce -> contact bounce, cancel release */
            g_button_handler.release_pending = false;
        }

        uint32_t held_ms = now - g_button_handler.press_start_time;

        /* Confirm debounced press */
        if (!g_button_handler.is_pressed && (held_ms >= BUTTON_DEBOUNCE_MS))
        {
            g_button_handler.is_pressed = true;
        }

        /* Live one-shot hold thresholds (stock btn_pa7_debounce_tick + inputs_process_all style) */
        if (g_button_handler.is_pressed && !g_button_handler.ignore_until_release)
        {
            if (!g_button_handler.very_long_triggered && (held_ms >= BUTTON_VERY_LONG_PRESS_MS))
            {
                g_button_handler.very_long_triggered = true;
                g_button_handler.long_triggered      = true;
                g_button_handler.click_count         = 0U;
                g_button_handler.last_action         = BUTTON_STATE_VERY_LONG_PRESS;
            }
            else if (!g_button_handler.long_triggered && (held_ms >= BUTTON_LONG_PRESS_MS))
            {
                g_button_handler.long_triggered = true;
                g_button_handler.click_count    = 0U;
                g_button_handler.last_action    = BUTTON_STATE_LONG_PRESS;
            }
        }
    }
    else
    {
        /* Pin is currently HIGH */
        if (g_button_handler.raw_pressed)
        {
            if (!g_button_handler.release_pending)
            {
                /* Fallback release detection if rising-edge EXTI7 is not enabled */
                g_button_handler.release_pending    = true;
                g_button_handler.release_start_time = now;
            }

            if ((now - g_button_handler.release_start_time) >= BUTTON_DEBOUNCE_MS)
            {
                button_finalize_release_locked(g_button_handler.release_start_time);
            }
        }

        /* Close multi-click window once idle long enough after last short click */
        if ((g_button_handler.click_count > 0U) &&
            !g_button_handler.raw_pressed &&
            ((now - g_button_handler.last_click_time) >= BUTTON_MULTICLICK_WINDOW_MS))
        {
            g_button_handler.completed_clicks = g_button_handler.click_count;
            g_button_handler.click_count      = 0U;
        }
    }

    button_irq_unlock(primask);
}

ButtonState_t Button_GetLastAction(void)
{
    return g_button_handler.last_action;
}

void Button_ClearAction(void)
{
    uint32_t primask = button_irq_lock();
    g_button_handler.last_action = BUTTON_STATE_NONE;
    button_irq_unlock(primask);
}

uint32_t Button_GetPressDuration(void)
{
    uint32_t primask = button_irq_lock();
    uint32_t duration;

    if (g_button_handler.is_pressed)
    {
        uint32_t now = button_sync_ticks_locked();
        duration = now - g_button_handler.press_start_time;
    }
    else
    {
        duration = g_button_handler.press_duration;
    }

    button_irq_unlock(primask);
    return duration;
}

bool Button_IsPressed(void)
{
    return g_button_handler.is_pressed || button_read_pin_low();
}

bool Button_WasPressedOnWakeup(void)
{
    return g_button_handler.pressed_on_wakeup;
}

void Button_SetPressedOnWakeup(void)
{
    uint32_t primask = button_irq_lock();
    uint32_t now     = button_sync_ticks_locked();

    g_button_handler.pressed_on_wakeup    = true;
    g_button_handler.ignore_until_release = true;

    if (!g_button_handler.raw_pressed)
    {
        g_button_handler.raw_pressed      = true;
        g_button_handler.is_pressed       = true;
        g_button_handler.release_pending  = false;
        g_button_handler.press_start_time = now;
    }

    button_irq_unlock(primask);
}

void Button_ClearPressedOnWakeup(void)
{
    uint32_t primask = button_irq_lock();
    g_button_handler.pressed_on_wakeup = false;
    button_irq_unlock(primask);
}

uint8_t Button_GetMultiClickCount(void)
{
    return g_button_handler.completed_clicks;
}

void Button_ClearMultiClickCount(void)
{
    uint32_t primask = button_irq_lock();
    g_button_handler.completed_clicks = 0U;
    button_irq_unlock(primask);
}

/**
 * @brief EXTI7 falling-edge ISR hook (PA7 pressed -> LOW)
 */
void Button_HandlePressInterrupt(void)
{
    uint32_t primask = button_irq_lock();
    uint32_t now     = button_sync_ticks_locked();

    if (!g_button_handler.raw_pressed)
    {
        button_begin_press_locked(now);
    }
    else if (g_button_handler.release_pending)
    {
        if ((now - g_button_handler.release_start_time) < BUTTON_DEBOUNCE_MS)
        {
            /* Contact bounce during press/release: keep original press_start_time */
            g_button_handler.release_pending = false;
        }
        else
        {
            /* Previous press already settled before Button_Update() ran: finalize it, then start new press */
            button_finalize_release_locked(g_button_handler.release_start_time);
            button_begin_press_locked(now);
        }
    }

    button_irq_unlock(primask);
}

/**
 * @brief EXTI7 rising-edge ISR hook (PA7 released -> HIGH)
 */
void Button_HandleReleaseInterrupt(void)
{
    uint32_t primask = button_irq_lock();
    uint32_t now     = button_sync_ticks_locked();

    if (g_button_handler.raw_pressed && !g_button_handler.release_pending)
    {
        g_button_handler.release_pending    = true;
        g_button_handler.release_start_time = now;
    }

    button_irq_unlock(primask);
}
