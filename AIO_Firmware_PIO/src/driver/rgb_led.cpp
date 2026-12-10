#include "rgb_led.h"
#include "common.h"
#include <Arduino.h>
#include <freertos/semphr.h>
#include <freertos/timers.h>

namespace
{
constexpr uint32_t state_changed = 1u;
constexpr uint32_t timer_step = 2u;
constexpr uint32_t no_flash = UINT32_MAX;
constexpr TickType_t feedback_duration = pdMS_TO_TICKS(300);
constexpr uint8_t feedback_brightness = 48;
constexpr uint32_t led_task_stack_bytes = 2048;

enum class FrameType : uint8_t { None, Rgb, Hsv };

struct LedFrame
{
    FrameType type;
    uint8_t component_0;
    uint8_t component_1;
    uint8_t component_2;
    uint8_t brightness;
};

StaticSemaphore_t state_mutex_storage;
StaticTimer_t pattern_timer_storage;
SemaphoreHandle_t state_mutex = nullptr;
TimerHandle_t pattern_timer = nullptr;
TaskHandle_t led_task = nullptr;
LED_RUN_MODE run_mode = RUN_MODE_NONE;
RgbParam g_rgb;
RgbRunStatus rgb_status;
bool feedback_enabled = false;
bool flashing = false;
uint32_t pending_flash = no_flash;

TickType_t patternPeriod(int ms)
{
    const TickType_t ticks = pdMS_TO_TICKS(ms > 0 ? ms : 1);
    return ticks > 0 ? ticks : 1;
}

void ledTask(void *);
void onceChange();
void hsvModeChange();
void rgbModeChange();
void count_cur_brightness();

void timerStep(TimerHandle_t timer)
{
    if (xSemaphoreTake(state_mutex, 0) != pdTRUE)
    {
        return;
    }
    if (run_mode == RUN_MODE_TIMER)
    {
        xTaskNotify(led_task, timer_step, eSetBits);
    }
    else
    {
        // Retry an idle transition's stop if the timer queue was full.
        xTimerStop(timer, 0);
    }
    xSemaphoreGive(state_mutex);
}

void enterIdle(bool allow_feedback)
{
    if (led_task == nullptr)
    {
        return;
    }

    xSemaphoreTake(state_mutex, portMAX_DELAY);
    if (run_mode == RUN_MODE_TIMER)
    {
        xTimerStop(pattern_timer, 0);
    }
    run_mode = RUN_MODE_NONE;
    feedback_enabled = allow_feedback;
    if (!allow_feedback)
    {
        pending_flash = no_flash;
        flashing = false;
    }
    xTaskNotify(led_task, state_changed, eSetBits);
    xSemaphoreGive(state_mutex);
}
}

void Pixel::init()
{
    FastLED.addLeds<WS2812, RGB_LED_PIN, GRB>(rgb_buffers, RGB_LED_NUM);
    state_mutex = xSemaphoreCreateMutexStatic(&state_mutex_storage);
    if (state_mutex != nullptr &&
        xTaskCreatePinnedToCore(ledTask, "led_taskHandler", led_task_stack_bytes, this,
                                TASK_RGB_PRIORITY, &led_task, xPortGetCoreID()) != pdPASS)
    {
        led_task = nullptr;
    }
}

Pixel &Pixel::setRGB(int r, int g, int b)
{
    for (int pos = 0; pos < RGB_LED_NUM; ++pos)
    {
        rgb_buffers[pos] = CRGB(r, g, b);
    }
    FastLED.show();

    return *this;
}

Pixel &Pixel::setHVS(uint8_t ih, uint8_t is, uint8_t iv)
{
    for (int pos = 0; pos < RGB_LED_NUM; ++pos)
    {
        rgb_buffers[pos].setHSV(ih, is, iv);
    }
    FastLED.show();

    return *this;
}

Pixel &Pixel::fill_rainbow(int min_r, int max_r,
                           int min_g, int max_g,
                           int min_b, int max_b)
{
    fill_gradient(rgb_buffers, 0, CHSV(50, 255, 255), 29, CHSV(150, 255, 255), SHORTEST_HUES);
    FastLED.show();

    return *this;
}

Pixel &Pixel::setBrightness(float duty)
{
    duty = constrain(duty, 0, 1);
    FastLED.setBrightness((uint8_t)(255 * duty));
    FastLED.show();

    return *this;
}

bool set_rgb_and_run(RgbParam *rgb_setting, LED_RUN_MODE mode)
{
    if (mode >= RUN_MODE_NONE || rgb_setting == nullptr || led_task == nullptr)
    {
        return false;
    }

    xSemaphoreTake(state_mutex, portMAX_DELAY);
    if (mode == RUN_MODE_TIMER)
    {
        const TickType_t period = patternPeriod(rgb_setting->time);
        if (pattern_timer == nullptr)
        {
            pattern_timer = xTimerCreateStatic("led_timerHandler", period, pdTRUE, nullptr,
                                               timerStep, &pattern_timer_storage);
        }
        if (pattern_timer == nullptr || xTimerChangePeriod(pattern_timer, period, 0) != pdPASS)
        {
            xSemaphoreGive(state_mutex);
            return false;
        }
        pending_flash = no_flash;
        flashing = false;
    }
    else if (run_mode == RUN_MODE_TIMER)
    {
        xTimerStop(pattern_timer, 0);
    }
    run_mode = mode;
    feedback_enabled = false;
    g_rgb = *rgb_setting;

    // 拷贝数据
    if (LED_MODE_RGB == g_rgb.mode)
    {
        rgb_status.current_r = g_rgb.min_value_r;
        rgb_status.current_g = g_rgb.min_value_g;
        rgb_status.current_b = g_rgb.min_value_b;
        rgb_status.current_brightness = g_rgb.min_brightness;
        rgb_status.pos = 0;
    }
    else if (LED_MODE_HSV == g_rgb.mode)
    {
        rgb_status.current_h = g_rgb.min_value_h;
        rgb_status.current_s = g_rgb.min_value_s;
        rgb_status.current_v = g_rgb.min_value_v;
        rgb_status.current_brightness = g_rgb.min_brightness;
        rgb_status.pos = 0;
    }

    xTaskNotify(led_task, state_changed, eSetBits);
    xSemaphoreGive(state_mutex);
    return true;
}

void rgb_feedback_only()
{
    enterIdle(true);
}

void rgb_stop()
{
    enterIdle(false);
}

void rgb_flash(uint8_t red, uint8_t green, uint8_t blue)
{
    if (led_task == nullptr || xSemaphoreTake(state_mutex, 0) != pdTRUE)
    {
        return;
    }

    if (feedback_enabled || run_mode == RUN_MODE_TASK)
    {
        pending_flash = (uint32_t(red) << 16) | (uint32_t(green) << 8) | blue;
        xTaskNotify(led_task, state_changed, eSetBits);
    }
    xSemaphoreGive(state_mutex);
}

namespace
{
void ledTask(void *parameter)
{
    Pixel &pixel = *static_cast<Pixel *>(parameter);
    // The first show installs the RMT interrupt on this worker's core.
    FastLED.setBrightness(200);
    pixel.setRGB(0, 0, 0);

    TickType_t wait_ticks = portMAX_DELAY;
    TickType_t flashed_at = 0;
    bool needs_clear = false;

    for (;;)
    {
        uint32_t events = 0;
        xTaskNotifyWait(0, UINT32_MAX, &events, wait_ticks);

        LedFrame frame{};
        xSemaphoreTake(state_mutex, portMAX_DELAY);
        const bool starts_flash = pending_flash != no_flash;
        if (starts_flash)
        {
            const uint32_t color = pending_flash;
            pending_flash = no_flash;
            frame = {FrameType::Rgb, uint8_t(color >> 16), uint8_t(color >> 8),
                     uint8_t(color), feedback_brightness};
            flashing = true;
            needs_clear = true;
        }
        if (flashing)
        {
            const TickType_t elapsed = starts_flash ? 0 : xTaskGetTickCount() - flashed_at;
            flashing = elapsed < feedback_duration;
            if (flashing)
            {
                wait_ticks = feedback_duration - elapsed;
            }
        }

        if (!flashing)
        {
            wait_ticks = portMAX_DELAY;
            const bool task_pattern = run_mode == RUN_MODE_TASK;
            if (task_pattern || (run_mode == RUN_MODE_TIMER && (events & (timer_step | state_changed))))
            {
                if (task_pattern || (events & timer_step))
                {
                    onceChange();
                }
                const float duty = constrain(rgb_status.current_brightness / 1000.0f, 0.0f, 1.0f);
                if (g_rgb.mode == LED_MODE_RGB)
                {
                    frame = {FrameType::Rgb, rgb_status.current_r, rgb_status.current_g,
                             rgb_status.current_b, uint8_t(255 * duty)};
                }
                else if (g_rgb.mode == LED_MODE_HSV)
                {
                    frame = {FrameType::Hsv, rgb_status.current_h, rgb_status.current_s,
                             rgb_status.current_v, uint8_t(255 * duty)};
                }
                needs_clear = true;
                if (task_pattern)
                {
                    wait_ticks = patternPeriod(g_rgb.time);
                }
            }
            else if (run_mode == RUN_MODE_NONE && needs_clear)
            {
                frame = {FrameType::Rgb, 0, 0, 0, 0};
                needs_clear = false;
            }
        }
        xSemaphoreGive(state_mutex);

        // Updates during show stay pending and replace this snapshot on the next wake.
        if (frame.type != FrameType::None)
        {
            FastLED.setBrightness(frame.brightness);
            if (frame.type == FrameType::Hsv)
            {
                pixel.setHVS(frame.component_0, frame.component_1, frame.component_2);
            }
            else
            {
                pixel.setRGB(frame.component_0, frame.component_1, frame.component_2);
            }
            if (starts_flash)
            {
                flashed_at = xTaskGetTickCount();
            }
        }
    }
}

void onceChange()
{
    if (LED_MODE_RGB == g_rgb.mode)
    {
        rgbModeChange();
    }
    else if (LED_MODE_HSV == g_rgb.mode)
    {
        hsvModeChange();
    }
}

void hsvModeChange()
{
    // HSV色彩的控制
    rgb_status.current_h += g_rgb.step_h;
    if (rgb_status.current_h >= g_rgb.max_value_h)
    {
        g_rgb.step_h = (-1) * g_rgb.step_h;
        rgb_status.current_h = g_rgb.max_value_h;
    }
    else if (rgb_status.current_h <= g_rgb.min_value_h)
    {
        g_rgb.step_h = (-1) * g_rgb.step_h;
        rgb_status.current_h = g_rgb.min_value_h;
    }

    rgb_status.current_s += g_rgb.step_s;
    if (rgb_status.current_s >= g_rgb.max_value_s)
    {
        g_rgb.step_s = (-1) * g_rgb.step_s;
        rgb_status.current_s = g_rgb.max_value_s;
    }
    else if (rgb_status.current_s <= g_rgb.min_value_s)
    {
        g_rgb.step_s = (-1) * g_rgb.step_s;
        rgb_status.current_s = g_rgb.min_value_s;
    }

    rgb_status.current_v += g_rgb.step_v;
    if (rgb_status.current_v >= g_rgb.max_value_v)
    {
        g_rgb.step_v = (-1) * g_rgb.step_v;
        rgb_status.current_v = g_rgb.max_value_v;
    }
    else if (rgb_status.current_v <= g_rgb.min_value_v)
    {
        g_rgb.step_v = (-1) * g_rgb.step_v;
        rgb_status.current_v = g_rgb.min_value_v;
    }

    // 计算当前背光值
    count_cur_brightness();
}

void rgbModeChange()
{
    // RGB色彩的控制
    if (0 == rgb_status.pos) // 控制到R
    {
        rgb_status.current_r += g_rgb.step_r;
        if (rgb_status.current_r >= g_rgb.max_value_r && g_rgb.step_r > 0)
        {
            rgb_status.pos = 1;
            rgb_status.current_r = g_rgb.max_value_r;
        }
        else if (rgb_status.current_r <= g_rgb.min_value_r && g_rgb.step_r < 0)
        {
            g_rgb.step_r = (-1) * g_rgb.step_r;
            rgb_status.current_r = g_rgb.min_value_r;
        }
    }
    else if (1 == rgb_status.pos) // 控制到G
    {
        rgb_status.current_g += g_rgb.step_r;
        if (rgb_status.current_g >= g_rgb.max_value_g && g_rgb.step_r > 0)
        {
            rgb_status.pos = 2;
            rgb_status.current_g = g_rgb.max_value_g;
        }
        else if (rgb_status.current_g <= g_rgb.min_value_g && g_rgb.step_r < 0)
        {
            rgb_status.pos = 0;
            rgb_status.current_g = g_rgb.min_value_g;
        }
    }
    else if (2 == rgb_status.pos) // 控制到B
    {
        rgb_status.current_b += g_rgb.step_r;
        if (rgb_status.current_b >= g_rgb.max_value_b && g_rgb.step_r > 0)
        {
            g_rgb.step_r = (-1) * g_rgb.step_r;
            rgb_status.current_b = g_rgb.max_value_b;
        }
        else if (rgb_status.current_b <= g_rgb.min_value_b && g_rgb.step_r < 0)
        {
            rgb_status.pos = 1;
            rgb_status.current_b = g_rgb.min_value_b;
        }
    }

    // 计算当前背光值
    count_cur_brightness();
}

void count_cur_brightness()
{
    // 背光的控制
    if (g_rgb.max_brightness == g_rgb.min_brightness)
    {
        rgb_status.current_brightness = g_rgb.max_brightness;
        return;
    }

    rgb_status.current_brightness += g_rgb.brightness_step;
    if (rgb_status.current_brightness >= g_rgb.max_brightness)
    {
        rgb_status.current_brightness = g_rgb.max_brightness;
        g_rgb.brightness_step = (-1) * g_rgb.brightness_step;
    }
    else if (rgb_status.current_brightness <= g_rgb.min_brightness)
    {
        rgb_status.current_brightness = g_rgb.min_brightness;
        g_rgb.brightness_step = (-1) * g_rgb.brightness_step;
    }
}

}
