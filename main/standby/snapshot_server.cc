#include "snapshot_server.h"

#include <esp_log.h>

#include <string>

#define TAG "SnapshotServer"

SnapshotServer& SnapshotServer::GetInstance() {
    static SnapshotServer instance;
    return instance;
}

SnapshotServer::~SnapshotServer() {
    if (server_ != nullptr) {
        httpd_stop(server_);
    }
}

bool SnapshotServer::Start(Display* display) {
    if (display == nullptr) {
        return false;
    }
    display_ = display;
    if (server_ != nullptr) {
        return true;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = CONFIG_RICH_UI_SNAPSHOT_PORT;
    config.stack_size = 8192;
    config.lru_purge_enable = true;
    if (httpd_start(&server_, &config) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start snapshot server on port %d", CONFIG_RICH_UI_SNAPSHOT_PORT);
        server_ = nullptr;
        return false;
    }

    httpd_uri_t snapshot_uri = {
        .uri = "/snapshot.jpg",
        .method = HTTP_GET,
        .handler = SnapshotHandler,
        .user_ctx = this,
    };
    if (httpd_register_uri_handler(server_, &snapshot_uri) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register snapshot endpoint");
        httpd_stop(server_);
        server_ = nullptr;
        return false;
    }

    ESP_LOGI(TAG, "Snapshot endpoint: http://<device-ip>:%d/snapshot.jpg",
             CONFIG_RICH_UI_SNAPSHOT_PORT);
    return true;
}

esp_err_t SnapshotServer::SnapshotHandler(httpd_req_t* request) {
    auto* server = static_cast<SnapshotServer*>(request->user_ctx);
    if (server == nullptr || server->display_ == nullptr) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Display unavailable");
    }

    std::string jpeg;
    if (!server->display_->SnapshotToJpeg(jpeg, 88) || jpeg.empty()) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Snapshot failed");
    }

    httpd_resp_set_type(request, "image/jpeg");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, jpeg.data(), jpeg.size());
}
