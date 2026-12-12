#pragma once

#include "display.h"

#include <esp_http_server.h>

#include <cstdint>

// Local validation endpoints for the rich UI.
//
//   GET  /snapshot.jpg  -> current framebuffer as JPEG
//   POST /touch         -> inject a synthetic touch gesture
//   GET  /state         -> JSON summary of the UI state
//
// The touch endpoint exists so a gesture can be exercised from the host: the
// GT911 is on an internal I2C bus that the host cannot reach, and driving the
// screen by hand makes every regression check manual. Injection feeds LVGL the
// same press/move/release sequence a finger produces, so it validates the real
// gesture path rather than a bypass.
//
// These endpoints are read/write only over the LAN and are compiled in only for
// the rich-UI build, matching the existing snapshot endpoint.
class SnapshotServer {
public:
    static SnapshotServer& GetInstance();

    bool Start(Display* display);

    // Latest touch point reported by the panel, used by /state.
    void SetLastTouch(int x, int y) {
        last_touch_x_ = x;
        last_touch_y_ = y;
        touch_count_++;
    }

private:
    SnapshotServer() = default;
    ~SnapshotServer();
    SnapshotServer(const SnapshotServer&) = delete;
    SnapshotServer& operator=(const SnapshotServer&) = delete;

    static esp_err_t SnapshotHandler(httpd_req_t* request);
    static esp_err_t TouchHandler(httpd_req_t* request);
    static esp_err_t StateHandler(httpd_req_t* request);
    static esp_err_t AdcHandler(httpd_req_t* request);
    static esp_err_t NotifyHandler(httpd_req_t* request);
    static esp_err_t PresenceHandler(httpd_req_t* request);
    static esp_err_t RadarHandler(httpd_req_t* request);

    Display* display_ = nullptr;
    httpd_handle_t server_ = nullptr;
    int last_touch_x_ = -1;
    int last_touch_y_ = -1;
    uint32_t touch_count_ = 0;
};
