#include "screen_mirror.h"
#include "screen_mirror_page.h"
#include "common.h"
#include "network.h"

#include <esp_http_server.h>
#include <lwip/sockets.h>
#include <cstdlib>
#include <memory>

namespace
{
constexpr uint16_t mirror_port = 8082;
constexpr int full_size = 240;
constexpr int reduced_size = 120;
static_assert(SCREEN_WIDTH == full_size && SCREEN_HEIGHT == full_size,
              "The mirror page expects a 240 x 240 display");
static_assert(LV_COLOR_DEPTH == 16, "The mirror expects RGB565 LVGL pixels");

struct Capture
{
    uint8_t *pixels;
    int side;
    unsigned source_pixels;
    bool ready;
};

struct Frame
{
    std::unique_ptr<uint8_t, decltype(&std::free)> pixels{nullptr, &std::free};
    int side;
};

enum class FrameStatus
{
    Ready,
    Idle,
    Busy
};

lv_obj_t *menu_screen = nullptr;
lv_obj_t *aquarium_screen = nullptr;
SemaphoreHandle_t capture_mutex = nullptr;
SemaphoreHandle_t capture_done = nullptr;
SemaphoreHandle_t request_mutex = nullptr;
Capture *pending_capture = nullptr;
Capture *rendering_capture = nullptr;
bool screen_available = false;
httpd_handle_t mirror_server = nullptr;

void forget_screen(lv_event_t *event)
{
    lv_obj_t *screen = lv_event_get_target(event);
    if (menu_screen == screen)
    {
        menu_screen = nullptr;
    }
    if (aquarium_screen == screen)
    {
        aquarium_screen = nullptr;
    }
}

esp_err_t frame_status(httpd_req_t *request, const char *status)
{
    httpd_resp_set_status(request, status);
    return httpd_resp_send(request, "", 0);
}

bool on_station_network(httpd_req_t *request)
{
    sockaddr_in local = {};
    socklen_t length = sizeof(local);
    return WiFi.status() == WL_CONNECTED &&
           getsockname(httpd_req_to_sockfd(request), reinterpret_cast<sockaddr *>(&local), &length) == 0 &&
           local.sin_family == AF_INET && local.sin_addr.s_addr == uint32_t(WiFi.localIP());
}

esp_err_t serve_page(httpd_req_t *request)
{
    if (!on_station_network(request))
    {
        return frame_status(request, "403 Forbidden");
    }
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, screen_mirror_page, sizeof(screen_mirror_page) - 1);
}

bool init_capture()
{
    if (capture_mutex == nullptr)
    {
        capture_mutex = xSemaphoreCreateMutex();
    }
    if (capture_done == nullptr)
    {
        capture_done = xSemaphoreCreateBinary();
    }
    if (request_mutex == nullptr)
    {
        request_mutex = xSemaphoreCreateMutex();
    }
    return capture_mutex != nullptr && capture_done != nullptr && request_mutex != nullptr;
}

FrameStatus capture_frame(Frame &frame, int side)
{
    if (xSemaphoreTake(request_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
    {
        return FrameStatus::Busy;
    }
    xSemaphoreTake(capture_mutex, portMAX_DELAY);
    const bool available = screen_available;
    xSemaphoreGive(capture_mutex);
    if (!available)
    {
        xSemaphoreGive(request_mutex);
        return FrameStatus::Idle;
    }

    frame.pixels.reset(static_cast<uint8_t *>(std::malloc(side * side)));
    if (!frame.pixels && side == full_size)
    {
        side = reduced_size;
        frame.pixels.reset(static_cast<uint8_t *>(std::malloc(side * side)));
    }
    if (!frame.pixels)
    {
        xSemaphoreGive(request_mutex);
        return FrameStatus::Busy;
    }

    frame.side = side;
    Capture capture = {frame.pixels.get(), side, 0, false};
    xSemaphoreTake(capture_done, 0);
    xSemaphoreTake(capture_mutex, portMAX_DELAY);
    pending_capture = &capture;
    xSemaphoreGive(capture_mutex);

    xSemaphoreTake(capture_done, pdMS_TO_TICKS(900));
    // Synchronize with the display task before releasing the request's buffer.
    xSemaphoreTake(capture_mutex, portMAX_DELAY);
    pending_capture = nullptr;
    xSemaphoreGive(capture_mutex);
    xSemaphoreGive(request_mutex);
    return capture.ready ? FrameStatus::Ready : FrameStatus::Idle;
}

esp_err_t serve_frame(httpd_req_t *request)
{
    if (!on_station_network(request))
    {
        return frame_status(request, "403 Forbidden");
    }
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");

    Frame frame;
    const FrameStatus status = capture_frame(frame, full_size);
    if (status == FrameStatus::Idle)
    {
        return frame_status(request, "204 No Content");
    }
    if (status == FrameStatus::Busy)
    {
        return frame_status(request, "503 Service Unavailable");
    }

    httpd_resp_set_type(request, "application/octet-stream");
    return httpd_resp_send(request, reinterpret_cast<const char *>(frame.pixels.get()), frame.side * frame.side);
}
}

void screen_mirror_set_menu(lv_obj_t *screen)
{
    menu_screen = screen;
    lv_obj_add_event_cb(screen, forget_screen, LV_EVENT_DELETE, nullptr);
}

void screen_mirror_set_aquarium(lv_obj_t *screen)
{
    aquarium_screen = screen;
    lv_obj_add_event_cb(screen, forget_screen, LV_EVENT_DELETE, nullptr);
}

bool screen_mirror_screen_is_supported()
{
    lv_obj_t *active = lv_scr_act();
    return active != nullptr && (active == menu_screen || active == aquarium_screen);
}

void screen_mirror_start()
{
    static IPAddress announced_ip;
    if (mirror_server == nullptr)
    {
        static TickType_t last_attempt;
        static bool attempted = false;
        const TickType_t now = xTaskGetTickCount();
        if (attempted && now - last_attempt < pdMS_TO_TICKS(3000))
        {
            return;
        }
        attempted = true;
        last_attempt = now;

        if (!init_capture())
        {
            return;
        }

        httpd_config_t config = HTTPD_DEFAULT_CONFIG();
        config.server_port = mirror_port;
        config.max_open_sockets = 3;
        config.max_uri_handlers = 2;
        config.lru_purge_enable = true;
        config.recv_wait_timeout = 2;
        config.send_wait_timeout = 1;
        if (httpd_start(&mirror_server, &config) != ESP_OK)
        {
            return;
        }

        const httpd_uri_t page_route = {"/", HTTP_GET, serve_page, nullptr};
        const httpd_uri_t frame_route = {"/frame", HTTP_GET, serve_frame, nullptr};
        if (httpd_register_uri_handler(mirror_server, &page_route) != ESP_OK ||
            httpd_register_uri_handler(mirror_server, &frame_route) != ESP_OK)
        {
            httpd_stop(mirror_server);
            mirror_server = nullptr;
            return;
        }
        MDNS.begin("holocubic");
    }

    const IPAddress ip = WiFi.localIP();
    if (announced_ip != ip)
    {
        announced_ip = ip;
        Serial.printf("Screen mirror: http://%s:%u/\n", ip.toString().c_str(), unsigned(mirror_port));
    }
}

void screen_mirror_capture_if_requested()
{
    if (capture_mutex == nullptr || capture_done == nullptr ||
        xSemaphoreTake(capture_mutex, 0) != pdTRUE)
    {
        return;
    }

    screen_available = screen_mirror_screen_is_supported();
    if (pending_capture != nullptr)
    {
        if (screen_available)
        {
            rendering_capture = pending_capture;
            // LVGL usually flushes only changed regions. A full refresh makes
            // each browser frame complete without storing a second framebuffer.
            lv_obj_invalidate(lv_scr_act());
            lv_refr_now(lv_disp_get_default());
            rendering_capture->ready = rendering_capture->source_pixels == SCREEN_WIDTH * SCREEN_HEIGHT;
            rendering_capture = nullptr;
        }
        pending_capture = nullptr;
        xSemaphoreGive(capture_done);
    }
    xSemaphoreGive(capture_mutex);
}

void screen_mirror_copy_pixels(const lv_area_t *area, const lv_color_t *colors)
{
    if (rendering_capture == nullptr || area->x1 < 0 || area->y1 < 0 ||
        area->x2 >= SCREEN_WIDTH || area->y2 >= SCREEN_HEIGHT)
    {
        return;
    }

    Capture &capture = *rendering_capture;
    const int row_width = area->x2 - area->x1 + 1;
    const int step = full_size / capture.side;
    capture.source_pixels += row_width * (area->y2 - area->y1 + 1);
    for (int y = (area->y1 + step - 1) / step * step; y <= area->y2; y += step)
    {
        const lv_color_t *row = colors + (y - area->y1) * row_width;
        uint8_t *output = capture.pixels + (y / step) * capture.side;
        for (int x = (area->x1 + step - 1) / step * step; x <= area->x2; x += step)
        {
            const lv_color_t color = row[x - area->x1];
            output[x / step] = ((LV_COLOR_GET_R(color) >> 2) << 5) |
                               ((LV_COLOR_GET_G(color) >> 3) << 2) |
                               (LV_COLOR_GET_B(color) >> 3);
        }
    }
}
