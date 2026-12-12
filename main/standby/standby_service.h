#pragma once

#include "device_state.h"
#include "display.h"
#include "ui_types.h"

#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>

class StandbyService {
public:
    static StandbyService& GetInstance();

    void Initialize(Display* display);
    void OnDeviceStateChanged(DeviceState state);
    void OnNetworkConnected();
    void OnNetworkDisconnected();
    void RefreshWeatherNow();
    void ExitAmbient();

    // 取最近一次成功获取的天气（供雷达问候拼句子用）。
    // 没取到过、天气功能关闭、或数据已超过 max_age_sec 都返回 false，调用方应当
    // 省略天气而不是用旧数据糊弄人。可在任意任务里调用。
    bool GetLatestWeather(UiWeatherInfo& out, int max_age_sec) const;

private:
    StandbyService() = default;
    ~StandbyService();
    StandbyService(const StandbyService&) = delete;
    StandbyService& operator=(const StandbyService&) = delete;

    void StartSntp();
    void StartWeatherTask();
    void Tick();
    void UpdateTime(bool force);
    void UpdateNightBrightness(bool ambient);
    void WeatherLoop();
    static void TimerCallback(void* arg);
    static void WeatherTaskEntry(void* arg);

    Display* display_ = nullptr;
    esp_timer_handle_t timer_ = nullptr;
    TaskHandle_t weather_task_ = nullptr;
    std::atomic<DeviceState> device_state_{kDeviceStateStarting};
    std::atomic<bool> network_connected_{false};
    std::atomic<bool> ambient_{false};
    std::atomic<int64_t> idle_since_us_{0};
    int last_clock_minute_ = -1;
    bool sntp_started_ = false;
    bool night_dimmed_ = false;
    uint8_t saved_brightness_ = 75;

    // 最近一次天气的副本。天气任务写、presence 任务读，必须加锁。
    mutable std::mutex weather_mutex_;
    UiWeatherInfo latest_weather_;
    int64_t latest_weather_us_ = 0;
};
