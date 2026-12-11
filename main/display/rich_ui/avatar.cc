#include "avatar.h"

#include "ui_theme.h"

#include <esp_random.h>

namespace richui {
namespace {

lv_obj_t* CreateObject(lv_obj_t* parent) {
    lv_obj_t* object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE);
    return object;
}

void SetPanel(lv_obj_t* object, uint32_t color, int radius) {
    lv_obj_set_style_bg_color(object, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(object, radius, 0);
    lv_obj_set_style_border_width(object, 0, 0);
    lv_obj_set_style_pad_all(object, 0, 0);
}

}  // namespace

AvatarWidget::~AvatarWidget() { Destroy(); }

int32_t AvatarWidget::Scaled(int value, float scale) { return static_cast<int32_t>(value * scale); }

void AvatarWidget::Create(lv_obj_t* parent, int x, int y, float scale) {
    Destroy();
    scale_ = scale;

    root_ = CreateObject(parent);
    lv_obj_set_pos(root_, x, y);
    lv_obj_set_size(root_, Scaled(150, scale_), Scaled(160, scale_));

    body_ = CreateObject(root_);
    lv_obj_set_pos(body_, Scaled(14, scale_), Scaled(105, scale_));
    lv_obj_set_size(body_, Scaled(88, scale_), Scaled(38, scale_));
    SetPanel(body_, kPanelRaised, Scaled(18, scale_));
    lv_obj_set_style_border_width(body_, 1, 0);
    lv_obj_set_style_border_color(body_, lv_color_hex(kPanelStroke), 0);

    head_ = CreateObject(root_);
    lv_obj_set_pos(head_, 0, Scaled(30, scale_));
    lv_obj_set_size(head_, Scaled(116, scale_), Scaled(88, scale_));
    SetPanel(head_, kPanelRaised, Scaled(30, scale_));
    lv_obj_set_style_border_width(head_, 2, 0);
    lv_obj_set_style_border_color(head_, lv_color_hex(kMint), 0);
    lv_obj_set_style_shadow_width(head_, Scaled(18, scale_), 0);
    lv_obj_set_style_shadow_color(head_, lv_color_hex(kMint), 0);
    lv_obj_set_style_shadow_opa(head_, LV_OPA_20, 0);

    antenna_ = CreateObject(root_);
    lv_obj_set_pos(antenna_, Scaled(54, scale_), Scaled(22, scale_));
    lv_obj_set_size(antenna_, Scaled(8, scale_), Scaled(8, scale_));
    SetPanel(antenna_, kMint, LV_RADIUS_CIRCLE);

    left_eye_ = CreateObject(head_);
    lv_obj_set_pos(left_eye_, Scaled(30, scale_), Scaled(30, scale_));
    lv_obj_set_size(left_eye_, Scaled(12, scale_), Scaled(16, scale_));
    SetPanel(left_eye_, kTextPrimary, Scaled(6, scale_));

    right_eye_ = CreateObject(head_);
    lv_obj_set_pos(right_eye_, Scaled(74, scale_), Scaled(30, scale_));
    lv_obj_set_size(right_eye_, Scaled(12, scale_), Scaled(16, scale_));
    SetPanel(right_eye_, kTextPrimary, Scaled(6, scale_));

    mouth_ = CreateObject(head_);
    lv_obj_set_size(mouth_, Scaled(34, scale_), Scaled(8, scale_));
    lv_obj_align(mouth_, LV_ALIGN_BOTTOM_MID, 0, Scaled(-16, scale_));
    SetPanel(mouth_, kMint, Scaled(4, scale_));

    lv_anim_init(&breathing_animation_);
    lv_anim_set_var(&breathing_animation_, head_);
    lv_anim_set_values(&breathing_animation_, -2, 2);
    lv_anim_set_duration(&breathing_animation_, 2200);
    lv_anim_set_playback_duration(&breathing_animation_, 2200);
    lv_anim_set_repeat_count(&breathing_animation_, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_exec_cb(&breathing_animation_, BreatheAnimationCallback);
    lv_anim_start(&breathing_animation_);

    blink_timer_ = lv_timer_create(BlinkTimerCallback, 3000, this);
    mouth_timer_ = lv_timer_create(MouthTimerCallback, 120, this);
    lv_timer_pause(mouth_timer_);
    ApplyMood();
}

void AvatarWidget::Destroy() {
    if (head_ != nullptr) {
        lv_anim_delete(head_, nullptr);
    }
    if (blink_timer_ != nullptr) {
        lv_timer_delete(blink_timer_);
        blink_timer_ = nullptr;
    }
    if (mouth_timer_ != nullptr) {
        lv_timer_delete(mouth_timer_);
        mouth_timer_ = nullptr;
    }
    root_ = nullptr;
    body_ = nullptr;
    head_ = nullptr;
    left_eye_ = nullptr;
    right_eye_ = nullptr;
    mouth_ = nullptr;
    antenna_ = nullptr;
}

void AvatarWidget::SetMood(const std::string& emotion) {
    mood_ = emotion.empty() ? "neutral" : emotion;
    ApplyMood();
}

void AvatarWidget::ApplyMood() {
    if (left_eye_ == nullptr || right_eye_ == nullptr || mouth_ == nullptr) {
        return;
    }

    bool happy = mood_ == "happy" || mood_ == "laughing" || mood_ == "funny";
    bool sad = mood_ == "sad" || mood_ == "crying" || mood_ == "cancel";
    bool sleepy = mood_ == "sleepy";
    bool surprised = mood_ == "surprised" || mood_ == "shocked";

    int eye_height = sleepy ? 4 : (surprised ? 20 : 16);
    lv_obj_set_height(left_eye_, Scaled(eye_height, scale_));
    lv_obj_set_height(right_eye_, Scaled(eye_height, scale_));
    blinking_ = false;
    if (blink_timer_ != nullptr) {
        lv_timer_set_period(blink_timer_, sleepy ? 6000 : 3000);
    }

    int mouth_width = happy ? 42 : (thinking_ ? 20 : 34);
    int mouth_height = happy ? 12 : (thinking_ ? 6 : 8);
    lv_obj_set_width(mouth_, Scaled(mouth_width, scale_));
    lv_obj_set_height(mouth_, Scaled(mouth_height, scale_));
    uint32_t mouth_color = sad ? kCoral : (listening_ ? kIndigo : kMint);
    lv_obj_set_style_bg_color(mouth_, lv_color_hex(mouth_color), 0);
    if (antenna_ != nullptr) {
        lv_obj_set_style_bg_color(antenna_, lv_color_hex(listening_ ? kIndigo : kMint), 0);
    }
}

void AvatarWidget::SetSpeaking(bool speaking) {
    speaking_ = speaking;
    mouth_open_ = false;
    if (mouth_timer_ == nullptr) {
        return;
    }
    if (speaking_) {
        lv_timer_resume(mouth_timer_);
    } else {
        lv_timer_pause(mouth_timer_);
        ApplyMood();
    }
}

void AvatarWidget::SetListening(bool listening) {
    listening_ = listening;
    ApplyMood();
}

void AvatarWidget::SetThinking(bool thinking) {
    thinking_ = thinking;
    ApplyMood();
}

void AvatarWidget::SetEnabled(bool enabled) {
    enabled_ = enabled;
    if (root_ != nullptr) {
        if (enabled_) {
            lv_obj_remove_flag(root_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (blink_timer_ != nullptr) {
        if (enabled_) {
            lv_timer_resume(blink_timer_);
        } else {
            lv_timer_pause(blink_timer_);
        }
    }
    if (mouth_timer_ != nullptr) {
        if (enabled_ && speaking_) {
            lv_timer_resume(mouth_timer_);
        } else {
            lv_timer_pause(mouth_timer_);
        }
    }
}

void AvatarWidget::BlinkTimerCallback(lv_timer_t* timer) {
    auto* avatar = static_cast<AvatarWidget*>(lv_timer_get_user_data(timer));
    if (avatar == nullptr || !avatar->enabled_ || avatar->left_eye_ == nullptr) {
        return;
    }

    if (avatar->blinking_) {
        avatar->blinking_ = false;
        avatar->ApplyMood();
        lv_timer_set_period(timer, 3000);
    } else if ((esp_random() % 4) == 0) {
        avatar->blinking_ = true;
        lv_obj_set_height(avatar->left_eye_, Scaled(2, avatar->scale_));
        lv_obj_set_height(avatar->right_eye_, Scaled(2, avatar->scale_));
        lv_timer_set_period(timer, 120);
    }
}

void AvatarWidget::MouthTimerCallback(lv_timer_t* timer) {
    auto* avatar = static_cast<AvatarWidget*>(lv_timer_get_user_data(timer));
    if (avatar == nullptr || !avatar->enabled_ || !avatar->speaking_ || avatar->mouth_ == nullptr) {
        return;
    }
    avatar->mouth_open_ = !avatar->mouth_open_;
    lv_obj_set_height(avatar->mouth_, Scaled(avatar->mouth_open_ ? 16 : 7, avatar->scale_));
    lv_obj_set_style_bg_color(avatar->mouth_, lv_color_hex(avatar->mouth_open_ ? kIndigo : kMint),
                              0);
}

void AvatarWidget::BreatheAnimationCallback(void* object, int32_t value) {
    lv_obj_set_style_translate_y(static_cast<lv_obj_t*>(object), value, 0);
}

}  // namespace richui
