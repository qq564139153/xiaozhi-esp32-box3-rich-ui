#pragma once

#include "display.h"

#include <esp_http_server.h>

class SnapshotServer {
public:
    static SnapshotServer& GetInstance();

    bool Start(Display* display);

private:
    SnapshotServer() = default;
    ~SnapshotServer();
    SnapshotServer(const SnapshotServer&) = delete;
    SnapshotServer& operator=(const SnapshotServer&) = delete;

    static esp_err_t SnapshotHandler(httpd_req_t* request);

    Display* display_ = nullptr;
    httpd_handle_t server_ = nullptr;
};
