#pragma once

#include "device_state.h"
#include "display.h"

#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <cstdint>
#include <memory>

class StandbyService {
public:
    static StandbyService& GetInstance();

    void Initialize(Display* display);
    void OnDeviceStateChanged(DeviceState state);
    void OnNetworkConnected();
    void OnNetworkDisconnected();
    void RefreshWeatherNow();
    void ExitAmbient();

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
};
