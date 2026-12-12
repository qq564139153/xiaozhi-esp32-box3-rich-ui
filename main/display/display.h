#ifndef DISPLAY_H
#define DISPLAY_H

#include "emoji_collection.h"
#include "text_glyph.h"
#include "ui_types.h"

#ifndef CONFIG_USE_EMOTE_MESSAGE_STYLE
#define HAVE_LVGL 1
#include <lvgl.h>
#endif

#include <esp_log.h>
#include <esp_pm.h>
#include <esp_timer.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class LvglFont;
class LvglImage;

// A synthetic pointer sample used to exercise gestures without a finger.
// See Display::InjectTouchGesture().
struct UiTouchPoint {
    int x = 0;
    int y = 0;
};

class Theme {
public:
    Theme(const std::string& name) : name_(name) {}
    virtual ~Theme() = default;

    inline std::string name() const { return name_; }
    virtual std::shared_ptr<LvglFont> GetTextFont() const { return nullptr; }

private:
    std::string name_;
};

class Display {
public:
    Display();
    virtual ~Display();

    virtual void SetStatus(const char* status);
    virtual void ShowNotification(const char* notification, int duration_ms = 3000);
    virtual void ShowNotification(const std::string& notification, int duration_ms = 3000);
    // Returns true when the requested emotion was accepted and set in the rendering
    // system. False means invalid input, a missing resource, an uninitialised display, or
    // an unsupported operation. For asynchronous displays, true does not promise that the
    // physical refresh has already completed. Callers are free to ignore the result.
    virtual bool SetEmotion(const char* emotion);
    virtual void SetChatMessage(const char* role, const char* content);
    virtual void SetScene(UiScene scene) { (void)scene; }
    virtual void SetTimeInfo(const UiTimeInfo& info) { (void)info; }
    virtual void SetWeatherInfo(const UiWeatherInfo& info) { (void)info; }
    virtual void SetActivationInfo(const UiActivationInfo& info) { (void)info; }
    virtual void SetUpgradeProgress(int percent, size_t bytes_per_sec) {
        (void)percent;
        (void)bytes_per_sec;
    }
    virtual void SetNetworkInfo(const std::string& ssid, bool connected) {
        (void)ssid;
        (void)connected;
    }
    virtual void SetSpeakingActive(bool active) { (void)active; }
    // 雷达当前是否判定「有人」。支持状态栏图标的界面可重写；默认忽略。
    virtual void SetPresenceDetected(bool present) { (void)present; }
    // 由雷达触发的通知（如到来问候）。支持徽标的界面会在通知底部画雷达图标；
    // 默认退化为普通通知，保证没有该能力的界面仍能显示文字。
    virtual void ShowRadarNotification(const char* notification, int duration_ms = 3000) {
        ShowNotification(notification, duration_ms);
    }
    // Remove a matching message without clearing newer content, when supported.
    virtual void RemoveChatMessage(const char* role, const char* content) {}
    virtual void ClearChatMessages();
    virtual void SetTheme(Theme* theme);
    virtual Theme* GetTheme() { return current_theme_; }
    virtual void UpdateStatusBar(bool update_all = false);
    virtual void SetPowerSaveMode(bool on);
    virtual bool AddTextGlyphs(const std::vector<TextGlyph>& glyphs, uint8_t bpp) { return false; }
    virtual void ClearTextGlyphs() {}
    virtual void SetEmojiCollection(std::shared_ptr<EmojiCollection>) {}
    virtual void SetupUI() { setup_ui_called_ = true; }
    virtual bool IsMonochrome() const { return false; }
    virtual bool SupportsGuiOperations() const { return false; }
    virtual void SetHideSubtitle(bool hide) { (void)hide; }
    virtual bool InsertAnimDialog(const char* name, uint32_t duration_ms) {
        (void)name;
        (void)duration_ms;
        return false;
    }
    virtual bool MountAssets(const char* partition_label) {
        (void)partition_label;
        return false;
    }
    virtual void UnmountAssets() {}
    virtual bool GetAssetData(const std::string& name, const uint8_t*& data, size_t& size) {
        (void)name;
        (void)data;
        (void)size;
        return false;
    }
    virtual void LoadAssets() {}
    virtual void SetPreviewImage(std::unique_ptr<LvglImage> image);
    virtual bool SetTextFont(std::shared_ptr<LvglFont> text_font) {
        (void)text_font;
        return false;
    }
    virtual bool SnapshotToJpeg(std::string& jpeg_data, int quality = 80) {
        (void)jpeg_data;
        (void)quality;
        return false;
    }

    // Replays a pointer path through the real LVGL input path. Used by the
    // local validation endpoints so gestures can be driven from the host.
    // Returns false when the display cannot synthesise input.
    virtual bool InjectTouchGesture(const std::vector<UiTouchPoint>& points, int step_delay_ms,
                                    int hold_ms) {
        (void)points;
        (void)step_delay_ms;
        (void)hold_ms;
        return false;
    }

    // A short human-readable description of what the UI is currently showing,
    // returned by the /state endpoint. Empty when unsupported.
    virtual std::string DescribeUiState() const { return std::string(); }

    inline int width() const { return width_; }
    inline int height() const { return height_; }
    inline bool IsSetupUICalled() const { return setup_ui_called_; }

protected:
    int width_ = 0;
    int height_ = 0;
    bool setup_ui_called_ = false;  // Track if SetupUI() has been called

    Theme* current_theme_ = nullptr;

    friend class DisplayLockGuard;
    virtual bool Lock(int timeout_ms = 0) = 0;
    virtual void Unlock() = 0;
};

class DisplayLockGuard {
public:
    explicit DisplayLockGuard(Display* display)
        : display_(display), locked_(display_->Lock(30000)) {
        if (!locked_) {
            ESP_LOGE("Display", "Failed to lock display");
        }
    }
    ~DisplayLockGuard() {
        if (locked_) {
            display_->Unlock();
        }
    }

    DisplayLockGuard(const DisplayLockGuard&) = delete;
    DisplayLockGuard& operator=(const DisplayLockGuard&) = delete;

    explicit operator bool() const { return locked_; }

private:
    Display* display_;
    bool locked_;
};

class NoDisplay : public Display {
private:
    virtual bool Lock(int timeout_ms = 0) override { return true; }
    virtual void Unlock() override {}
};

#endif
