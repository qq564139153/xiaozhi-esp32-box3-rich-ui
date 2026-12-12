#include "dock_radar.h"

#include <esp_log.h>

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

    // 只探测地址，不写任何寄存器。未知芯片上乱写初始化序列可能让它进入
    // 奇怪的状态，或者干扰同一条总线上别的东西，所以这里刻意保持只读。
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
        ESP_LOGW(TAG, "Failed to add 0x%02X to the dock bus", kRadarAddress);
        detected_ = false;
        return false;
    }

    detected_ = true;
    ESP_LOGW(TAG,
             "Device at 0x%02X acknowledged, but its radar protocol is unknown. "
             "Presence will fall back to the idle timeout. Use GET /radar to inspect registers.",
             kRadarAddress);
    return true;
}

bool DockRadarSensor::Read(bool& present, uint16_t& distance_cm) {
    (void)present;
    (void)distance_cm;
    // 协议未确认，不能凭空给出一个「有人/无人」。返回 false 让上层保留上一次
    // 的判定，等同于「本次读不到」，绝不会把人误判成离开而黑屏。
    return false;
}

std::string DockRadarSensor::Describe() const {
    char buffer[160];
    snprintf(buffer, sizeof(buffer),
             "{\"address\":\"0x%02X\",\"detected\":%s,\"protocol\":\"unknown\","
             "\"presence_readable\":false,\"probe_failures\":%d}",
             kRadarAddress, detected_ ? "true" : "false", probe_failures_);
    return buffer;
}

bool DockRadarSensor::DumpRegisters(uint8_t start_reg, uint8_t count, uint8_t* out) {
    if (!detected_ || device_ == nullptr || out == nullptr || count == 0) {
        return false;
    }

    // 先写起始寄存器地址，再重复起始条件读回 count 个字节。这是绝大多数
    // 寄存器型传感器都支持的读法，用来在确认型号时观察哪些寄存器会随
    // 人在不在而变化。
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
