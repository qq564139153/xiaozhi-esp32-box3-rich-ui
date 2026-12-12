#pragma once

#include "presence_sensor.h"

#include <driver/i2c_master.h>

// ESP32-S3-BOX-3-SENSOR-01-V1.1 底座雷达的驱动骨架。
//
// **当前状态：协议未确认。** 底座 I2C 总线（GPIO40/41）上 0x28 有设备应答，
// 但官方 BSP 只绑定了 0x38 的 AHT30，没有提供 0x28 的任何文档。目前没有任何
// 公开资料能证明它是哪一颗毫米波芯片，所以这里**不猜寄存器布局**：
//
//   * Initialize() 只做探测，确认设备是否在总线上；
//   * Read() 永远返回 false（读不到可信的「有人/无人」），上层因此会退回
//     空闲超时判定 —— 这比用一个猜出来的寄存器去驱动亮屏/说话要诚实得多；
//   * DumpRegisters() 暴露原始寄存器读取，配合 /radar 端点，用来在确认型号后
//     补完 Read()。
//
// 确认型号后要改的只有 Read()（以及可能新增的初始化序列），上层
// PresenceService 一行都不用动。
class DockRadarSensor : public PresenceSensor {
public:
    explicit DockRadarSensor(i2c_master_bus_handle_t bus) : bus_(bus) {}

    bool Initialize() override;
    bool IsAvailable() const override { return detected_; }
    bool Read(bool& present, uint16_t& distance_cm) override;
    std::string Describe() const override;
    bool DumpRegisters(uint8_t start_reg, uint8_t count, uint8_t* out) override;

    // 底座总线上被怀疑是雷达的地址。
    static constexpr uint8_t kRadarAddress = 0x28;

private:
    i2c_master_bus_handle_t bus_ = nullptr;
    i2c_master_dev_handle_t device_ = nullptr;
    bool detected_ = false;
    int probe_failures_ = 0;
};
