#include "snapshot_server.h"

#include "application.h"
#include "assets/lang_config.h"
#include "board.h"
#if CONFIG_RICH_UI_PRESENCE_ENABLE
#include "presence_sensor.h"
#include "presence_service.h"
#endif

#include <cJSON.h>
#include <esp_log.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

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
    // Gesture injection holds the connection while the sequence plays out, so
    // allow a longer receive/send timeout than the default.
    config.recv_wait_timeout = 10;
    config.send_wait_timeout = 10;
    if (httpd_start(&server_, &config) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start snapshot server on port %d", CONFIG_RICH_UI_SNAPSHOT_PORT);
        server_ = nullptr;
        return false;
    }

    const httpd_uri_t handlers[] = {
        {.uri = "/snapshot.jpg", .method = HTTP_GET, .handler = SnapshotHandler, .user_ctx = this},
        {.uri = "/touch", .method = HTTP_POST, .handler = TouchHandler, .user_ctx = this},
        {.uri = "/state", .method = HTTP_GET, .handler = StateHandler, .user_ctx = this},
        {.uri = "/adc", .method = HTTP_GET, .handler = AdcHandler, .user_ctx = this},
        {.uri = "/notify", .method = HTTP_GET, .handler = NotifyHandler, .user_ctx = this},
        {.uri = "/presence", .method = HTTP_GET, .handler = PresenceHandler, .user_ctx = this},
        {.uri = "/radar", .method = HTTP_GET, .handler = RadarHandler, .user_ctx = this},
    };
    for (const auto& handler : handlers) {
        if (httpd_register_uri_handler(server_, &handler) != ESP_OK) {
            ESP_LOGE(TAG, "Failed to register endpoint %s", handler.uri);
            httpd_stop(server_);
            server_ = nullptr;
            return false;
        }
    }

    ESP_LOGI(TAG, "Validation endpoints on port %d: /snapshot.jpg /touch /state",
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

esp_err_t SnapshotServer::StateHandler(httpd_req_t* request) {
    auto* server = static_cast<SnapshotServer*>(request->user_ctx);
    if (server == nullptr || server->display_ == nullptr) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Display unavailable");
    }

    std::string state = server->display_->DescribeUiState();
    if (state.empty()) {
        state = "{\"error\":\"state unavailable\"}";
    }
    httpd_resp_set_type(request, "application/json");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, state.c_str(), state.size());
}

esp_err_t SnapshotServer::AdcHandler(httpd_req_t* request) {
    // Reports raw ADC millivolts from candidate battery-divider pins. Used to
    // identify the divider by comparing readings with the battery in and out.
    const std::string probe = Board::GetInstance().ProbeAdcPins();
    char response[192];
    snprintf(response, sizeof(response), "{\"adc\":\"%s\"}",
             probe.empty() ? "unsupported" : probe.c_str());
    httpd_resp_set_type(request, "application/json");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_sendstr(request, response);
}

esp_err_t SnapshotServer::NotifyHandler(httpd_req_t* request) {
    // Plays an audible prompt so the device can call a person back to the bench.
    //
    // Why: some checks need a human -- swapping a battery, confirming a cable,
    // looking at the screen. When the operator has stepped away, a serial log is
    // useless. This endpoint turns "I need you" into sound.
    //
    //   /notify            -> one chime (gentle attention)
    //   /notify?repeat=3   -> three chimes (urgent)
    //   /notify?repeat=0   -> silent, just returns ok (used to test the endpoint)
    //
    // The chime is the device's own popup sound, so no extra asset is needed and
    // it works whether or not the assets partition is present.
    char query[64] = {0};
    int repeat = 1;
    // `welcome` is a spoken prompt and is markedly louder and more attention
    // grabbing than the short popup/exclamation tones. It is the default for
    // "come back to the bench"; the short tones remain available for quieter use.
    char sound_name[16] = "welcome";
    if (httpd_req_get_url_query_str(request, query, sizeof(query)) == ESP_OK) {
        char value[16] = {0};
        if (httpd_query_key_value(query, "repeat", value, sizeof(value)) == ESP_OK) {
            repeat = atoi(value);
        }
        if (httpd_query_key_value(query, "sound", value, sizeof(value)) == ESP_OK) {
            snprintf(sound_name, sizeof(sound_name), "%s", value);
        }
    }
    repeat = std::clamp(repeat, 0, 10);

    if (repeat > 0) {
        const std::string_view* sound = &Lang::Sounds::OGG_WELCOME;
        if (strcmp(sound_name, "exclamation") == 0) {
            sound = &Lang::Sounds::OGG_EXCLAMATION;
        } else if (strcmp(sound_name, "popup") == 0) {
            sound = &Lang::Sounds::OGG_POPUP;
        }
        const std::string_view selected = *sound;

        ESP_LOGI(TAG, "Notify: scheduling %d chime(s), sound=%s", repeat, sound_name);
        Application::GetInstance().Schedule([repeat, selected]() {
            auto& app = Application::GetInstance();
            for (int i = 0; i < repeat; ++i) {
                ESP_LOGI(TAG, "Notify: playing chime %d/%d", i + 1, repeat);
                app.PlaySound(selected);
                vTaskDelay(pdMS_TO_TICKS(1200));
            }
        });
    }

    char response[96];
    snprintf(response, sizeof(response), "{\"ok\":true,\"chimes\":%d}", repeat);
    httpd_resp_set_type(request, "application/json");
    return httpd_resp_sendstr(request, response);
}

esp_err_t SnapshotServer::PresenceHandler(httpd_req_t* request) {
#if CONFIG_RICH_UI_PRESENCE_ENABLE
    // 报告「有人/无人」判定与统计。?greet=1 会立刻强制一次问候，用来在雷达
    // 协议未确认时也能实机验证「亮屏 + 出声 + 出字幕」整条链路。
    //
    // 问候是按时间/天气拼的，等真实时段太慢，所以 greet=1 时可以附带伪造项：
    //   hour=0..23  weekday=0..6（0=周日）  wx=1..8（UiWeatherKind：1 晴 2 少云 3 阴
    //   4 雾 5 毛毛雨 6 雨 7 雪 8 雷雨）  wx=0 表示模拟没有天气数据
    //   temp=<摄氏度>  pop=<降水概率 0..100>
    //
    // 另有两个验证「雷达聊天开关」的入口：
    //   chat=0|1   等同于在快捷面板里点开关（写入 NVS，重启后保持）
    //   arrive=1   模拟「离开够久后重新出现」，走真实路径，会被开关和冷却拦住
    char query[128] = {0};
    if (httpd_req_get_url_query_str(request, query, sizeof(query)) == ESP_OK) {
        char value[16] = {0};
        if (httpd_query_key_value(query, "chat", value, sizeof(value)) == ESP_OK) {
            PresenceService::GetInstance().SetGreetingEnabled(strcmp(value, "1") == 0);
        }
        if (httpd_query_key_value(query, "arrive", value, sizeof(value)) == ESP_OK &&
            strcmp(value, "1") == 0) {
            PresenceService::GetInstance().SimulateArrival();
        }
        if (httpd_query_key_value(query, "greet", value, sizeof(value)) == ESP_OK &&
            strcmp(value, "1") == 0) {
            PresenceDebugOverride override_context;
            bool has_override = false;
            if (httpd_query_key_value(query, "hour", value, sizeof(value)) == ESP_OK) {
                override_context.hour = atoi(value);
                has_override = true;
            }
            if (httpd_query_key_value(query, "weekday", value, sizeof(value)) == ESP_OK) {
                override_context.weekday = atoi(value);
                has_override = true;
            }
            if (httpd_query_key_value(query, "wx", value, sizeof(value)) == ESP_OK) {
                const int kind = atoi(value);
                override_context.no_weather = kind == 0;
                override_context.kind = kind;
                has_override = true;
            }
            if (httpd_query_key_value(query, "temp", value, sizeof(value)) == ESP_OK) {
                override_context.has_temperature = true;
                override_context.temperature = static_cast<float>(atof(value));
                has_override = true;
            }
            if (httpd_query_key_value(query, "pop", value, sizeof(value)) == ESP_OK) {
                override_context.precipitation_probability = atoi(value);
                has_override = true;
            }
            PresenceService::GetInstance().TriggerGreeting(has_override ? &override_context
                                                                         : nullptr);
        }
    }
    const std::string state = PresenceService::GetInstance().DescribeState();
    httpd_resp_set_type(request, "application/json");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, state.c_str(), state.size());
#else
    httpd_resp_set_type(request, "application/json");
    return httpd_resp_sendstr(request, "{\"error\":\"presence disabled\"}");
#endif
}

esp_err_t SnapshotServer::RadarHandler(httpd_req_t* request) {
#if CONFIG_RICH_UI_PRESENCE_ENABLE
    // 读原始寄存器：?reg=<十进制>&count=<十进制>。确认雷达型号时用来观察哪些
    // 寄存器会随人在不在而变化。
    auto* sensor = Board::GetInstance().GetPresenceSensor();
    if (sensor == nullptr) {
        httpd_resp_set_type(request, "application/json");
        return httpd_resp_sendstr(request, "{\"error\":\"no radar\"}");
    }

    int reg = 0;
    int count = 16;
    char query[64] = {0};
    if (httpd_req_get_url_query_str(request, query, sizeof(query)) == ESP_OK) {
        char value[16] = {0};
        if (httpd_query_key_value(query, "reg", value, sizeof(value)) == ESP_OK) {
            reg = atoi(value);
        }
        if (httpd_query_key_value(query, "count", value, sizeof(value)) == ESP_OK) {
            count = atoi(value);
        }
    }
    reg = std::clamp(reg, 0, 255);
    count = std::clamp(count, 1, 64);

    std::vector<uint8_t> buffer(static_cast<size_t>(count), 0);
    const bool ok = sensor->DumpRegisters(static_cast<uint8_t>(reg),
                                          static_cast<uint8_t>(count), buffer.data());

    std::string out = "{\"reg\":";
    out += std::to_string(reg);
    out += ",\"count\":";
    out += std::to_string(count);
    out += ",\"ok\":";
    out += ok ? "true" : "false";
    out += ",\"data\":\"";
    char hex[4];
    for (uint8_t byte : buffer) {
        snprintf(hex, sizeof(hex), "%02X", byte);
        out += hex;
    }
    out += "\"}";
    httpd_resp_set_type(request, "application/json");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, out.c_str(), out.size());
#else
    httpd_resp_set_type(request, "application/json");
    return httpd_resp_sendstr(request, "{\"error\":\"presence disabled\"}");
#endif
}

esp_err_t SnapshotServer::TouchHandler(httpd_req_t* request) {
    auto* server = static_cast<SnapshotServer*>(request->user_ctx);
    if (server == nullptr || server->display_ == nullptr) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Display unavailable");
    }

    // Body: {"action":"swipe-down","points":[[x,y],...],"hold_ms":60}
    // The points array is authoritative; "action" is informational so the host
    // can name what it sent without the firmware needing to know the gestures.
    const size_t max_body = 4096;
    if (request->content_len <= 0 || request->content_len > static_cast<int>(max_body)) {
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Bad content length");
    }

    std::string body(request->content_len, '\0');
    size_t received = 0;
    while (received < body.size()) {
        const int ret = httpd_req_recv(request, body.data() + received, body.size() - received);
        if (ret <= 0) {
            if (ret == HTTPD_SOCK_ERR_TIMEOUT) {
                continue;
            }
            return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Receive failed");
        }
        received += static_cast<size_t>(ret);
    }

    cJSON* root = cJSON_Parse(body.c_str());
    if (root == nullptr) {
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Invalid JSON");
    }

    std::vector<UiTouchPoint> points;
    const cJSON* json_points = cJSON_GetObjectItemCaseSensitive(root, "points");
    if (cJSON_IsArray(json_points)) {
        const cJSON* item = nullptr;
        cJSON_ArrayForEach(item, json_points) {
            if (!cJSON_IsArray(item)) {
                continue;
            }
            const cJSON* jx = cJSON_GetArrayItem(item, 0);
            const cJSON* jy = cJSON_GetArrayItem(item, 1);
            if (cJSON_IsNumber(jx) && cJSON_IsNumber(jy)) {
                UiTouchPoint point;
                point.x = jx->valueint;
                point.y = jy->valueint;
                points.push_back(point);
            }
        }
    }

    int hold_ms = 60;
    const cJSON* json_hold = cJSON_GetObjectItemCaseSensitive(root, "hold_ms");
    if (cJSON_IsNumber(json_hold)) {
        hold_ms = json_hold->valueint;
    }
    int delay_ms = 20;
    const cJSON* json_delay = cJSON_GetObjectItemCaseSensitive(root, "delay_ms");
    if (cJSON_IsNumber(json_delay)) {
        delay_ms = json_delay->valueint;
    }
    const cJSON* json_action = cJSON_GetObjectItemCaseSensitive(root, "action");
    // Copy into a fixed buffer before deleting the JSON tree: the pointer would
    // otherwise dangle and the response echoed truncated garbage.
    char action[24] = "custom";
    if (cJSON_IsString(json_action) && json_action->valuestring != nullptr) {
        snprintf(action, sizeof(action), "%s", json_action->valuestring);
    }

    cJSON_Delete(root);

    if (points.empty()) {
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "No points");
    }
    if (points.size() > 64) {
        points.resize(64);
    }

    const bool ok = server->display_->InjectTouchGesture(points, delay_ms, hold_ms);
    if (!points.empty()) {
        server->SetLastTouch(points.back().x, points.back().y);
    }

    char response[192];
    snprintf(response, sizeof(response),
             "{\"ok\":%s,\"action\":\"%s\",\"points\":%u,\"count\":%u,\"free_heap\":%u}",
             ok ? "true" : "false", action, static_cast<unsigned>(points.size()),
             static_cast<unsigned>(server->touch_count_),
             static_cast<unsigned>(esp_get_free_heap_size()));
    httpd_resp_set_type(request, "application/json");
    return httpd_resp_sendstr(request, response);
}
