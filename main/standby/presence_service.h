#pragma once

#include "presence_content.h"
#include "presence_sensor.h"

#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// 调试用的上下文覆盖项，字段为默认值表示「不覆盖」。
struct PresenceDebugOverride {
    int hour = -1;     // 0–23
    int weekday = -1;  // 0 = 周日
    // 天气：kind 取 UiWeatherKind 的数值（1=晴 … 8=雷雨）；no_weather 表示模拟「没有天气数据」。
    int kind = -1;
    bool no_weather = false;
    bool has_temperature = false;
    float temperature = 0;
    int precipitation_probability = -1;
};

// 「有人 / 无人」驱动的亮屏、熄屏与问候。
//
// 职责边界
// --------
//   * 本类是唯一知道「多久算没人」「没人后多久黑屏」「有人时说什么」的地方；
//   * 屏幕场景仍由 StandbyService 管理，本类只负责**背光**（亮/黑）；
//   * 雷达驱动只负责读状态，判定与去抖都在这里。
//
// 三条关键约束（都是从已有代码/实测里得出的，不是拍脑袋）
// ------------------------------------------------------
//  1. 设备状态不是 idle 时不黑屏。正在对话时黑屏会把字幕直接掐掉，
//     所以「无人」只在 idle 状态下才触发熄屏。
//  2. 读雷达失败不等于人走了。一次 I2C 失败后保留上一次的判定，
//     否则总线抖动会让屏幕反复闪烁。
//  3. 没有雷达时必须优雅降级：退回到空闲超时，行为与改动前一致。
//
// 为什么是独立任务而不是 esp_timer
// --------------------------------
// 雷达存在电平是 GPIO 读取，本身很快；但 /radar 诊断与未来的 I2C 配置都可能
// 阻塞，放进 esp_timer 回调会占住定时器任务，影响其它定时器（含背光渐变）。
// 因此仍用独立任务轮询。
class PresenceService {
public:
    static PresenceService& GetInstance();

    // sensor 可以为空（没有底座/没有雷达）。在主任务里调用一次即可。
    void Initialize(PresenceSensor* sensor);

    // 设备状态变化时由 Application 转交，用于实现「非 idle 不熄屏」。
    void OnDeviceStateChanged(int state);

    // 供 /presence 端点读取当前判定与统计。
    std::string DescribeState() const;

    // 「雷达触发的主动问候」总开关，持久化在 NVS（命名空间 presence，键 greet_on）。
    // 只管问候（说话 + 字幕）：关掉后有人仍然亮屏、无人仍然熄屏。
    // 默认开启。首次调用时才读 NVS，所以在 Initialize 之前（例如界面构建时）调用也是安全的。
    bool GreetingEnabled() const;
    // 立即生效并写入 NVS。可在任意任务调用；写 NVS 可能阻塞，不要在 LVGL 回调里同步调用，
    // 调用方应通过 Application::Schedule 转到主任务。
    void SetGreetingEnabled(bool enabled);

    // 调试：模拟「离开够久后重新出现」走一遍真实路径（含开关与冷却），
    // 与 TriggerGreeting 不同，它**会**被开关和冷却拦住，用来验证开关确实生效。
    void SimulateArrival();

    // 调试：强制当作「有人」一次，立刻触发亮屏与问候。用于实机验证语音链路。
    // override 可以伪造时间/天气，用来不等到真实时段就验证各种组合；
    // 为空则用真实的当前时间与天气。
    void TriggerGreeting(const PresenceDebugOverride* override_context = nullptr);

private:
    PresenceService() = default;
    ~PresenceService();
    PresenceService(const PresenceService&) = delete;
    PresenceService& operator=(const PresenceService&) = delete;

    void Loop();
    static void TaskEntry(void* arg);

    // 把判定变成动作：亮屏/熄屏/问候。必须在主任务里执行。
    // arrival：是否为「离开够久后重新出现」。只有到来才问候，亮屏不受影响。
    void ApplyPresence(bool present, bool arrival);
    void WakeScreen();
    void SleepScreen();
    void SpeakGreeting();

    // 读当前时间、天气、城市，组成拼句子用的上下文。override 非空时覆盖对应字段。
    PresenceContext BuildContext(const PresenceDebugOverride* override_context) const;

    // 拼一句话，显示字幕并开始播放。必须在主任务里调用。
    void SpeakUtterance(const PresenceContext& context);

    // 在一次性后台任务里按顺序播放若干片段，避免 PlaySound 卡住主任务
    // （见 .cc 里的说明）。
    void PlayClipsAsync(std::vector<std::string_view> clips);
    static void PlayTaskEntry(void* arg);

    PresenceSensor* sensor_ = nullptr;
    TaskHandle_t task_ = nullptr;
    std::atomic<bool> running_{false};

    // 当前的「有人」判定（已去抖）。默认 false：开机时没人，屏幕该亮着等。
    std::atomic<bool> present_{false};
    std::atomic<bool> screen_off_{false};
    std::atomic<bool> greeting_pending_{false};
    // 问候开关。默认 true；首次读取时从 NVS 载入（见 GreetingEnabled）。
    mutable std::atomic<bool> greeting_enabled_{true};
    mutable std::atomic<bool> greeting_setting_loaded_{false};

    // 后台播放任务是否仍在推包。
    std::atomic<bool> playing_{false};

    // 最近一次看到人的时间（微秒），用于「无人持续多久」的判定。
    std::atomic<int64_t> last_seen_us_{0};

    // 熄屏前保存的亮度。有人时原样恢复，而不是恢复到某个默认值。
    uint8_t saved_brightness_ = 0;

    // 统计：实机验证时用来确认「雷达到底有没有读到过东西」。
    std::atomic<uint32_t> read_ok_count_{0};
    std::atomic<uint32_t> read_fail_count_{0};
    std::atomic<uint32_t> greeting_count_{0};
    std::atomic<uint32_t> screen_off_count_{0};
    std::atomic<uint32_t> screen_on_count_{0};

    // 是否处于 idle。初始为 true，避免开机阶段被当成「正在对话」。
    std::atomic<bool> idle_{true};
};
