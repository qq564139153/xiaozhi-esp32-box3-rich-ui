#include "presence_service.h"

#include "application.h"
#include "assets/lang_config.h"
#include "board.h"
#include "device_state.h"
#include "display.h"
#include "presence_clips.h"
#include "presence_content.h"
#include "settings.h"
#include "standby_service.h"

#include <esp_log.h>
#include <esp_random.h>

#include <array>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <tuple>
#include <type_traits>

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

// 片段语音表由生成脚本按 PresenceFragment 枚举顺序生成，下标即枚举值。
// 条数对不上说明枚举改了而没重跑 scripts/gen-presence-clips.py，编译期拦住。
static_assert(std::tuple_size<std::remove_const_t<decltype(presence::kFragmentClips)>>::value ==
                  static_cast<size_t>(PresenceFragment::kCount),
              "presence_clips.h 过期：请重新运行 scripts/gen-presence-clips.py");

// 问候开关的 NVS 位置。命名空间与键是持久化 API，改名需要迁移。
constexpr const char* kSettingsNamespace = "presence";
constexpr const char* kGreetingEnabledKey = "greet_on";

// 天气数据的最长有效期。天气任务每 30 分钟刷新一次，超过 3 小时说明连续多次
// 失败，这时宁可不说天气，也不要把早上的天气念给晚上的人听。
constexpr int kWeatherMaxAgeSec = 3 * 60 * 60;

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
    // 用户在快捷面板里关掉了雷达问候：直接返回。必须放在冷却计时之前，
    // 否则关着的时候也在消耗冷却，刚打开就被「冷却中」吞掉。
    if (!GreetingEnabled()) {
        return;
    }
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

    SpeakUtterance(BuildContext(nullptr));
}

PresenceContext PresenceService::BuildContext(const PresenceDebugOverride* override_context) const {
    PresenceContext context;

    // 时间：SNTP 未同步时系统时间停在 1970 年，不能拿来判断时段。
    const time_t now = time(nullptr);
    struct tm local = {};
    localtime_r(&now, &local);
    context.time_valid = local.tm_year + 1900 >= 2025;
    context.hour = local.tm_hour;
    context.weekday = local.tm_wday;

    // 天气：取天气任务缓存的最近一次结果；过期或没取到则不说天气。
    UiWeatherInfo weather;
    if (StandbyService::GetInstance().GetLatestWeather(weather, kWeatherMaxAgeSec)) {
        context.weather_valid = true;
        context.kind = weather.kind;
        context.temperature = weather.temperature;
        context.precipitation_probability = weather.precipitation_probability;
    }

    // 位置：城市名来自 Kconfig。只有它与生成语音时用的城市一致才说出来，
    // 否则字幕写一个城市、喇叭念另一个城市。
    context.city = CONFIG_RICH_UI_WEATHER_CITY;
    context.city_voice_available =
        std::strcmp(CONFIG_RICH_UI_WEATHER_CITY, presence::kCityText) == 0;
    if (!context.city_voice_available) {
        ESP_LOGW(TAG, "City \"%s\" has no voice clip (clips were made for \"%s\"); "
                      "rerun scripts/gen-presence-clips.py",
                 CONFIG_RICH_UI_WEATHER_CITY, presence::kCityText);
    }

    if (override_context != nullptr) {
        if (override_context->hour >= 0) {
            context.time_valid = true;
            context.hour = override_context->hour % 24;
        }
        if (override_context->weekday >= 0) {
            context.weekday = override_context->weekday % 7;
        }
        if (override_context->no_weather) {
            context.weather_valid = false;
        } else if (override_context->kind > 0) {
            context.weather_valid = true;
            context.kind = static_cast<UiWeatherKind>(override_context->kind);
        }
        if (override_context->has_temperature) {
            context.temperature = override_context->temperature;
        }
        if (override_context->precipitation_probability >= 0) {
            context.precipitation_probability = override_context->precipitation_probability;
        }
    }
    return context;
}

void PresenceService::SpeakUtterance(const PresenceContext& context) {
    const PresenceUtterance utterance = ComposePresenceUtterance(context, esp_random());

    std::vector<std::string_view> clips;
    clips.reserve(utterance.fragments.size());
    for (const auto fragment : utterance.fragments) {
        clips.push_back(presence::kFragmentClips[static_cast<size_t>(fragment)]);
    }

    greeting_count_.fetch_add(1);
    ESP_LOGI(TAG, "Greeting (%u clips, hour=%d, weather=%d, temp=%.1f): %s",
             static_cast<unsigned>(clips.size()), context.time_valid ? context.hour : -1,
             context.weather_valid ? static_cast<int>(context.kind) : -1, context.temperature,
             utterance.text.c_str());

    // 字幕必须走 ShowNotification 而不是 SetChatMessage：assistant 气泡只在
    // listening/thinking/speaking 场景里显示，而问候发生在 idle（待机）场景，
    // 用 SetChatMessage 会让屏幕上一个字都不出现。
    //
    // 字幕与语音用的是同一批片段，所以两者一定是同一句话。ShowNotification 会把
    // 时长钳到 1–8 s；整句语音通常 5～8 s，偶尔更长时字幕会比语音先消失，
    // 这是有意的取舍：宁可字幕早退，也不要一条横幅长期盖住整个 UI。
    // 用 ShowRadarNotification：横幅底部会带雷达图标，标明这句话由雷达触发。
    Board::GetInstance().GetDisplay()->ShowRadarNotification(utterance.text.c_str(), 8000);
    PlayClipsAsync(std::move(clips));
}

namespace {
// 后台播放任务的参数。堆上分配，由任务自己释放。
struct PlayArgs {
    std::vector<std::string_view> clips;
    std::atomic<bool>* playing;
};
}  // namespace

void PresenceService::PlayClipsAsync(std::vector<std::string_view> clips) {
    // 一次只放一句：上一句还没放完就不再起新的，避免多个任务同时往解码队列推包，
    // 把两段语音交错成一段。
    if (playing_.exchange(true)) {
        ESP_LOGW(TAG, "Previous greeting is still playing; skipping");
        return;
    }
    auto* args = new PlayArgs{std::move(clips), &playing_};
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
    // 片段依次推进同一个解码队列，格式完全一致（24 kHz、60 ms、SILK），
    // 解码器不会被重开，片段之间是连续的。
    for (const auto& clip : args->clips) {
        Application::GetInstance().PlaySound(clip);
    }
    ESP_LOGI(TAG, "Greeting %u clips pushed in %lld ms (stack_free=%u B)",
             static_cast<unsigned>(args->clips.size()),
             static_cast<long long>((esp_timer_get_time() - start_us) / 1000),
             static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
    args->playing->store(false);
    delete args;
    vTaskDelete(nullptr);
}

bool PresenceService::GreetingEnabled() const {
    if (!greeting_setting_loaded_.load()) {
        // 两个任务同时首次读取时各读一次 NVS，结果一致，无需加锁。
        Settings settings(kSettingsNamespace, false);
        greeting_enabled_.store(settings.GetBool(kGreetingEnabledKey, true));
        greeting_setting_loaded_.store(true);
    }
    return greeting_enabled_.load();
}

void PresenceService::SetGreetingEnabled(bool enabled) {
    // 先置「已载入」再写值，避免随后的首次读取用 NVS 里的旧值把它盖回去。
    greeting_setting_loaded_.store(true);
    greeting_enabled_.store(enabled);
    Settings settings(kSettingsNamespace, true);
    settings.SetBool(kGreetingEnabledKey, enabled);
    ESP_LOGI(TAG, "Radar greeting %s (persisted)", enabled ? "enabled" : "disabled");
}

void PresenceService::SimulateArrival() {
    Application::GetInstance().Schedule([this]() { ApplyPresence(true, true); });
}

void PresenceService::TriggerGreeting(const PresenceDebugOverride* override_context) {
    // override 指向调用方栈上的对象，调度到主任务执行时早已失效，所以按值拷贝。
    const bool has_override = override_context != nullptr;
    const PresenceDebugOverride copy = has_override ? *override_context : PresenceDebugOverride{};
    Application::GetInstance().Schedule([this, has_override, copy]() {
        WakeScreen();
        // 调试触发不走去抖与冷却，否则实机验证时第二次调用会被静默吞掉。
        SpeakUtterance(BuildContext(has_override ? &copy : nullptr));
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
             "\"greeting_enabled\":%s,\"greetings\":%u,\"screen_off_count\":%u,"
             "\"screen_on_count\":%u,"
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
             GreetingEnabled() ? "true" : "false",
             static_cast<unsigned>(greeting_count_.load()),
             static_cast<unsigned>(screen_off_count_.load()),
             static_cast<unsigned>(screen_on_count_.load()), StackFreeBytes("taskLVGL"),
             StackFreeBytes("main"), StackFreeBytes("opus_codec"), StackFreeBytes("presence"),
             StackFreeBytes("rich_weather"));
    return buffer;
}
