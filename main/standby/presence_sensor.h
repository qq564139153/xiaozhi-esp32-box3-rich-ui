#pragma once

#include <cstdint>
#include <string>

// 底座毫米波雷达的抽象接口。
//
// 为什么需要这层抽象：ESP32-S3-BOX-3-SENSOR-01-V1.1 底座上的雷达是 AT581x
// （I2C 0x28 配置、GPIO21 输出存在电平），但「怎么读雷达」与「有人时做什么」
// 仍然应该彻底分开：
//
//   * 协议/引脚细节只存在于具体实现（dock_radar.cc）里；
//   * 上层（presence_service）只认识「有人 / 无人」和可选的距离信息；
//   * 以后换成别的雷达，只需要新增/修改一个实现类，上层代码一行都不用动。
//
// 约定：所有方法都可能在 I2C 任务里被调用，不得阻塞主事件循环。
class PresenceSensor {
public:
    virtual ~PresenceSensor() = default;

    // 初始化硬件并探测芯片。任何失败都返回 false，且实现必须保证失败后
    // Read() 仍然可以被安全调用（返回「未知」而不是崩溃），这样底座被拔掉时
    // 整机仍然能正常启动。
    virtual bool Initialize() = 0;

    // 是否成功识别到雷达。没有雷达时上层必须优雅降级。
    virtual bool IsAvailable() const = 0;

    // 读取一次状态。返回 false 表示本次读取失败（通信错误或预热中），上层应当保持
    // 上一次的判定，不要把一次读失败当成「人走了」。
    // distance_cm 没有距离信息的雷达（如 AT581x）恒填 0。
    virtual bool Read(bool& present, uint16_t& distance_cm) = 0;

    // 用于 /radar 诊断端点：返回型号、寄存器快照等人类可读的信息。
    virtual std::string Describe() const = 0;

    // 用于 /radar 诊断端点：直接读若干寄存器的原始字节。仅诊断用，
    // 存在检测不依赖它。
    virtual bool DumpRegisters(uint8_t start_reg, uint8_t count, uint8_t* out) = 0;
};
