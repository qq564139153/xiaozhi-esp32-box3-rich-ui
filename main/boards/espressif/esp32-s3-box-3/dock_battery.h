#pragma once

#include <driver/gpio.h>
#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_oneshot.h>

#include <cstdint>
#include <mutex>
#include <string>

// ESP32-S3-BOX-3-SENSOR-01 底座 18650 电池电量读取（ADC 分压）。
//
// 硬件事实（来源：ESPHome 社区实测 + QuackHack-McBlindy/ESP32-S3-BOX-3-rs 的引脚表，
// 二者独立给出同一结论）：
//   * 电池电压经约 4:1 的电阻分压接到 GPIO10，即 ADC1 通道 9；
//   * 底座充电管理芯片是 AP5056，充电/充满指示灯直接由它驱动（经 R8/R9），
//     **没有任何一根线接到 MCU**，所以「正在充电」读不到，只能从电压走势推断；
//   * 底座没有 I2C 电量计（总线上只有 AHT30 0x38 与雷达 0x28）。
//
// 为什么旧结论「底座没有把电池接到 ADC」是错的：旧探测代码把 GPIO 编号直接当成
// ADC 通道号传给 adc_oneshot_config_channel()。ESP32-S3 的 ADC1 通道 N 对应 GPIO(N+1)，
// 所以当年读到的「GPIO1 / GPIO3」其实是 GPIO2（I2S MCLK）与 GPIO4（LCD DC），
// 而「GPIO10」传的是不存在的通道 10，直接配置失败被跳过——真正的电池脚从未被测过。
// 这里用 adc_oneshot_io_to_channel() 做映射，不再手写对应关系。
//
// 「充电中」只是启发式判断（见 UpdateState），未经实机充放电曲线验证：
//   * 电压在 2 分钟窗口内上升 ≥ 10 mV，或 5 秒内阶跃上升 ≥ 40 mV → 充电中；
//   * 阶跃下降 ≥ 40 mV 或窗口内下降 ≥ 10 mV → 放电（拔掉 USB 时压降明显）；
//   * 电压 ≥ 4150 mV 且走势平坦 → 视为已充满（此时 AP5056 已终止充电，指示灯变绿）；
//   * 其余情况保持上一个状态，开机初值为放电。
class DockBattery {
public:
    // 电池分压脚：GPIO10 = ADC1 通道 9。
    static constexpr gpio_num_t kAdcGpio = GPIO_NUM_10;
    // 分压比。社区实测 4.01 ~ 4.11（取决于电阻公差），先用标称值 4.0，
    // 之后以万用表对照 Describe() 里的 pack_mv 校准。
    static constexpr float kDividerRatio = 4.0f;
    // 合法电池电压范围，超出视为没装电池/没接底座，返回 false 让 UI 隐藏图标。
    static constexpr int kMinValidMv = 2500;
    static constexpr int kMaxValidMv = 4500;

    // 创建 ADC 单元与校准句柄。失败时 Read() 一律返回 false。
    bool Initialize();

    // 取电量。返回 false 表示没有可信读数（未初始化、电压越界）。
    // 内部按 1 秒节流采样，多个调用方（状态栏、设备控制）同时读不会重复耗时。
    bool Read(int& level, bool& charging, bool& discharging);

    // 诊断串，给 /adc 端点：分压脚毫伏、折算电池毫伏、电量与判定状态。
    std::string Describe();

private:
    enum class State { kUnknown, kDischarging, kCharging, kFull };

    static constexpr int64_t kSamplePeriodUs = 1000LL * 1000;
    static constexpr int64_t kHistoryPeriodUs = 5LL * 1000 * 1000;
    // 历史环形缓冲：25 项 × 5 秒 = 2 分钟窗口。
    static constexpr int kHistorySize = 25;
    static constexpr int kMinHistoryForSlope = 12;  // 至少 1 分钟数据才看走势

    // 多次采样取中间一段的平均，滤掉音频/背光造成的瞬时尖峰。返回引脚毫伏，失败返回 -1。
    int SampleMilliVolts();
    void Sample(int64_t now_us);
    void UpdateState(int64_t now_us);
    // 电池电压到电量百分比（锂电开路电压曲线，分段线性插值）。
    static int VoltageToLevel(int pack_mv);
    static const char* StateName(State state);

    std::mutex mutex_;
    adc_oneshot_unit_handle_t unit_ = nullptr;
    adc_cali_handle_t cali_ = nullptr;
    adc_channel_t channel_ = ADC_CHANNEL_9;
    bool ready_ = false;

    bool valid_ = false;
    int pin_mv_ = 0;
    int pack_mv_ = 0;      // 本次原始折算值
    int filtered_mv_ = 0;  // 平滑后用于电量与状态判断
    bool has_filtered_ = false;
    int64_t last_sample_us_ = 0;
    bool has_sample_ = false;

    int history_[kHistorySize] = {0};
    int history_count_ = 0;  // 已写入的项数，到 kHistorySize 为止
    int history_head_ = 0;   // 下一个写入位置
    int64_t last_history_us_ = 0;
    State state_ = State::kUnknown;
};
