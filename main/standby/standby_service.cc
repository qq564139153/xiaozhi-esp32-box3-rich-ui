#include "standby_service.h"

#include "ui_types.h"

// The header is only needed when weather is compiled in; including it
// unconditionally also pulled the weather Kconfig values into the no-weather
// build, which is what broke that configuration.
#if CONFIG_RICH_UI_WEATHER_ENABLE
#include "weather_client.h"
#endif

#include "board.h"

#include <esp_log.h>
#include <esp_sntp.h>
#include <esp_timer.h>

#include <cstdlib>
#include <ctime>

#define TAG "StandbyService"

#if CONFIG_RICH_UI_WEATHER_ENABLE
namespace {
constexpr uint32_t kWeatherRetryMs = 60 * 1000;
}
#endif

StandbyService& StandbyService::GetInstance() {
    static StandbyService instance;
    return instance;
}

StandbyService::~StandbyService() {
    if (timer_ != nullptr) {
        esp_timer_stop(timer_);
        esp_timer_delete(timer_);
    }
}

void StandbyService::Initialize(Display* display) {
    display_ = display;
    if (display_ == nullptr) {
        ESP_LOGW(TAG, "Display is unavailable");
        return;
    }

    setenv("TZ", CONFIG_RICH_UI_TIMEZONE, 1);
    tzset();

    if (timer_ == nullptr) {
        esp_timer_create_args_t timer_args = {
            .callback = TimerCallback,
            .arg = this,
            .dispatch_method = ESP_TIMER_TASK,
            .name = "standby_tick",
            .skip_unhandled_events = true,
        };
        ESP_ERROR_CHECK(esp_timer_create(&timer_args, &timer_));
        ESP_ERROR_CHECK(esp_timer_start_periodic(timer_, 1000000));
    }

    StartWeatherTask();
    UpdateTime(true);
}

void StandbyService::TimerCallback(void* arg) { static_cast<StandbyService*>(arg)->Tick(); }

void StandbyService::Tick() {
    UpdateTime(false);

    const DeviceState state = device_state_.load();
    if (state != kDeviceStateIdle) {
        ambient_.store(false);
        return;
    }

    const int64_t now = esp_timer_get_time();
    int64_t idle_since = idle_since_us_.load();
    if (idle_since == 0) {
        idle_since_us_.store(now);
        return;
    }

    const int64_t timeout_us = static_cast<int64_t>(CONFIG_RICH_UI_AMBIENT_TIMEOUT_SEC) * 1000000;
    if (!ambient_.load() && now - idle_since >= timeout_us) {
        ambient_.store(true);
        ESP_LOGI(TAG, "Entering ambient mode after %d seconds", CONFIG_RICH_UI_AMBIENT_TIMEOUT_SEC);
        display_->SetScene(UiScene::kStandbyAmbient);
        UpdateNightBrightness(true);
    }
}

void StandbyService::UpdateTime(bool force) {
    time_t now = time(nullptr);
    struct tm local = {};
    localtime_r(&now, &local);
    const bool valid = local.tm_year + 1900 >= 2025;

    UiTimeInfo info;
    info.valid = valid;
    if (valid) {
        info.year = local.tm_year + 1900;
        info.month = local.tm_mon + 1;
        info.day = local.tm_mday;
        info.weekday = local.tm_wday;
        info.hour = local.tm_hour;
        info.minute = local.tm_min;
        info.second = local.tm_sec;
    }

    const int minute = valid ? local.tm_hour * 60 + local.tm_min : -1;
    if (force || minute != last_clock_minute_) {
        last_clock_minute_ = minute;
        display_->SetTimeInfo(info);
    }
}

void StandbyService::OnDeviceStateChanged(DeviceState state) {
    device_state_.store(state);
    idle_since_us_.store(state == kDeviceStateIdle ? esp_timer_get_time() : 0);
    if (ambient_.exchange(false)) {
        UpdateNightBrightness(false);
    }
}

void StandbyService::OnNetworkConnected() {
    network_connected_.store(true);
    StartSntp();
    RefreshWeatherNow();
}

void StandbyService::OnNetworkDisconnected() { network_connected_.store(false); }

void StandbyService::ExitAmbient() {
    if (display_ == nullptr) {
        return;
    }
    ambient_.store(false);
    idle_since_us_.store(esp_timer_get_time());
    UpdateNightBrightness(false);
    if (device_state_.load() == kDeviceStateIdle) {
        display_->SetScene(UiScene::kStandbyActive);
    }
}

void StandbyService::UpdateNightBrightness(bool ambient) {
#if CONFIG_RICH_UI_NIGHT_DIM
    auto* backlight = Board::GetInstance().GetBacklight();
    if (backlight == nullptr) {
        return;
    }
    time_t now = time(nullptr);
    struct tm local = {};
    localtime_r(&now, &local);
    bool night = ambient && (local.tm_hour >= 22 || local.tm_hour < 7);
    if (night == night_dimmed_) {
        return;
    }
    if (night && backlight->brightness() > 0) {
        saved_brightness_ = backlight->brightness();
    }
    night_dimmed_ = night;
    backlight->SetBrightness(night ? 30 : saved_brightness_);
#else
    (void)ambient;
#endif
}

void StandbyService::StartSntp() {
    if (sntp_started_) {
        if (esp_sntp_enabled()) {
            esp_sntp_restart();
        } else {
            esp_sntp_init();
        }
        return;
    }

    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "ntp.aliyun.com");
    esp_sntp_setservername(1, "cn.pool.ntp.org");
    esp_sntp_setservername(2, "pool.ntp.org");
    esp_sntp_init();
    sntp_started_ = true;
    ESP_LOGI(TAG, "SNTP started with timezone %s", CONFIG_RICH_UI_TIMEZONE);
}

void StandbyService::StartWeatherTask() {
#if CONFIG_RICH_UI_WEATHER_ENABLE
    if (weather_task_ == nullptr) {
        xTaskCreate(WeatherTaskEntry, "rich_weather", 8192, this, 2, &weather_task_);
    }
#endif
}

void StandbyService::WeatherTaskEntry(void* arg) {
    static_cast<StandbyService*>(arg)->WeatherLoop();
    vTaskDelete(nullptr);
}

void StandbyService::WeatherLoop() {
#if CONFIG_RICH_UI_WEATHER_ENABLE
    WeatherClient client;
    for (;;) {
        uint32_t wait_ms = kWeatherRetryMs;
        if (network_connected_.load()) {
            UiWeatherInfo weather;
            if (client.Fetch(weather)) {
                {
                    // 留一份副本给雷达问候用，见 GetLatestWeather。
                    std::lock_guard<std::mutex> lock(weather_mutex_);
                    latest_weather_ = weather;
                    latest_weather_us_ = esp_timer_get_time();
                }
                display_->SetWeatherInfo(weather);
                wait_ms = static_cast<uint32_t>(CONFIG_RICH_UI_WEATHER_REFRESH_MIN) * 60 * 1000;
            } else {
                ESP_LOGW(TAG, "Weather failed; retrying in 60 seconds");
            }
        }
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait_ms));
    }
#else
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }
#endif
}

bool StandbyService::GetLatestWeather(UiWeatherInfo& out, int max_age_sec) const {
    std::lock_guard<std::mutex> lock(weather_mutex_);
    if (!latest_weather_.valid || latest_weather_us_ == 0) {
        return false;
    }
    const int64_t age_us = esp_timer_get_time() - latest_weather_us_;
    if (age_us > static_cast<int64_t>(max_age_sec) * 1000000) {
        return false;
    }
    out = latest_weather_;
    return true;
}

void StandbyService::RefreshWeatherNow() {
    if (weather_task_ != nullptr) {
        xTaskNotifyGive(weather_task_);
    }
}
