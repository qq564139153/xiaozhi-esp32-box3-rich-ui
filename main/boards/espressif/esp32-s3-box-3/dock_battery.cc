#include "dock_battery.h"

#include <esp_adc/adc_cali_scheme.h>
#include <esp_log.h>
#include <esp_timer.h>

#include <algorithm>
#include <cstdio>

#define TAG "DockBattery"

namespace {

// 采样份数与取中间段的范围：16 次读数排序后取中间 8 次求平均。
constexpr int kSampleCount = 16;

// 锂电池开路电压 -> 电量的分段表（毫伏，百分比），自高到低。
struct VoltagePoint {
    int mv;
    int percent;
};
constexpr VoltagePoint kCurve[] = {
    {4200, 100}, {4150, 95}, {4110, 90}, {4080, 85}, {4020, 80}, {3980, 75}, {3950, 70},
    {3910, 65},  {3870, 60}, {3850, 55}, {3840, 50}, {3820, 45}, {3800, 40}, {3790, 35},
    {3770, 30},  {3750, 25}, {3730, 20}, {3710, 15}, {3690, 10}, {3610, 5},  {3270, 0},
};

}  // namespace

bool DockBattery::Initialize() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (ready_) {
        return true;
    }

    // 让 IDF 自己把 GPIO 映射到 ADC 单元与通道，不手写「GPIO 编号 = 通道号」。
    adc_unit_t unit_id = ADC_UNIT_1;
    esp_err_t err = adc_oneshot_io_to_channel(kAdcGpio, &unit_id, &channel_);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "GPIO%d has no ADC channel: %s", static_cast<int>(kAdcGpio),
                 esp_err_to_name(err));
        return false;
    }

    adc_oneshot_unit_init_cfg_t init_cfg = {};
    init_cfg.unit_id = unit_id;
    init_cfg.ulp_mode = ADC_ULP_MODE_DISABLE;
    err = adc_oneshot_new_unit(&init_cfg, &unit_);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "ADC unit init failed: %s", esp_err_to_name(err));
        unit_ = nullptr;
        return false;
    }

    // 4.2 V 满电经 4:1 分压约 1.05 V，选 6 dB 衰减（量程约 0~1.75 V）留出余量，
    // 比 12 dB 在这个电压段更准。
    adc_oneshot_chan_cfg_t chan_cfg = {};
    chan_cfg.atten = ADC_ATTEN_DB_6;
    chan_cfg.bitwidth = ADC_BITWIDTH_DEFAULT;
    err = adc_oneshot_config_channel(unit_, channel_, &chan_cfg);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "ADC channel config failed: %s", esp_err_to_name(err));
        adc_oneshot_del_unit(unit_);
        unit_ = nullptr;
        return false;
    }

#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cali_cfg = {};
    cali_cfg.unit_id = unit_id;
    cali_cfg.chan = channel_;
    cali_cfg.atten = ADC_ATTEN_DB_6;
    cali_cfg.bitwidth = ADC_BITWIDTH_DEFAULT;
    err = adc_cali_create_scheme_curve_fitting(&cali_cfg, &cali_);
    if (err != ESP_OK) {
        // 校准失败不致命：SampleMilliVolts() 会退回按满量程线性换算。
        ESP_LOGW(TAG, "ADC calibration unavailable: %s", esp_err_to_name(err));
        cali_ = nullptr;
    }
#endif

    ready_ = true;
    ESP_LOGI(TAG, "Ready: GPIO%d -> ADC unit %d channel %d, divider x%.2f, calibrated=%d",
             static_cast<int>(kAdcGpio), static_cast<int>(unit_id), static_cast<int>(channel_),
             static_cast<double>(kDividerRatio), cali_ != nullptr ? 1 : 0);
    return true;
}

int DockBattery::SampleMilliVolts() {
    int values[kSampleCount];
    int count = 0;
    for (int i = 0; i < kSampleCount; ++i) {
        int raw = 0;
        if (adc_oneshot_read(unit_, channel_, &raw) != ESP_OK) {
            continue;
        }
        int mv = 0;
        if (cali_ != nullptr && adc_cali_raw_to_voltage(cali_, raw, &mv) == ESP_OK) {
            values[count++] = mv;
        } else {
            // 未校准时按 6 dB 约 1750 mV 满量程粗算，只用于兜底。
            values[count++] = static_cast<int>(static_cast<float>(raw) / 4095.0f * 1750.0f);
        }
    }
    if (count < kSampleCount / 2) {
        return -1;
    }
    std::sort(values, values + count);
    // 去掉两端各 1/4，取中间一半求平均。
    const int lo = count / 4;
    const int hi = count - count / 4;
    long sum = 0;
    for (int i = lo; i < hi; ++i) {
        sum += values[i];
    }
    return static_cast<int>(sum / (hi - lo));
}

void DockBattery::Sample(int64_t now_us) {
    last_sample_us_ = now_us;
    has_sample_ = true;

    const int pin_mv = SampleMilliVolts();
    if (pin_mv < 0) {
        valid_ = false;
        return;
    }
    pin_mv_ = pin_mv;
    pack_mv_ = static_cast<int>(static_cast<float>(pin_mv) * kDividerRatio);

    if (pack_mv_ < kMinValidMv || pack_mv_ > kMaxValidMv) {
        // 没装电池或没插底座：引脚悬空，读数没有意义。清掉历史，避免下次装上后
        // 拿旧数据算走势。
        valid_ = false;
        has_filtered_ = false;
        history_count_ = 0;
        history_head_ = 0;
        state_ = State::kUnknown;
        return;
    }

    valid_ = true;
    // 一阶平滑：新值占 1/4，抑制单次采样的抖动。
    filtered_mv_ = has_filtered_ ? (filtered_mv_ * 3 + pack_mv_) / 4 : pack_mv_;
    has_filtered_ = true;

    if (history_count_ == 0 || now_us - last_history_us_ >= kHistoryPeriodUs) {
        UpdateState(now_us);
    }
}

void DockBattery::UpdateState(int64_t now_us) {
    last_history_us_ = now_us;
    const int latest = filtered_mv_;

    // 与 5 秒前比较得到阶跃：插拔 USB 会让电压立刻跳变（充电电流在内阻上的压降）。
    int step = 0;
    if (history_count_ > 0) {
        const int prev = history_[(history_head_ + kHistorySize - 1) % kHistorySize];
        step = latest - prev;
    }
    // 与窗口内最老一项比较得到走势；数据不足一分钟时不判断。
    int trend = 0;
    const bool has_trend = history_count_ >= kMinHistoryForSlope;
    if (has_trend) {
        const int oldest = history_count_ == kHistorySize ? history_[history_head_] : history_[0];
        trend = latest - oldest;
    }

    history_[history_head_] = latest;
    history_head_ = (history_head_ + 1) % kHistorySize;
    history_count_ = std::min(history_count_ + 1, kHistorySize);

    if (step >= 40 || (has_trend && trend >= 10)) {
        state_ = State::kCharging;
    } else if (step <= -40 || (has_trend && trend <= -10)) {
        state_ = State::kDischarging;
    } else if (latest >= 4150) {
        // 走势平坦且电压已到 4.15 V 以上：AP5056 已终止充电（指示灯变绿）。
        state_ = State::kFull;
    } else if (state_ == State::kUnknown || state_ == State::kFull) {
        state_ = State::kDischarging;
    }
    // 其余情况（走势平坦、电压不高）保持上一个状态，避免充电中途图标来回跳。
}

int DockBattery::VoltageToLevel(int pack_mv) {
    constexpr int count = sizeof(kCurve) / sizeof(kCurve[0]);
    if (pack_mv >= kCurve[0].mv) {
        return 100;
    }
    if (pack_mv <= kCurve[count - 1].mv) {
        return 0;
    }
    for (int i = 0; i + 1 < count; ++i) {
        const VoltagePoint& high = kCurve[i];
        const VoltagePoint& low = kCurve[i + 1];
        if (pack_mv <= high.mv && pack_mv >= low.mv) {
            const int span = high.mv - low.mv;
            return low.percent + (pack_mv - low.mv) * (high.percent - low.percent) / span;
        }
    }
    return 0;
}

const char* DockBattery::StateName(State state) {
    switch (state) {
        case State::kCharging:
            return "charging";
        case State::kFull:
            return "full";
        case State::kDischarging:
            return "discharging";
        default:
            return "unknown";
    }
}

bool DockBattery::Read(int& level, bool& charging, bool& discharging) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_) {
        return false;
    }
    const int64_t now_us = esp_timer_get_time();
    if (!has_sample_ || now_us - last_sample_us_ >= kSamplePeriodUs) {
        Sample(now_us);
    }
    if (!valid_) {
        return false;
    }
    level = VoltageToLevel(filtered_mv_);
    charging = state_ == State::kCharging;
    // 充满时既不在充也不在放；未知状态按放电处理，这样低电量提示不会被漏掉。
    discharging = state_ != State::kCharging && state_ != State::kFull;
    return true;
}

std::string DockBattery::Describe() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_) {
        return "adc_unavailable";
    }
    // 诊断端点也触发一次新采样，保证现场对照万用表时读到的是当下值。
    const int64_t now_us = esp_timer_get_time();
    if (!has_sample_ || now_us - last_sample_us_ >= kSamplePeriodUs) {
        Sample(now_us);
    }
    char buffer[128];
    snprintf(buffer, sizeof(buffer), "GPIO%d=%dmV,pack=%dmV,level=%d,state=%s,valid=%d",
             static_cast<int>(kAdcGpio), pin_mv_, pack_mv_,
             valid_ ? VoltageToLevel(filtered_mv_) : -1, StateName(state_), valid_ ? 1 : 0);
    return buffer;
}
