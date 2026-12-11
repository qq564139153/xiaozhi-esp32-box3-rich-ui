#pragma once

#include "lcd_display.h"
#include "ui_types.h"

#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <lvgl.h>

#include <memory>
#include <string>

namespace richui {

class RichUiDisplay : public SpiLcdDisplay {
public:
    RichUiDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel, int width,
                  int height, int offset_x, int offset_y, bool mirror_x, bool mirror_y,
                  bool swap_xy);
    ~RichUiDisplay() override;

    void SetupUI() override;
    void SetScene(UiScene scene) override;
    void SetTimeInfo(const UiTimeInfo& info) override;
    void SetWeatherInfo(const UiWeatherInfo& info) override;
    void SetActivationInfo(const UiActivationInfo& info) override;
    void SetUpgradeProgress(int percent, size_t bytes_per_sec) override;
    void SetNetworkInfo(const std::string& ssid, bool connected) override;
    void SetSpeakingActive(bool active) override;

    void SetStatus(const char* status) override;
    void ShowNotification(const char* notification, int duration_ms = 3000) override;
    void ShowNotification(const std::string& notification, int duration_ms = 3000) override;
    bool SetEmotion(const char* emotion) override;
    void SetChatMessage(const char* role, const char* content) override;
    void RemoveChatMessage(const char* role, const char* content) override;
    void ClearChatMessages() override;
    void UpdateStatusBar(bool update_all = false) override;
    void SetPowerSaveMode(bool on) override;
    void SetTheme(Theme* theme) override;
    void SetPreviewImage(std::unique_ptr<LvglImage> image) override;
    void SetHideSubtitle(bool hide) override;

private:
    void BuildStatusBar();
    void BuildMainView();
    void BuildAmbientView();
    void BuildSystemView();
    void BuildToast();
    void BuildLowBatteryPopup();
    void BuildAvatar(lv_obj_t* parent);
    void ApplyScene();
    void ApplyFonts();
    void UpdateSubtitleLabels();
    void UpdateAmbientLabels();
    void UpdateSystemLabels();
    lv_obj_t* CreateLayer(lv_obj_t* parent);
    lv_obj_t* CreateLabel(lv_obj_t* parent, uint32_t color);
    void SetSceneTitle(const char* title, const char* detail, const char* hint);

    lv_obj_t* root_ = nullptr;
    lv_obj_t* main_view_ = nullptr;
    lv_obj_t* ambient_view_ = nullptr;
    lv_obj_t* system_view_ = nullptr;
    lv_obj_t* status_bar_ = nullptr;
    lv_obj_t* toast_ = nullptr;

    lv_obj_t* avatar_body_ = nullptr;
    lv_obj_t* avatar_head_ = nullptr;
    lv_obj_t* avatar_left_eye_ = nullptr;
    lv_obj_t* avatar_right_eye_ = nullptr;
    lv_obj_t* avatar_mouth_ = nullptr;

    lv_obj_t* main_title_label_ = nullptr;
    lv_obj_t* main_detail_label_ = nullptr;
    lv_obj_t* main_hint_label_ = nullptr;
    lv_obj_t* subtitle_box_ = nullptr;
    lv_obj_t* user_text_label_ = nullptr;
    lv_obj_t* assistant_text_label_ = nullptr;

    lv_obj_t* ambient_clock_label_ = nullptr;
    lv_obj_t* ambient_date_label_ = nullptr;
    lv_obj_t* ambient_city_label_ = nullptr;
    lv_obj_t* ambient_weather_label_ = nullptr;
    lv_obj_t* ambient_range_label_ = nullptr;
    lv_obj_t* ambient_mini_avatar_ = nullptr;

    lv_obj_t* system_icon_label_ = nullptr;
    lv_obj_t* system_title_label_ = nullptr;
    lv_obj_t* system_message_label_ = nullptr;
    lv_obj_t* system_code_label_ = nullptr;
    lv_obj_t* system_progress_ = nullptr;
    lv_obj_t* system_progress_label_ = nullptr;

    UiScene scene_ = UiScene::kBoot;
    UiTimeInfo time_;
    UiWeatherInfo weather_;
    UiActivationInfo activation_;
    std::string status_text_;
    std::string notification_text_;
    std::string user_text_;
    std::string assistant_text_;
    std::string emotion_ = "neutral";
    std::string network_ssid_;
    bool network_connected_ = false;
    bool speaking_active_ = false;
    bool subtitle_hidden_ = false;
    int upgrade_percent_ = -1;
    size_t upgrade_speed_ = 0;
};

}  // namespace richui
