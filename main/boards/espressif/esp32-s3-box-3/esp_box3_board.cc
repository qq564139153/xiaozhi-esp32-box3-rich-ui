#include "codecs/box_audio_codec.h"
#include "display/display.h"
#include "display/emote_display.h"
#include "display/lcd_display.h"
#include "wifi_board.h"
#if CONFIG_ESP_BOX3_RICH_UI
#include "display/rich_ui/rich_ui_display.h"
#endif
#include "application.h"
#include "button.h"
#include "config.h"
#include "esp_lcd_ili9341.h"
#if CONFIG_ESP_BOX3_RICH_UI
#include "standby/dock_radar.h"
#include "standby/presence_service.h"
#endif

#include <driver/i2c_master.h>
#include <driver/spi_common.h>
#include <esp_adc/adc_oneshot.h>
#include <esp_lcd_panel_vendor.h>
#include <esp_log.h>

#include <memory>
#if CONFIG_ESP_BOX3_RICH_UI && CONFIG_RICH_UI_TOUCH_ENABLE
#include <esp_lcd_touch_gt911.h>
#include <esp_lcd_touch_tt21100.h>
#endif

#define TAG "EspBox3Board"

// Init ili9341 by custom cmd
static const ili9341_lcd_init_cmd_t vendor_specific_init[] = {
    {0xC8, (uint8_t[]){0xFF, 0x93, 0x42}, 3, 0},
    {0xC0, (uint8_t[]){0x0E, 0x0E}, 2, 0},
    {0xC5, (uint8_t[]){0xD0}, 1, 0},
    {0xC1, (uint8_t[]){0x02}, 1, 0},
    {0xB4, (uint8_t[]){0x02}, 1, 0},
    {0xE0,
     (uint8_t[]){0x00, 0x03, 0x08, 0x06, 0x13, 0x09, 0x39, 0x39, 0x48, 0x02, 0x0a, 0x08, 0x17, 0x17,
                 0x0F},
     15, 0},
    {0xE1,
     (uint8_t[]){0x00, 0x28, 0x29, 0x01, 0x0d, 0x03, 0x3f, 0x33, 0x52, 0x04, 0x0f, 0x0e, 0x37, 0x38,
                 0x0F},
     15, 0},

    {0xB1, (uint8_t[]){00, 0x1B}, 2, 0},
    {0x36, (uint8_t[]){0x08}, 1, 0},
    {0x3A, (uint8_t[]){0x55}, 1, 0},
    {0xB7, (uint8_t[]){0x06}, 1, 0},

    {0x11, (uint8_t[]){0}, 0x80, 0},
    {0x29, (uint8_t[]){0}, 0x80, 0},

    {0, (uint8_t[]){0}, 0xff, 0},
};

class EspBox3Board : public WifiBoard {
private:
    i2c_master_bus_handle_t i2c_bus_;
    // Separate bus for the optional Sensor base (battery, radar, IR, SD).
    i2c_master_bus_handle_t dock_i2c_bus_ = nullptr;
    Button boot_button_;
    Display* display_;
#if CONFIG_ESP_BOX3_RICH_UI
    // 底座雷达。探测失败时保持 nullptr，PresenceService 会退回空闲超时。
    std::unique_ptr<DockRadarSensor> dock_radar_;
#endif
#if CONFIG_ESP_BOX3_RICH_UI && CONFIG_RICH_UI_TOUCH_ENABLE
    esp_lcd_panel_io_handle_t touch_io_ = nullptr;
    esp_lcd_touch_handle_t touch_ = nullptr;
#endif

    void InitializeI2c() {
        // Initialize I2C peripheral
        i2c_master_bus_config_t i2c_bus_cfg = {
            .i2c_port = (i2c_port_t)1,
            .sda_io_num = AUDIO_CODEC_I2C_SDA_PIN,
            .scl_io_num = AUDIO_CODEC_I2C_SCL_PIN,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .intr_priority = 0,
            .trans_queue_depth = 0,
            .flags =
                {
                    .enable_internal_pullup = 1,
                },
        };
        ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_bus_cfg, &i2c_bus_));
    }

    // Probes every 7-bit address and logs the ones that acknowledge. Cheap (runs
    // once, ~1 s worst case) and turns "does this base have a gauge?" into a
    // fact instead of a guess.
    void ScanI2cBus() {
        char found[128] = {0};
        size_t used = 0;
        int count = 0;
        for (uint8_t addr = 0x08; addr < 0x78; ++addr) {
            if (i2c_master_probe(i2c_bus_, addr, 20) == ESP_OK) {
                ++count;
                if (used < sizeof(found) - 6) {
                    const int written = snprintf(found + used, sizeof(found) - used, "%s0x%02X",
                                                 used > 0 ? "," : "", addr);
                    if (written > 0) {
                        used += static_cast<size_t>(written);
                    }
                }
            }
        }
        if (count > 0) {
            ESP_LOGI(TAG, "I2C scan (main bus): %d device(s) at %s", count, found);
        } else {
            ESP_LOGW(TAG, "I2C scan (main bus): no devices responded");
        }
    }

    // The optional ESP32-S3-BOX-3-SENSOR-01 base has its own I2C bus, separate
    // from the codec/touch bus: dock SCL/SDA are GPIO40/GPIO41 per the official
    // BSP (BSP_I2C_DOCK_SCL / BSP_I2C_DOCK_SDA). Scanning only the main bus is why
    // the base's battery gauge was never seen.
    //
    // This scan is diagnostic only: it reports what answers so the gauge (if any)
    // can be identified, and it never fails boot when the base is absent.
    void ScanDockI2cBus() {
        i2c_master_bus_config_t cfg = {};
        cfg.i2c_port = (i2c_port_t)0;
        cfg.sda_io_num = GPIO_NUM_41;
        cfg.scl_io_num = GPIO_NUM_40;
        cfg.clk_source = I2C_CLK_SRC_DEFAULT;
        cfg.glitch_ignore_cnt = 7;
        cfg.intr_priority = 0;
        cfg.trans_queue_depth = 0;
        cfg.flags.enable_internal_pullup = 1;

        i2c_master_bus_handle_t bus = nullptr;
        if (i2c_new_master_bus(&cfg, &bus) != ESP_OK) {
            ESP_LOGW(TAG, "Dock I2C bus unavailable (GPIO40/41)");
            return;
        }

        char found[128] = {0};
        size_t used = 0;
        int count = 0;
        for (uint8_t addr = 0x08; addr < 0x78; ++addr) {
            if (i2c_master_probe(bus, addr, 20) == ESP_OK) {
                ++count;
                if (used < sizeof(found) - 6) {
                    const int written = snprintf(found + used, sizeof(found) - used, "%s0x%02X",
                                                 used > 0 ? "," : "", addr);
                    if (written > 0) {
                        used += static_cast<size_t>(written);
                    }
                }
            }
        }
        if (count > 0) {
            ESP_LOGI(TAG, "I2C scan (dock bus): %d device(s) at %s", count, found);
        } else {
            ESP_LOGI(TAG, "I2C scan (dock bus): no devices responded");
        }
        // Keep the bus alive: the battery/radar driver will need it later.
        dock_i2c_bus_ = bus;

        // 0x38 is the AHT30 temperature/humidity sensor the official BSP binds to
        // the dock bus. 0x28 is not in the BSP's dock list; log it so the address
        // is visible in the boot log rather than guessed at.
        ESP_LOGI(TAG, "Dock bus: 0x38 expected = AHT30 humiture; 0x28 = AT581x radar");

#if CONFIG_ESP_BOX3_RICH_UI
        // 探测底座雷达（AT581x）。必须放在总线建好之后：驱动用 0x28 应答确认
        // 底座在位，再读 GPIO21 得到存在电平；不写任何寄存器，失败也不影响开机。
        dock_radar_ = std::make_unique<DockRadarSensor>(dock_i2c_bus_);
        dock_radar_->Initialize();
        PresenceService::GetInstance().Initialize(dock_radar_.get());
#endif

        // The ESP32-S3-BOX-3-SENSOR base has an 18650 slot but no I2C fuel gauge
        // (no 0x55/0x34 answered), so a battery level can only come from an ADC
        // divider. Probe the free ADC1 pins once and log the raw millivolts:
        // comparing readings with and without a battery identifies the divider
        // empirically instead of guessing a channel.
        ProbeBatteryAdc();
    }

    // Reads candidate ADC1 pins and logs millivolts. Diagnostic only.
    void ProbeBatteryAdc() {
        // ADC1 channels 0..9 map to GPIO1..GPIO10 on ESP32-S3. Skip pins already
        // used by audio/display in this board: GPIO2 (MCLK), GPIO4 (LCD DC),
        // GPIO5 (LCD CS), GPIO6 (LCD data), GPIO7 (PCLK), GPIO8 (I2C SDA),
        // GPIO9 (SD D0). What remains is where a divider could plausibly live.
        static const int candidates[] = {1, 3, 10};
        adc_oneshot_unit_handle_t unit = nullptr;
        adc_oneshot_unit_init_cfg_t init_cfg = {};
        init_cfg.unit_id = ADC_UNIT_1;
        init_cfg.ulp_mode = ADC_ULP_MODE_DISABLE;
        if (adc_oneshot_new_unit(&init_cfg, &unit) != ESP_OK) {
            ESP_LOGW(TAG, "ADC probe unavailable");
            return;
        }
        adc_oneshot_chan_cfg_t chan_cfg = {};
        chan_cfg.atten = ADC_ATTEN_DB_12;
        chan_cfg.bitwidth = ADC_BITWIDTH_DEFAULT;

        for (int gpio : candidates) {
            const adc_channel_t channel = static_cast<adc_channel_t>(gpio);
            if (adc_oneshot_config_channel(unit, channel, &chan_cfg) != ESP_OK) {
                continue;
            }
            int raw = 0;
            if (adc_oneshot_read(unit, channel, &raw) == ESP_OK) {
                // 12 dB attenuation gives roughly 0..3100 mV full scale.
                const int mv = static_cast<int>((static_cast<float>(raw) / 4095.0f) * 3100.0f);
                ESP_LOGI(TAG, "ADC probe: GPIO%d raw=%d approx=%d mV", gpio, raw, mv);
            }
        }
        adc_oneshot_del_unit(unit);
    }

    void InitializeSpi() {        spi_bus_config_t buscfg = {};
        buscfg.mosi_io_num = GPIO_NUM_6;
        buscfg.miso_io_num = GPIO_NUM_NC;
        buscfg.sclk_io_num = GPIO_NUM_7;
        buscfg.quadwp_io_num = GPIO_NUM_NC;
        buscfg.quadhd_io_num = GPIO_NUM_NC;
        buscfg.max_transfer_sz = DISPLAY_WIDTH * DISPLAY_HEIGHT * sizeof(uint16_t);
        ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &buscfg, SPI_DMA_CH_AUTO));
    }

    void InitializeButtons() {
        boot_button_.OnClick([this]() {
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting) {
                EnterWifiConfigMode();
                return;
            }
            app.ToggleChatState();
        });

#if CONFIG_USE_DEVICE_AEC
        boot_button_.OnDoubleClick([this]() {
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateIdle) {
                app.SetAecMode(app.GetAecMode() == kAecOff ? kAecOnDeviceSide : kAecOff);
            }
        });
#endif
    }

#if CONFIG_ESP_BOX3_RICH_UI && CONFIG_RICH_UI_TOUCH_ENABLE
    void InitializeTouch() {
        esp_lcd_panel_io_i2c_config_t touch_io_config = {};
        bool is_tt21100 = false;

        if (i2c_master_probe(i2c_bus_, ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS, 100) == ESP_OK) {
            touch_io_config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
            ESP_LOGI(TAG, "Detected GT911 touch at 0x%02X", ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS);
        } else if (i2c_master_probe(i2c_bus_, ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP, 100) ==
                   ESP_OK) {
            touch_io_config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
            touch_io_config.dev_addr = ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP;
            ESP_LOGI(TAG, "Detected GT911 touch at 0x%02X",
                     ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP);
        } else if (i2c_master_probe(i2c_bus_, ESP_LCD_TOUCH_IO_I2C_TT21100_ADDRESS, 100) ==
                   ESP_OK) {
            touch_io_config = ESP_LCD_TOUCH_IO_I2C_TT21100_CONFIG();
            is_tt21100 = true;
            ESP_LOGI(TAG, "Detected TT21100 touch at 0x%02X", ESP_LCD_TOUCH_IO_I2C_TT21100_ADDRESS);
        } else {
            ESP_LOGW(TAG, "No supported touch controller detected");
            return;
        }

        esp_err_t err = esp_lcd_new_panel_io_i2c(i2c_bus_, &touch_io_config, &touch_io_);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Failed to create touch panel IO: %s", esp_err_to_name(err));
            return;
        }

        esp_lcd_touch_config_t touch_config = {};
        touch_config.x_max = DISPLAY_WIDTH;
        touch_config.y_max = DISPLAY_HEIGHT;
        touch_config.rst_gpio_num = GPIO_NUM_NC;
        touch_config.int_gpio_num = GPIO_NUM_3;
        touch_config.levels.reset = 0;
        touch_config.levels.interrupt = 0;
        touch_config.flags.mirror_x = is_tt21100;

        if (is_tt21100) {
            err = esp_lcd_touch_new_i2c_tt21100(touch_io_, &touch_config, &touch_);
        } else {
            err = esp_lcd_touch_new_i2c_gt911(touch_io_, &touch_config, &touch_);
        }
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Touch initialization failed: %s", esp_err_to_name(err));
            esp_lcd_panel_io_del(touch_io_);
            touch_io_ = nullptr;
            touch_ = nullptr;
            return;
        }

        static_cast<richui::RichUiDisplay*>(display_)->AttachTouch(touch_);
    }
#endif

    void InitializeIli9341Display() {
        esp_lcd_panel_io_handle_t panel_io = nullptr;
        esp_lcd_panel_handle_t panel = nullptr;

        // 液晶屏控制IO初始化
        ESP_LOGD(TAG, "Install panel IO");
        esp_lcd_panel_io_spi_config_t io_config = {};
        io_config.cs_gpio_num = GPIO_NUM_5;
        io_config.dc_gpio_num = GPIO_NUM_4;
        io_config.spi_mode = 0;
        io_config.pclk_hz = 40 * 1000 * 1000;
        io_config.trans_queue_depth = 10;
        io_config.lcd_cmd_bits = 8;
        io_config.lcd_param_bits = 8;
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI3_HOST, &io_config, &panel_io));

        // 初始化液晶屏驱动芯片
        ESP_LOGD(TAG, "Install LCD driver");
        const ili9341_vendor_config_t vendor_config = {
            .init_cmds = &vendor_specific_init[0],
            .init_cmds_size = sizeof(vendor_specific_init) / sizeof(ili9341_lcd_init_cmd_t),
        };

        esp_lcd_panel_dev_config_t panel_config = {};
        panel_config.reset_gpio_num = GPIO_NUM_48;
        panel_config.flags.reset_active_high = 1,
        panel_config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
        panel_config.bits_per_pixel = 16;
        panel_config.vendor_config = (void*)&vendor_config;
        ESP_ERROR_CHECK(esp_lcd_new_panel_ili9341(panel_io, &panel_config, &panel));

        esp_lcd_panel_reset(panel);
        esp_lcd_panel_init(panel);
        esp_lcd_panel_invert_color(panel, DISPLAY_BACKLIGHT_OUTPUT_INVERT);
        esp_lcd_panel_swap_xy(panel, DISPLAY_SWAP_XY);
        esp_lcd_panel_mirror(panel, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y);
        esp_lcd_panel_disp_on_off(panel, true);

#if CONFIG_USE_EMOTE_MESSAGE_STYLE
        display_ = new emote::EmoteDisplay(panel, panel_io, DISPLAY_WIDTH, DISPLAY_HEIGHT);
#elif CONFIG_ESP_BOX3_RICH_UI
        display_ = new richui::RichUiDisplay(panel_io, panel, DISPLAY_WIDTH, DISPLAY_HEIGHT,
                                             DISPLAY_OFFSET_X, DISPLAY_OFFSET_Y, DISPLAY_MIRROR_X,
                                             DISPLAY_MIRROR_Y, DISPLAY_SWAP_XY);
#else
        display_ = new SpiLcdDisplay(panel_io, panel, DISPLAY_WIDTH, DISPLAY_HEIGHT,
                                     DISPLAY_OFFSET_X, DISPLAY_OFFSET_Y, DISPLAY_MIRROR_X,
                                     DISPLAY_MIRROR_Y, DISPLAY_SWAP_XY);
#endif
    }

public:
    EspBox3Board() : boot_button_(BOOT_BUTTON_GPIO) {
        InitializeI2c();
        InitializeSpi();
        InitializeIli9341Display();
#if CONFIG_ESP_BOX3_RICH_UI && CONFIG_RICH_UI_TOUCH_ENABLE
        InitializeTouch();
#endif
        InitializeButtons();
        GetBacklight()->RestoreBrightness();

        // Run the bus scans here, after logging is up. Doing it inside
        // InitializeI2c() ran before the log buffer existed and the output was
        // silently dropped, which made it look like no device answered.
        ScanI2cBus();
        ScanDockI2cBus();
    }

    virtual AudioCodec* GetAudioCodec() override {
        static BoxAudioCodec audio_codec(
            i2c_bus_, AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE, AUDIO_I2S_GPIO_MCLK,
            AUDIO_I2S_GPIO_BCLK, AUDIO_I2S_GPIO_WS, AUDIO_I2S_GPIO_DOUT, AUDIO_I2S_GPIO_DIN,
            AUDIO_CODEC_PA_PIN, AUDIO_CODEC_ES8311_ADDR, AUDIO_CODEC_ES7210_ADDR,
            AUDIO_INPUT_REFERENCE);
        return &audio_codec;
    }

    virtual Display* GetDisplay() override { return display_; }

    // Diagnostic: sample the ADC1 pins that are not already used by audio or the
    // display, and report them as millivolts. The SENSOR base has an 18650 slot
    // but no I2C fuel gauge, so a battery divider (if present) can only be found
    // by comparing these readings with the battery installed and removed.
    std::string ProbeAdcPins() override {
        // ADC1 channels 0..9 map to GPIO1..GPIO10 on ESP32-S3. Pins already used
        // by audio/display/SD are still sampled: a divider reading on a shared pin
        // is informative too, and excluding them by guesswork risks missing the
        // one pin that actually carries the battery. GPIO3 is the touch interrupt
        // and swings with touch activity, so its reading is noisy by nature.
        static const int candidates[] = {1, 3, 10, 11, 12, 13, 14};
        adc_oneshot_unit_handle_t unit = nullptr;
        adc_oneshot_unit_init_cfg_t init_cfg = {};
        init_cfg.unit_id = ADC_UNIT_1;
        init_cfg.ulp_mode = ADC_ULP_MODE_DISABLE;
        if (adc_oneshot_new_unit(&init_cfg, &unit) != ESP_OK) {
            return "adc_unavailable";
        }
        adc_oneshot_chan_cfg_t chan_cfg = {};
        chan_cfg.atten = ADC_ATTEN_DB_12;
        chan_cfg.bitwidth = ADC_BITWIDTH_DEFAULT;

        std::string out;
        char item[32];
        for (int gpio : candidates) {
            const adc_channel_t channel = static_cast<adc_channel_t>(gpio);
            if (adc_oneshot_config_channel(unit, channel, &chan_cfg) != ESP_OK) {
                continue;
            }
            int raw = 0;
            if (adc_oneshot_read(unit, channel, &raw) != ESP_OK) {
                continue;
            }
            const int mv = static_cast<int>((static_cast<float>(raw) / 4095.0f) * 3100.0f);
            snprintf(item, sizeof(item), "%sGPIO%d=%d", out.empty() ? "" : ",", gpio, mv);
            out += item;
        }
        adc_oneshot_del_unit(unit);
        return out;
    }

    virtual Backlight* GetBacklight() override {
        static PwmBacklight backlight(DISPLAY_BACKLIGHT_PIN, DISPLAY_BACKLIGHT_OUTPUT_INVERT);
        return &backlight;
    }

#if CONFIG_ESP_BOX3_RICH_UI
    // 供 /radar 诊断端点使用：确认型号前，需要直接读寄存器来看哪些值会随
    // 人在不在而变化。没有底座时返回 nullptr，端点据此返回 "no radar"。
    virtual PresenceSensor* GetPresenceSensor() override { return dock_radar_.get(); }
#endif
};

DECLARE_BOARD(EspBox3Board);
