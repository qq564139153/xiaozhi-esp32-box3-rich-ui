#include "presence_service.h"

#include "application.h"
#include "assets/lang_config.h"
#include "board.h"
#include "device_state.h"
#include "display.h"
#include "presence_clips.h"
#include "presence_content.h"

#include <esp_log.h>
#include <esp_random.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>

#define TAG "Presence"

namespace {

// 轮询周期。毫米波雷达的「有人」信号本身有几百毫秒到数秒的迟滞，不需要高频
// 轮询；200 ms 既能让「有人立刻亮屏」的体感延迟远低于 1 s，又把 I2C 占用
// 压到可以忽略。
constexpr uint32_t kPollIntervalMs = 200;

// 「有人」判定去抖：连续 N 次读到有人才算有人。默认 1（不去抖），
// 因为 AT581x 输出脚自带 trigger_keep 保持时间，迟滞已经足够；按实机观察再调。
constexpr int kPresentDebounce = 1;

// 「新到来」的最小离开时长：人离开超过这么久再被检测到，才算新到来，
// 才会触发问候。AT581x 对静坐时的微动作输出会时断时续，present_ 会在
// 有人/无人之间来回翻转；如果每次翻转都问候，只靠 180 s 冷却兜底会很吵。
// 亮屏则不受此限制：任何时候看到人都应该亮屏。
constexpr int64_t kArrivalGapUs = 30LL * 1000 * 1000;

// 「无人」判定去抖：连续 N 次读到无人才算无人。这个值必须比有人侧更保守，
// 因为误判成「无人」会直接黑屏，而误判成「有人」只是多亮一会儿屏。
constexpr int kAbsentDebounce = 3;

// 无人持续多久后熄屏。默认 60 s，与现有环境模式超时一致，便于对照。
#ifndef CONFIG_RICH_UI_PRESENCE_SCREEN_OFF_SEC
#define CONFIG_RICH_UI_PRESENCE_SCREEN_OFF_SEC 60
#endif

// 两次问候之间的最短间隔。防止人在雷达边缘反复进出时把同一句话念个不停。
#ifndef CONFIG_RICH_UI_PRESENCE_GREET_COOLDOWN_SEC
#define CONFIG_RICH_UI_PRESENCE_GREET_COOLDOWN_SEC 180
#endif

// 设备端片段表：与 presence_content.cc 的顺序一一对应，由生成脚本保证。
// 用 const 数组而不是 constexpr：片段首尾地址来自链接器符号，不是编译期常量，
// constexpr 在这里无法成立。
const std::array<std::string_view, 20> kClipTable = {
    presence::kClip0,  presence::kClip1,  presence::kClip2,  presence::kClip3,
    presence::kClip4,  presence::kClip5,  presence::kClip6,  presence::kClip7,
    presence::kClip8,  presence::kClip9,  presence::kClip10, presence::kClip11,
    presence::kClip12, presence::kClip13, presence::kClip14, presence::kClip15,
    presence::kClip16, presence::kClip17, presence::kClip18, presence::kClip19,
};

}  // namespace

PresenceService& PresenceService::GetInstance() {
    static PresenceService instance;
    return instance;
}

PresenceService::~PresenceService() {
    running_.store(false);
    if (task_ != nullptr) {
        vTaskDelete(task_);
        task_ = nullptr;
    }
}

void PresenceService::Initialize(PresenceSensor* sensor) {
    sensor_ = sensor;
    if (task_ != nullptr) {
        return;
    }
    running_.store(true);
    // 独立任务：雷达读取走 I2C，可能阻塞，不能占住 esp_timer 任务。
    if (xTaskCreate(TaskEntry, "presence", 4096, this, 3, &task_) != pdPASS) {
        ESP_LOGE(TAG, "Failed to create presence task");
        task_ = nullptr;
        running_.store(false);
        return;
    }
    ESP_LOGI(TAG, "Presence service started (radar=%s)",
             sensor_ != nullptr && sensor_->IsAvailable() ? "detected" : "unavailable");
}

void PresenceService::TaskEntry(void* arg) {
    static_cast<PresenceService*>(arg)->Loop();
    vTaskDelete(nullptr);
}

void PresenceService::OnDeviceStateChanged(int state) {
    // 只有 idle 状态才允许熄屏：正在对话时黑屏会把字幕掐掉。
    idle_.store(state == kDeviceStateIdle);
    if (state != kDeviceStateIdle && screen_off_.load()) {
        // 有人打断了无人状态（例如通过触摸唤醒了对话），立刻亮屏。
        Application::GetInstance().Schedule([this]() { WakeScreen(); });
    }
}

void PresenceService::Loop() {
    int present_streak = 0;
    int absent_streak = 0;
    bool raw_present = false;
    uint16_t distance_cm = 0;
    int64_t first_read_us = 0;

    while (running_.load()) {
        bool read_ok = false;
        if (sensor_ != nullptr && sensor_->IsAvailable()) {
            read_ok = sensor_->Read(raw_present, distance_cm);
            if (read_ok) {
                read_ok_count_.fetch_add(1);
            } else {
                read_fail_count_.fetch_add(1);
            }
        }

        if (read_ok) {
            // 记下第一次读到有效数据的时刻，作为「无人计时」的起点。否则开机时
            // 前面本来就没人，last_seen_us_ 一直是 0，屏幕永远不会熄。
            if (first_read_us == 0) {
                first_read_us = esp_timer_get_time();
            }

            // 读失败时既不加也不减 streak：保留上一次的判定，避免总线抖动
            // 把人误判成离开而黑屏。
            if (raw_present) {
                present_streak++;
                absent_streak = 0;
            } else {
                absent_streak++;
                present_streak = 0;
            }

            const bool was_present = present_.load();
            if (!was_present && present_streak >= kPresentDebounce) {
                // 必须在更新 last_seen_us_ 之前算离开了多久。
                const int64_t now_us = esp_timer_get_time();
                const int64_t previous_seen = last_seen_us_.load();
                const bool arrival = previous_seen == 0 || now_us - previous_seen >= kArrivalGapUs;
                present_.store(true);
                last_seen_us_.store(now_us);
                ESP_LOGI(TAG, "Presence detected (distance=%u cm, arrival=%d, stack_free=%u B)",
                         distance_cm, arrival ? 1 : 0,
                         static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
                Application::GetInstance().Schedule(
                    [this, arrival]() { ApplyPresence(true, arrival); });
            } else if (was_present && absent_streak >= kAbsentDebounce) {
                present_.store(false);
                ESP_LOGI(TAG, "Presence lost (stack_free=%u B)",
                         static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
                Application::GetInstance().Schedule([this]() { ApplyPresence(false, false); });
            } else if (raw_present && was_present) {
                last_seen_us_.store(esp_timer_get_time());
            }
        }

        // 无人持续足够久才熄屏。判定用「最后一次看到人的时间」，而不是
        // 轮询次数，这样轮询被延迟时行为仍然一致。
        if (!present_.load() && idle_.load() && !screen_off_.load()) {
            // 从未看到过人时，从第一次有效读数开始计时；雷达一直读不到
            // （first_read_us 也为 0）时仍然不熄屏，保持降级行为不变。
            const int64_t seen = last_seen_us_.load();
            const int64_t last_seen = seen != 0 ? seen : first_read_us;
            if (last_seen != 0) {
                const int64_t elapsed_us = esp_timer_get_time() - last_seen;
                const int64_t timeout_us =
                    static_cast<int64_t>(CONFIG_RICH_UI_PRESENCE_SCREEN_OFF_SEC) * 1000000;
                if (elapsed_us >= timeout_us) {
                    Application::GetInstance().Schedule([this]() { SleepScreen(); });
                }
            }
        }

        vTaskDelay(pdMS_TO_TICKS(kPollIntervalMs));
    }
}

void PresenceService::ApplyPresence(bool present, bool arrival) {
    // 状态栏小人图标跟随雷达判定：有人显示，无人隐藏。熄屏期间也同步更新，
    // 这样亮屏的瞬间图标就是正确的，不会先显示旧状态。
    if (auto* display = Board::GetInstance().GetDisplay()) {
        display->SetPresenceDetected(present);
    }
    if (present) {
        WakeScreen();
        // 只有「离开够久后回来」才问候，见 kArrivalGapUs。
        if (arrival) {
            SpeakGreeting();
        }
    }
}

void PresenceService::WakeScreen() {
    if (!screen_off_.exchange(false)) {
        // 本来就是亮的：不要动背光，否则会把用户刚调的亮度冲掉。
        return;
    }
    auto* backlight = Board::GetInstance().GetBacklight();
    if (backlight == nullptr) {
        return;
    }
    // 恢复熄屏前保存的亮度，而不是某个默认值：用户调过的亮度必须原样回来。
    const uint8_t restore = saved_brightness_ > 0 ? saved_brightness_ : 75;
    backlight->SetBrightness(restore, /*permanent=*/false);
    screen_on_count_.fetch_add(1);
    ESP_LOGI(TAG, "Screen on (brightness restored to %u)", restore);
}

void PresenceService::SleepScreen() {
    if (!idle_.load()) {
        // 正在对话：绝不黑屏。
        return;
    }
    if (screen_off_.exchange(true)) {
        return;
    }
    auto* backlight = Board::GetInstance().GetBacklight();
    if (backlight == nullptr) {
        screen_off_.store(false);
        return;
    }
    // 必须在压暗之前读当前亮度：读晚了读到的就是已经压暗的值（踩过的坑）。
    const uint8_t current = backlight->brightness();
    if (current > 0) {
        saved_brightness_ = current;
    }
    backlight->SetBrightness(0, /*permanent=*/false);
    screen_off_count_.fetch_add(1);
    ESP_LOGI(TAG, "Screen off after %d s without presence (saved brightness=%u)",
             CONFIG_RICH_UI_PRESENCE_SCREEN_OFF_SEC, saved_brightness_);
}

void PresenceService::SpeakGreeting() {
    auto& app = Application::GetInstance();
    // 只在 idle 且没有正在播放时说话：问候不能打断对话，也不能和通知抢音频。
    if (app.GetDeviceState() != kDeviceStateIdle) {
        return;
    }
    // 上一条还在播就不再问候，且不消耗冷却时间。
    if (playing_.load()) {
        return;
    }

    static int64_t last_greeting_us = 0;
    const int64_t now = esp_timer_get_time();
    const int64_t cooldown_us =
        static_cast<int64_t>(CONFIG_RICH_UI_PRESENCE_GREET_COOLDOWN_SEC) * 1000000;
    if (last_greeting_us != 0 && now - last_greeting_us < cooldown_us) {
        return;
    }
    last_greeting_us = now;

    const auto& lines = PresenceLines();
    if (lines.empty() || lines.size() != kClipTable.size()) {
        ESP_LOGW(TAG, "Line/clip mismatch (%u lines, %u clips)", static_cast<unsigned>(lines.size()),
                 static_cast<unsigned>(kClipTable.size()));
        return;
    }

    // 按分类轮流：每次换到下一个分类，再在该分类内随机挑一条。
    // 这样既保证五个类别都会被讲到，又不会连续两次念同一类。
    static int last_category = -1;
    static int last_index = -1;
    const int category_count = PresenceCategoryCount();
    const int next_category = (last_category + 1) % category_count;

    std::vector<int> candidates;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (static_cast<int>(lines[i].category) == next_category) {
            candidates.push_back(static_cast<int>(i));
        }
    }
    if (candidates.empty()) {
        return;
    }
    // 分类里只有一条时不重复挑同一条（无解时直接用）。
    if (candidates.size() > 1) {
        candidates.erase(std::remove(candidates.begin(), candidates.end(), last_index),
                         candidates.end());
    }
    const int index = candidates[esp_random() % candidates.size()];
    last_category = next_category;
    last_index = index;

    const PresenceLine& line = lines[index];
    greeting_count_.fetch_add(1);
    ESP_LOGI(TAG, "Greeting [%s]: %s", PresenceCategoryName(line.category), line.text);

    // 字幕必须走 ShowNotification 而不是 SetChatMessage：assistant 气泡只在
    // listening/thinking/speaking 场景里显示，而问候发生在 idle（待机）场景，
    // 用 SetChatMessage 会让屏幕上一个字都不出现。
    //
    // 时长按片段实际长度给：ShowNotification 会把时长钳到 1–8 s，而最长的
    // 片段有 10.2 s，所以这里统一给 8 s 的上限，字幕会比语音先消失。
    // 这是有意的取舍：宁可字幕早退，也不要一条横幅长期盖住整个 UI。
    // 用 ShowRadarNotification：横幅底部会带雷达图标，标明这句话由雷达触发。
    Board::GetInstance().GetDisplay()->ShowRadarNotification(line.text, 8000);
    PlayClipAsync(kClipTable[index], index);
}

namespace {
// 后台播放任务的参数。堆上分配，由任务自己释放。
struct PlayArgs {
    std::string_view clip;
    int index;
    std::atomic<bool>* playing;
};
}  // namespace

void PresenceService::PlayClipAsync(std::string_view clip, int index) {
    auto* args = new PlayArgs{clip, index, &playing_};
    // 一次只放一条：上一条还没放完就不再起新的，避免多个任务同时往解码队列推包，
    // 把两段语音交错成一段。
    if (playing_.exchange(true)) {
        delete args;
        ESP_LOGW(TAG, "Previous greeting is still playing; skipping clip %d", index);
        return;
    }
    // 为什么不直接在主任务里 PlaySound：AudioService::PlaySound 往解码队列推包时
    // 是 wait=true，而队列只有 20 个包（60 ms 一帧，约 1.2 s）。实测在主任务里调用
    // 会被卡住 3～9 s（接近整段语音时长），期间状态机、按键、UI 调度和协议消息
    // 都得不到处理，违反「不阻塞主事件循环」。NotifyPlayer 也是在工作线程里往
    // 同一个队列推包，这个模式已有先例。
    if (xTaskCreate(PlayTaskEntry, "presence_play", 4096, args, 2, nullptr) != pdPASS) {
        ESP_LOGE(TAG, "Failed to create greeting playback task");
        playing_.store(false);
        delete args;
    }
}

void PresenceService::PlayTaskEntry(void* arg) {
    auto* args = static_cast<PlayArgs*>(arg);
    const int64_t start_us = esp_timer_get_time();
    Application::GetInstance().PlaySound(args->clip);
    ESP_LOGI(TAG, "Greeting clip %d pushed in %lld ms (stack_free=%u B)", args->index,
             static_cast<long long>((esp_timer_get_time() - start_us) / 1000),
             static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
    args->playing->store(false);
    delete args;
    vTaskDelete(nullptr);
}

void PresenceService::TriggerGreeting() {
    Application::GetInstance().Schedule([this]() {
        WakeScreen();
        // 调试触发不走去抖与冷却，否则实机验证时第二次调用会被静默吞掉。
        const auto& lines = PresenceLines();
        if (lines.empty() || lines.size() != kClipTable.size()) {
            return;
        }
        const int index = static_cast<int>(esp_random() % lines.size());
        const PresenceLine& line = lines[index];
        greeting_count_.fetch_add(1);
        ESP_LOGI(TAG, "Forced greeting [%s]: %s", PresenceCategoryName(line.category), line.text);
        Board::GetInstance().GetDisplay()->ShowRadarNotification(line.text, 8000);
        PlayClipAsync(kClipTable[index], index);
    });
}

namespace {
// 取某个任务的栈余量（字节）。找不到任务返回 -1。栈余量是历史最小值，只会减小，
// 所以崩溃前轮询到的最后一个值就是该任务实际用到的最深位置。
int StackFreeBytes(const char* name) {
    TaskHandle_t handle = xTaskGetHandle(name);
    if (handle == nullptr) {
        return -1;
    }
    return static_cast<int>(uxTaskGetStackHighWaterMark(handle));
}
}  // namespace

std::string PresenceService::DescribeState() const {
    char buffer[768];
    snprintf(buffer, sizeof(buffer),
             "{\"radar\":%s,\"present\":%s,\"screen_off\":%s,\"idle\":%s,"
             "\"last_seen_age_ms\":%lld,\"read_ok\":%u,\"read_fail\":%u,"
             "\"greetings\":%u,\"screen_off_count\":%u,\"screen_on_count\":%u,"
             "\"stack_free\":{\"lvgl\":%d,\"main\":%d,\"opus\":%d,\"presence\":%d,"
             "\"weather\":%d}}",
             sensor_ != nullptr ? sensor_->Describe().c_str() : "null",
             present_.load() ? "true" : "false", screen_off_.load() ? "true" : "false",
             idle_.load() ? "true" : "false",
             last_seen_us_.load() == 0
                 ? -1LL
                 : static_cast<long long>((esp_timer_get_time() - last_seen_us_.load()) / 1000),
             static_cast<unsigned>(read_ok_count_.load()),
             static_cast<unsigned>(read_fail_count_.load()),
             static_cast<unsigned>(greeting_count_.load()),
             static_cast<unsigned>(screen_off_count_.load()),
             static_cast<unsigned>(screen_on_count_.load()), StackFreeBytes("taskLVGL"),
             StackFreeBytes("main"), StackFreeBytes("opus_codec"), StackFreeBytes("presence"),
             StackFreeBytes("rich_weather"));
    return buffer;
}
