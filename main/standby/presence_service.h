#pragma once

#include "presence_sensor.h"

#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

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

    // 调试：强制当作「有人」一次，立刻触发亮屏与问候。用于实机验证语音链路。
    void TriggerGreeting();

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

    // 在一次性后台任务里播放片段，避免 PlaySound 卡住主任务（见 .cc 里的说明）。
    void PlayClipAsync(std::string_view clip, int index);
    static void PlayTaskEntry(void* arg);

    PresenceSensor* sensor_ = nullptr;
    TaskHandle_t task_ = nullptr;
    std::atomic<bool> running_{false};

    // 当前的「有人」判定（已去抖）。默认 false：开机时没人，屏幕该亮着等。
    std::atomic<bool> present_{false};
    std::atomic<bool> screen_off_{false};
    std::atomic<bool> greeting_pending_{false};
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
