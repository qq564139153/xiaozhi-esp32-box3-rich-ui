#pragma once

#include <lvgl.h>

#include <string>

namespace richui {

class AvatarWidget {
public:
    AvatarWidget() = default;
    ~AvatarWidget();

    void Create(lv_obj_t* parent, int x, int y, float scale = 1.0f);
    void Destroy();
    void SetMood(const std::string& emotion);
    void SetSpeaking(bool speaking);
    void SetListening(bool listening);
    void SetThinking(bool thinking);
    void SetEnabled(bool enabled);
    lv_obj_t* root() const { return root_; }

private:
    static void BlinkTimerCallback(lv_timer_t* timer);
    static void MouthTimerCallback(lv_timer_t* timer);
    static void BreatheAnimationCallback(void* object, int32_t value);
    static int32_t Scaled(int value, float scale);
    void ResetTimers();
    void ApplyMood();

    lv_obj_t* root_ = nullptr;
    lv_obj_t* body_ = nullptr;
    lv_obj_t* head_ = nullptr;
    lv_obj_t* left_eye_ = nullptr;
    lv_obj_t* right_eye_ = nullptr;
    lv_obj_t* mouth_ = nullptr;
    lv_obj_t* antenna_ = nullptr;
    lv_timer_t* blink_timer_ = nullptr;
    lv_timer_t* mouth_timer_ = nullptr;
    lv_anim_t breathing_animation_{};
    std::string mood_ = "neutral";
    bool speaking_ = false;
    bool listening_ = false;
    bool thinking_ = false;
    bool enabled_ = true;
    bool blinking_ = false;
    bool mouth_open_ = false;
    float scale_ = 1.0f;
};

}  // namespace richui
