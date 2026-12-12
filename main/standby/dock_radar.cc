#include "dock_radar.h"

#include <esp_log.h>
#include <esp_timer.h>

#include <cstdio>

#define TAG "DockRadar"

namespace {
constexpr uint32_t kI2cTimeoutMs = 50;
constexpr int kMaxProbeFailures = 3;
}  // namespace

bool DockRadarSensor::Initialize() {
    if (bus_ == nullptr) {
        ESP_LOGW(TAG, "Dock I2C bus unavailable; radar disabled");
        return false;
    }

    // 先用 I2C 地址应答确认底座确实插着。只探测，不写任何寄存器。
    // 这一步不能省：没有底座时 GPIO21 是悬空的，读到什么都不可信，
    // 绝不能把一个悬空脚当成「雷达说没人」去黑屏。
    if (i2c_master_probe(bus_, kRadarAddress, kI2cTimeoutMs) != ESP_OK) {
        ESP_LOGW(TAG, "No device at 0x%02X; radar disabled", kRadarAddress);
        detected_ = false;
        return false;
    }

    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = kRadarAddress;
    dev_cfg.scl_speed_hz = 100000;
    if (i2c_master_bus_add_device(bus_, &dev_cfg, &device_) != ESP_OK) {
        // 只影响 /radar 的寄存器诊断，不影响存在检测，所以不返回失败。
        ESP_LOGW(TAG, "Failed to add 0x%02X to the dock bus; /radar register dump disabled",
                 kRadarAddress);
        device_ = nullptr;
    }
    detected_ = true;

    // 存在检测输出脚：输入 + 下拉。下拉保证芯片掉电/未驱动时读到的是「无动作」
    // 而不是悬空噪声；不开中断，200 ms 轮询对「有人亮屏」的体感延迟已经足够，
    // 也避免在 ISR 里碰任何业务逻辑。
    gpio_config_t io_cfg = {};
    io_cfg.pin_bit_mask = 1ULL << presence_gpio_;
    io_cfg.mode = GPIO_MODE_INPUT;
    io_cfg.pull_up_en = GPIO_PULLUP_DISABLE;
    io_cfg.pull_down_en = GPIO_PULLDOWN_ENABLE;
    io_cfg.intr_type = GPIO_INTR_DISABLE;
    if (gpio_config(&io_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure GPIO%d as radar output input",
                 static_cast<int>(presence_gpio_));
        gpio_ready_ = false;
        return false;
    }
    gpio_ready_ = true;
    init_us_ = esp_timer_get_time();

    ESP_LOGI(TAG,
             "AT581x radar at 0x%02X, presence output on GPIO%d (active high); "
             "no registers written, using chip defaults",
             kRadarAddress, static_cast<int>(presence_gpio_));
    return true;
}

bool DockRadarSensor::Read(bool& present, uint16_t& distance_cm) {
    if (!IsAvailable()) {
        return false;
    }

    // 预热期内的电平不可信（芯片上电自检），按「读不到」处理。
    // 上层对读失败的约定是保留上一次判定，所以预热期不会误黑屏。
    if (esp_timer_get_time() - init_us_ < kWarmupUs) {
        return false;
    }

    const int level = gpio_get_level(presence_gpio_);
    const int previous = last_level_.exchange(level);
    if (previous >= 0 && previous != level) {
        if (level != 0) {
            rising_edges_.fetch_add(1);
        } else {
            falling_edges_.fetch_add(1);
        }
    }

    present = (level != 0);
    // AT581x 只给一个开关量，没有距离信息。
    distance_cm = 0;
    return true;
}

std::string DockRadarSensor::Describe() const {
    char buffer[288];
    const int level = last_level_.load();
    const bool warming_up =
        gpio_ready_ && (esp_timer_get_time() - init_us_ < kWarmupUs);
    snprintf(buffer, sizeof(buffer),
             "{\"chip\":\"AT581x\",\"address\":\"0x%02X\",\"detected\":%s,"
             "\"presence_source\":\"gpio%d\",\"presence_readable\":%s,"
             "\"warming_up\":%s,\"level\":%d,\"rising_edges\":%u,\"falling_edges\":%u,"
             "\"probe_failures\":%d}",
             kRadarAddress, detected_ ? "true" : "false", static_cast<int>(presence_gpio_),
             IsAvailable() ? "true" : "false", warming_up ? "true" : "false", level,
             static_cast<unsigned>(rising_edges_.load()),
             static_cast<unsigned>(falling_edges_.load()), probe_failures_);
    return buffer;
}

bool DockRadarSensor::DumpRegisters(uint8_t start_reg, uint8_t count, uint8_t* out) {
    if (!detected_ || device_ == nullptr || out == nullptr || count == 0) {
        return false;
    }

    // 先写起始寄存器地址，再重复起始条件读回 count 个字节。这只是诊断用的读法：
    // 存在检测走 GPIO21，不依赖它。AT581x 不一定支持这种读法，ok:false 属于正常。
    uint8_t reg = start_reg;
    if (i2c_master_transmit(device_, &reg, 1, kI2cTimeoutMs) != ESP_OK) {
        ++probe_failures_;
        if (probe_failures_ >= kMaxProbeFailures) {
            ESP_LOGW(TAG, "Register read from 0x%02X keeps failing", kRadarAddress);
        }
        return false;
    }
    if (i2c_master_receive(device_, out, count, kI2cTimeoutMs) != ESP_OK) {
        ++probe_failures_;
        return false;
    }
    probe_failures_ = 0;
    return true;
}
