#pragma once

#include "presence_sensor.h"

#include <driver/gpio.h>
#include <driver/i2c_master.h>

#include <atomic>

// ESP32-S3-BOX-3-SENSOR-01-V1.1 底座雷达驱动。
//
// 芯片已确认：AirTouch AT581x 5.8 GHz 微波雷达（底座上的模块为 MoreSense
// MS58-3909S68U4）。依据（三处独立来源互相印证）：
//   * ESPHome 已合并的 at581x 组件（PR #6297）：BOX-3 上 SDA=GPIO41、SCL=GPIO40、
//     检测脚 GPIO21，I2C 地址 0x28；
//   * esp-cpp/espp 的 at581x 驱动：同样的引脚，并明确写了「I2C 只负责配置，
//     存在检测走一个高电平有效的输出脚」；
//   * Espressif esp-bsp 的 esp-box-3.h：GPIO21 是底座 PMOD1_IO5。
//
// 所以**「有人/无人」不是从 I2C 读出来的，而是 GPIO21 的电平**（高 = 有人/有动作，
// 触发后会保持芯片内部配置的 trigger_keep 时间）。这纠正了上一版「通过 I2C
// 寄存器读存在状态」的方向 —— 那条路在这颗芯片上本来就不存在。
//
// 为什么仍然不写任何 I2C 寄存器：
//   * 芯片出厂默认配置就会输出检测电平（ESPHome 文档明确说「只用一个 GPIO
//     脚就能工作」），存在检测不需要初始化序列；
//   * 灵敏度/保持时间等需要先在实机上观察默认行为，再决定是否调整，没有证据之前
//     不去改芯片状态。
//
// I2C 仍然保留两个只读用途：用 0x28 应答来确认底座确实插着（GPIO21 悬空时不能
// 把它当成雷达），以及 DumpRegisters() 供 /radar 端点诊断。
class DockRadarSensor : public PresenceSensor {
public:
    explicit DockRadarSensor(i2c_master_bus_handle_t bus,
                             gpio_num_t presence_gpio = kPresenceGpio)
        : bus_(bus), presence_gpio_(presence_gpio) {}

    bool Initialize() override;
    bool IsAvailable() const override { return detected_ && gpio_ready_; }
    bool Read(bool& present, uint16_t& distance_cm) override;
    std::string Describe() const override;
    bool DumpRegisters(uint8_t start_reg, uint8_t count, uint8_t* out) override;

    // AT581x 的 I2C 地址。
    static constexpr uint8_t kRadarAddress = 0x28;
    // 存在检测输出脚（高电平有效），底座 PMOD1_IO5。
    static constexpr gpio_num_t kPresenceGpio = GPIO_NUM_21;
    // 上电后的预热时间。芯片上电后有自检阶段（ESPHome 默认 2000 ms），这段时间内
    // 的电平不可信，Read() 返回 false，让上层保留上一次判定。
    static constexpr int64_t kWarmupUs = 5LL * 1000 * 1000;

private:
    i2c_master_bus_handle_t bus_ = nullptr;
    i2c_master_dev_handle_t device_ = nullptr;
    gpio_num_t presence_gpio_ = kPresenceGpio;
    bool detected_ = false;
    bool gpio_ready_ = false;
    int probe_failures_ = 0;
    int64_t init_us_ = 0;

    // 以下三项由轮询任务写、/radar 端点读，所以用原子量。
    std::atomic<int> last_level_{-1};
    std::atomic<uint32_t> rising_edges_{0};
    std::atomic<uint32_t> falling_edges_{0};
};
