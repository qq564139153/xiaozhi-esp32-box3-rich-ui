#include "avatar.h"

#include "avatar_config.h"
#include "ui_theme.h"

#include <esp_random.h>

#include <algorithm>

namespace richui {
namespace {

// Base geometry in a 150x180 space, multiplied by the widget scale at creation.
//
// The vertical budget is: tuft (0..18), head (20..124), body (128..160),
// legs/feet (160..180). Keeping the tuft inside the box matters -- an earlier
// version drew it at a negative y and it landed on the status bar.
constexpr int kBaseWidth = 150;
constexpr int kBaseHeight = 180;

constexpr int kHeadX = 17;
constexpr int kHeadY = 20;
constexpr int kHeadW = 116;
constexpr int kHeadH = 104;

constexpr int kVisorX = 12;
constexpr int kVisorY = 20;
constexpr int kVisorW = 92;
constexpr int kVisorH = 60;

constexpr int kEyeW = 20;
constexpr int kEyeH = 28;
constexpr int kEyeLeftX = 12;
constexpr int kEyeRightX = 60;
constexpr int kEyeCenterY = 18;

constexpr int kMouthY = 44;

constexpr int kBodyX = 33;
constexpr int kBodyY = 124;
constexpr int kBodyW = 84;
constexpr int kBodyH = 36;

// Limbs. Arms hang off the body's sides; legs sit under it. Sized generously:
// on a 320x240 panel anything thinner than ~10 px disappears, and the limbs are
// what make the character read as a little friend rather than a status icon.
constexpr int kArmW = 13;
constexpr int kArmH = 34;
constexpr int kArmLeftX = 18;
constexpr int kArmRightX = 119;
constexpr int kArmY = 126;
constexpr int kHandSize = 17;

constexpr int kLegW = 13;
constexpr int kLegH = 14;
constexpr int kLegLeftX = 45;
constexpr int kLegRightX = 92;
constexpr int kLegY = 158;
constexpr int kFootW = 21;
constexpr int kFootH = 11;

// Tuft.
constexpr int kTuftStemW = 4;
constexpr int kTuftStemH = 14;
constexpr int kTuftBallSize = 14;

// Animation timing in 100 ms ticks.
constexpr int kBlinkIntervalMin = 25;  // 2.5 s
constexpr int kBlinkIntervalMax = 55;  // 5.5 s
constexpr int kBlinkDuration = 2;
constexpr int kIdleGestureMin = 60;   // 6 s
constexpr int kIdleGestureMax = 140;  // 14 s
constexpr int kTouchFeedbackTicks = 6;

lv_obj_t* CreateObject(lv_obj_t* parent) {
    lv_obj_t* object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE);
    return object;
}

void SetPanel(lv_obj_t* object, uint32_t color, int radius, lv_opa_t opacity = LV_OPA_COVER) {
    lv_obj_set_style_bg_color(object, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(object, opacity, 0);
    lv_obj_set_style_radius(object, radius, 0);
    lv_obj_set_style_border_width(object, 0, 0);
    lv_obj_set_style_pad_all(object, 0, 0);
}

int RandomRange(int low, int high) {
    if (high <= low) {
        return low;
    }
    return low + static_cast<int>(esp_random() % static_cast<uint32_t>(high - low + 1));
}

}  // namespace

AvatarWidget::~AvatarWidget() { Destroy(); }

int32_t AvatarWidget::Scaled(int value, float scale) { return static_cast<int32_t>(value * scale); }

void AvatarWidget::HeadBounds(int& x, int& y, int& w, int& h) const {
    // Derived from the constants, in screen coordinates. Reading the live object
    // position would return 0 before the first layout pass, and the head is
    // mid-bob most of the time -- a halo that followed the breathing would jitter.
    x = origin_x_ + Scaled(kHeadX, scale_);
    y = origin_y_ + Scaled(kHeadY, scale_);
    w = Scaled(kHeadW, scale_);
    h = Scaled(kHeadH, scale_);
}

int AvatarWidget::HeadCornerRadius() const { return Scaled(avatar_cfg::HeadRadius(), scale_); }

void AvatarWidget::Create(lv_obj_t* parent, int x, int y, float scale) {
    Destroy();
    scale_ = scale;
    origin_x_ = x;
    origin_y_ = y;
    mood_ = "neutral";
    speaking_ = listening_ = thinking_ = false;
    blinking_ = false;
    mouth_open_ = false;
    tick_count_ = 0;
    next_blink_tick_ = RandomRange(kBlinkIntervalMin, kBlinkIntervalMax);
    blink_end_tick_ = -1;
    gesture_until_tick_ = -1;
    next_gesture_tick_ = RandomRange(kIdleGestureMin, kIdleGestureMax);
    gesture_kind_ = 0;

    root_ = CreateObject(parent);
    lv_obj_set_pos(root_, x, y);
    lv_obj_set_size(root_, Scaled(kBaseWidth, scale_), Scaled(kBaseHeight, scale_));

    BuildLimbs();
    BuildBody();
    BuildFace();
    BuildTuft();

    // A slow whole-head bob. Amplitude is deliberately small: at 10 fps a large
    // bob reads as jitter rather than breathing.
    lv_anim_init(&breathing_animation_);
    lv_anim_set_var(&breathing_animation_, head_);
    lv_anim_set_values(&breathing_animation_, Scaled(-2, scale_), Scaled(2, scale_));
    lv_anim_set_duration(&breathing_animation_, 2600);
    lv_anim_set_playback_duration(&breathing_animation_, 2600);
    lv_anim_set_repeat_count(&breathing_animation_, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_exec_cb(&breathing_animation_, BreatheCallback);
    lv_anim_set_path_cb(&breathing_animation_, lv_anim_path_ease_in_out);
    lv_anim_start(&breathing_animation_);

    ApplyMood();
}

void AvatarWidget::BuildLimbs() {
    // Arms first so the body draws over their shoulders.
    left_arm_ = CreateObject(root_);
    lv_obj_set_pos(left_arm_, Scaled(kArmLeftX, scale_), Scaled(kArmY, scale_));
    lv_obj_set_size(left_arm_, Scaled(kArmW, scale_), Scaled(kArmH, scale_));
    SetPanel(left_arm_, kPanelRaised, Scaled(5, scale_));
    lv_obj_set_style_border_width(left_arm_, 1, 0);
    lv_obj_set_style_border_color(left_arm_, lv_color_hex(kPanelStroke), 0);

    left_hand_ = CreateObject(left_arm_);
    lv_obj_set_size(left_hand_, Scaled(kHandSize, scale_), Scaled(kHandSize, scale_));
    lv_obj_align(left_hand_, LV_ALIGN_BOTTOM_MID, 0, Scaled(2, scale_));
    SetPanel(left_hand_, avatar_cfg::kPrimary, LV_RADIUS_CIRCLE);

    right_arm_ = CreateObject(root_);
    lv_obj_set_pos(right_arm_, Scaled(kArmRightX, scale_), Scaled(kArmY, scale_));
    lv_obj_set_size(right_arm_, Scaled(kArmW, scale_), Scaled(kArmH, scale_));
    SetPanel(right_arm_, kPanelRaised, Scaled(5, scale_));
    lv_obj_set_style_border_width(right_arm_, 1, 0);
    lv_obj_set_style_border_color(right_arm_, lv_color_hex(kPanelStroke), 0);

    right_hand_ = CreateObject(right_arm_);
    lv_obj_set_size(right_hand_, Scaled(kHandSize, scale_), Scaled(kHandSize, scale_));
    lv_obj_align(right_hand_, LV_ALIGN_BOTTOM_MID, 0, Scaled(2, scale_));
    SetPanel(right_hand_, avatar_cfg::kPrimary, LV_RADIUS_CIRCLE);

    left_leg_ = CreateObject(root_);
    lv_obj_set_pos(left_leg_, Scaled(kLegLeftX, scale_), Scaled(kLegY, scale_));
    lv_obj_set_size(left_leg_, Scaled(kLegW, scale_), Scaled(kLegH, scale_));
    SetPanel(left_leg_, kPanelStroke, Scaled(4, scale_));

    left_foot_ = CreateObject(left_leg_);
    lv_obj_set_size(left_foot_, Scaled(kFootW, scale_), Scaled(kFootH, scale_));
    lv_obj_align(left_foot_, LV_ALIGN_BOTTOM_MID, 0, Scaled(3, scale_));
    SetPanel(left_foot_, avatar_cfg::kPrimary, Scaled(4, scale_));

    right_leg_ = CreateObject(root_);
    lv_obj_set_pos(right_leg_, Scaled(kLegRightX, scale_), Scaled(kLegY, scale_));
    lv_obj_set_size(right_leg_, Scaled(kLegW, scale_), Scaled(kLegH, scale_));
    SetPanel(right_leg_, kPanelStroke, Scaled(4, scale_));

    right_foot_ = CreateObject(right_leg_);
    lv_obj_set_size(right_foot_, Scaled(kFootW, scale_), Scaled(kFootH, scale_));
    lv_obj_align(right_foot_, LV_ALIGN_BOTTOM_MID, 0, Scaled(3, scale_));
    SetPanel(right_foot_, avatar_cfg::kPrimary, Scaled(4, scale_));
}

void AvatarWidget::BuildBody() {
    body_ = CreateObject(root_);
    lv_obj_set_pos(body_, Scaled(kBodyX, scale_), Scaled(kBodyY, scale_));
    lv_obj_set_size(body_, Scaled(kBodyW, scale_), Scaled(kBodyH, scale_));
    SetPanel(body_, kPanelRaised, Scaled(18, scale_));
    lv_obj_set_style_border_width(body_, 1, 0);
    lv_obj_set_style_border_color(body_, lv_color_hex(kPanelStroke), 0);

    scarf_ = CreateObject(body_);
    lv_obj_set_pos(scarf_, Scaled(-6, scale_), Scaled(-6, scale_));
    lv_obj_set_size(scarf_, Scaled(kBodyW + 12, scale_), Scaled(6, scale_));
    SetPanel(scarf_, avatar_cfg::kAccent, Scaled(3, scale_));

    if (avatar_cfg::kChestLight) {
        chest_light_ = CreateObject(body_);
        lv_obj_set_size(chest_light_, Scaled(9, scale_), Scaled(9, scale_));
        lv_obj_align(chest_light_, LV_ALIGN_CENTER, 0, 0);
        SetPanel(chest_light_, avatar_cfg::kPrimary, LV_RADIUS_CIRCLE);
    }
}

void AvatarWidget::BuildFace() {
    head_ = CreateObject(root_);
    lv_obj_set_pos(head_, Scaled(kHeadX, scale_), Scaled(kHeadY, scale_));
    lv_obj_set_size(head_, Scaled(kHeadW, scale_), Scaled(kHeadH, scale_));
    SetPanel(head_, kPanelRaised, Scaled(avatar_cfg::HeadRadius(), scale_));
    lv_obj_set_style_border_width(head_, 2, 0);
    lv_obj_set_style_border_color(head_, lv_color_hex(avatar_cfg::kPrimary), 0);
    lv_obj_set_style_shadow_width(head_, Scaled(16, scale_), 0);
    lv_obj_set_style_shadow_color(head_, lv_color_hex(avatar_cfg::kPrimary), 0);
    lv_obj_set_style_shadow_opa(head_, LV_OPA_20, 0);

    if (avatar_cfg::kVisor) {
        visor_ = CreateObject(head_);
        lv_obj_set_pos(visor_, Scaled(kVisorX, scale_), Scaled(kVisorY, scale_));
        lv_obj_set_size(visor_, Scaled(kVisorW, scale_), Scaled(kVisorH, scale_));
        SetPanel(visor_, kAvatarMask, Scaled(26, scale_));
    }
    lv_obj_t* face = visor_ != nullptr ? visor_ : head_;

    const int eye_h =
        avatar_cfg::kEye == avatar_cfg::Eye::kArc ? Scaled(11, scale_) : Scaled(kEyeH, scale_);
    const int eye_radius =
        avatar_cfg::kEye == avatar_cfg::Eye::kOval ? LV_RADIUS_CIRCLE : Scaled(9, scale_);
    const int eye_y = Scaled(kEyeCenterY, scale_) - eye_h / 2;

    left_eye_ = CreateObject(face);
    lv_obj_set_pos(left_eye_, Scaled(kEyeLeftX, scale_), eye_y);
    lv_obj_set_size(left_eye_, Scaled(kEyeW, scale_), eye_h);
    SetPanel(left_eye_, avatar_cfg::kPrimary, eye_radius);
    lv_obj_set_style_shadow_width(left_eye_, Scaled(10, scale_), 0);
    lv_obj_set_style_shadow_color(left_eye_, lv_color_hex(avatar_cfg::kPrimary), 0);
    lv_obj_set_style_shadow_opa(left_eye_, LV_OPA_50, 0);

    right_eye_ = CreateObject(face);
    lv_obj_set_pos(right_eye_, Scaled(kEyeRightX, scale_), eye_y);
    lv_obj_set_size(right_eye_, Scaled(kEyeW, scale_), eye_h);
    SetPanel(right_eye_, avatar_cfg::kPrimary, eye_radius);
    lv_obj_set_style_shadow_width(right_eye_, Scaled(10, scale_), 0);
    lv_obj_set_style_shadow_color(right_eye_, lv_color_hex(avatar_cfg::kPrimary), 0);
    lv_obj_set_style_shadow_opa(right_eye_, LV_OPA_50, 0);

    // Highlights are what make the eyes look alive rather than painted on.
    left_highlight_ = CreateObject(left_eye_);
    lv_obj_set_pos(left_highlight_, Scaled(5, scale_), Scaled(5, scale_));
    lv_obj_set_size(left_highlight_, Scaled(6, scale_), Scaled(8, scale_));
    SetPanel(left_highlight_, 0xFFFFFF, Scaled(3, scale_), LV_OPA_70);

    right_highlight_ = CreateObject(right_eye_);
    lv_obj_set_pos(right_highlight_, Scaled(5, scale_), Scaled(5, scale_));
    lv_obj_set_size(right_highlight_, Scaled(6, scale_), Scaled(8, scale_));
    SetPanel(right_highlight_, 0xFFFFFF, Scaled(3, scale_), LV_OPA_70);

    // Brows sit just above the visor and carry most of the expression. A single
    // pair of 14x3 bars, tilted, reads as happy/sad/angry at this size.
    left_brow_ = CreateObject(head_);
    lv_obj_set_size(left_brow_, Scaled(16, scale_), Scaled(3, scale_));
    lv_obj_set_pos(left_brow_, Scaled(kVisorX + 6, scale_), Scaled(kVisorY - 5, scale_));
    SetPanel(left_brow_, avatar_cfg::kPrimary, Scaled(2, scale_), LV_OPA_70);

    right_brow_ = CreateObject(head_);
    lv_obj_set_size(right_brow_, Scaled(16, scale_), Scaled(3, scale_));
    lv_obj_set_pos(right_brow_, Scaled(kVisorX + kVisorW - 22, scale_),
                   Scaled(kVisorY - 5, scale_));
    SetPanel(right_brow_, avatar_cfg::kPrimary, Scaled(2, scale_), LV_OPA_70);

    mouth_ = CreateObject(face);
    lv_obj_set_size(mouth_, Scaled(36, scale_), Scaled(9, scale_));
    lv_obj_set_pos(mouth_, Scaled((kVisorW - 36) / 2, scale_), Scaled(kMouthY, scale_));
    SetPanel(mouth_, avatar_cfg::kPrimary, Scaled(4, scale_));

    // A single continuous smile line: one lv_line following a parabola, with
    // round caps. lv_arc was rejected (its indicator sweeps from the arc centre)
    // and so was a row of dots (read as "..." on the device, not a smile).
    // lv_line_set_points keeps the array address, so smile_points_ is a member
    // that lives as long as the widget.
    smile_line_ = lv_line_create(face);
    lv_obj_remove_style_all(smile_line_);
    lv_obj_remove_flag(smile_line_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(smile_line_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_line_width(smile_line_, Scaled(3, scale_), 0);
    lv_obj_set_style_line_rounded(smile_line_, true, 0);
    lv_obj_set_style_line_color(smile_line_, lv_color_hex(avatar_cfg::kPrimary), 0);
    lv_line_set_points_mutable(smile_line_, smile_points_.data(), smile_points_.size());
    lv_obj_add_flag(smile_line_, LV_OBJ_FLAG_HIDDEN);

    if (avatar_cfg::kBlush) {
        left_blush_ = CreateObject(head_);
        lv_obj_set_pos(left_blush_, Scaled(12, scale_), Scaled(kVisorY + kVisorH + 2, scale_));
        lv_obj_set_size(left_blush_, Scaled(12, scale_), Scaled(7, scale_));
        SetPanel(left_blush_, kAvatarBlush, Scaled(3, scale_), LV_OPA_50);

        right_blush_ = CreateObject(head_);
        lv_obj_set_pos(right_blush_, Scaled(kHeadW - 24, scale_),
                       Scaled(kVisorY + kVisorH + 2, scale_));
        lv_obj_set_size(right_blush_, Scaled(12, scale_), Scaled(7, scale_));
        SetPanel(right_blush_, kAvatarBlush, Scaled(3, scale_), LV_OPA_50);
    }
}

void AvatarWidget::BuildTuft() {
    // The "小啾啾": a thin stem with a ball on top, both above the head. It is
    // the cheapest way to give the character a readable silhouette, and it is
    // animated in Tick() so it wobbles even when the robot is idle.
    tuft_stem_ = CreateObject(root_);
    lv_obj_set_size(tuft_stem_, Scaled(kTuftStemW, scale_), Scaled(kTuftStemH, scale_));
    lv_obj_set_pos(tuft_stem_, Scaled(kHeadX + kHeadW / 2 - 1, scale_),
                   Scaled(kHeadY - kTuftStemH + 2, scale_));
    SetPanel(tuft_stem_, kAvatarRod, Scaled(2, scale_));

    tuft_ball_ = CreateObject(root_);
    lv_obj_set_size(tuft_ball_, Scaled(kTuftBallSize, scale_), Scaled(kTuftBallSize, scale_));
    lv_obj_set_pos(tuft_ball_, Scaled(kHeadX + kHeadW / 2 - kTuftBallSize / 2, scale_),
                   Scaled(kHeadY - kTuftStemH - 6, scale_));
    SetPanel(tuft_ball_, 0xF472B6, LV_RADIUS_CIRCLE);
    lv_obj_set_style_shadow_width(tuft_ball_, Scaled(12, scale_), 0);
    lv_obj_set_style_shadow_color(tuft_ball_, lv_color_hex(0xF472B6), 0);
    lv_obj_set_style_shadow_opa(tuft_ball_, LV_OPA_60, 0);
}

void AvatarWidget::Destroy() {
    if (head_ != nullptr) {
        lv_anim_delete(head_, nullptr);
    }
    root_ = nullptr;
    left_arm_ = right_arm_ = left_hand_ = right_hand_ = nullptr;
    left_leg_ = right_leg_ = left_foot_ = right_foot_ = nullptr;
    body_ = scarf_ = chest_light_ = nullptr;
    head_ = visor_ = nullptr;
    left_eye_ = right_eye_ = left_highlight_ = right_highlight_ = nullptr;
    left_brow_ = right_brow_ = mouth_ = nullptr;
    smile_line_ = nullptr;
    left_blush_ = right_blush_ = nullptr;
    tuft_stem_ = tuft_ball_ = nullptr;
}

void AvatarWidget::ApplyEyeShape(int left_height, int right_height) {
    if (left_eye_ == nullptr || right_eye_ == nullptr) {
        return;
    }
    const int left_h = std::max(2, static_cast<int>(Scaled(left_height, scale_)));
    const int right_h = std::max(2, static_cast<int>(Scaled(right_height, scale_)));
    lv_obj_set_height(left_eye_, left_h);
    lv_obj_set_height(right_eye_, right_h);

    // Both eyes keep a FIXED top-left anchor (set once in BuildFace) and are
    // vertically centred purely with translate. Mixing set_y() here with
    // translate_y() in ApplyEyeLook() made the two eyes drift apart: whichever
    // call ran last won, and because the eye heights differ per mood the pair
    // ended up at different offsets -- which is what made the face look crooked.
    const int anchor_y = Scaled(kEyeCenterY, scale_);
    lv_obj_set_y(left_eye_, anchor_y - Scaled(kEyeH, scale_) / 2);
    lv_obj_set_y(right_eye_, anchor_y - Scaled(kEyeH, scale_) / 2);
    const int left_shift = (Scaled(kEyeH, scale_) - left_h) / 2;
    const int right_shift = (Scaled(kEyeH, scale_) - right_h) / 2;
    lv_obj_set_style_translate_y(left_eye_, left_shift, 0);
    lv_obj_set_style_translate_y(right_eye_, right_shift, 0);

    const bool hide = left_height < 12 && right_height < 12;
    lv_obj_t* highlights[] = {left_highlight_, right_highlight_};
    for (lv_obj_t* highlight : highlights) {
        if (highlight == nullptr) {
            continue;
        }
        if (hide) {
            lv_obj_add_flag(highlight, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(highlight, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void AvatarWidget::ApplyEyeLook(int dx, int dy) {
    // Gaze is applied only as a horizontal offset. Vertical gaze was previously
    // done with translate_y, which collided with the vertical centring above and
    // is why the eyes sat at different heights; the vertical component is folded
    // into ApplyEyeShape() instead.
    if (left_eye_ == nullptr || right_eye_ == nullptr) {
        return;
    }
    const int offset_x = Scaled(std::clamp(dx, -5, 5), scale_);
    (void)dy;
    lv_obj_set_x(left_eye_, Scaled(kEyeLeftX, scale_) + offset_x);
    lv_obj_set_x(right_eye_, Scaled(kEyeRightX, scale_) + offset_x);
}

void AvatarWidget::ApplyMouth(uint32_t color, int width, int height) {
    if (mouth_ == nullptr) {
        return;
    }
    lv_obj_set_width(mouth_, Scaled(width, scale_));
    lv_obj_set_height(mouth_, Scaled(height, scale_));
    lv_obj_set_x(mouth_, Scaled((kVisorW - width) / 2, scale_));
    lv_obj_set_style_bg_color(mouth_, lv_color_hex(color), 0);
}

void AvatarWidget::SetSmileCurve(bool enabled, uint32_t color, int width, int curve) {
    if (smile_line_ == nullptr) {
        return;
    }
    if (!enabled) {
        lv_obj_add_flag(smile_line_, LV_OBJ_FLAG_HIDDEN);
        if (mouth_ != nullptr) {
            lv_obj_remove_flag(mouth_, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }
    if (mouth_ != nullptr) {
        lv_obj_add_flag(mouth_, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_style_line_color(smile_line_, lv_color_hex(color), 0);

    // One continuous parabola: +y is DOWN, so the centre must be LOWER (larger
    // y) than the ends. A single rounded lv_line reads as an elegant stroke at
    // every scale, and because the same method is called by all three pages
    // (standby / conversation / ambient) the smile is identical everywhere.
    const int span = std::max(18, width);
    const int depth = std::clamp(curve / 6, 3, 9);  // pixels the centre dips
    const int centre_x = kVisorW / 2;
    const int end_y = kMouthY;

    for (size_t i = 0; i < smile_points_.size(); ++i) {
        const float t = (smile_points_.size() == 1)
                            ? 0.0f
                            : (2.0f * i / static_cast<float>(smile_points_.size() - 1)) - 1.0f;
        const int x = centre_x + static_cast<int>(t * span / 2);
        const int y = end_y + static_cast<int>(depth * (1.0f - t * t));
        smile_points_[i].x = Scaled(x, scale_);
        smile_points_[i].y = Scaled(y, scale_);
    }
    lv_line_set_points_mutable(smile_line_, smile_points_.data(), smile_points_.size());
    lv_obj_remove_flag(smile_line_, LV_OBJ_FLAG_HIDDEN);
}

void AvatarWidget::ApplySmile(bool smile, int height) {
    // Smile moods are drawn by SetSmileCurve() as one continuous lv_line. This
    // function only styles the rectangular bar used by non-smile moods
    // (sad / angry / surprised / thinking), and keeps the two mutually
    // exclusive so a page can never show both a bar and a curve at once.
    if (mouth_ == nullptr) {
        return;
    }
    if (smile) {
        lv_obj_add_flag(mouth_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_set_style_radius(mouth_, Scaled(std::max(2, height / 2), scale_), 0);
        lv_obj_set_style_bg_opa(mouth_, LV_OPA_COVER, 0);
    }
}

void AvatarWidget::SetLimbAngles(int arm_left, int arm_right, int leg_left, int leg_right) {
    // LVGL rotates around the object centre, which for a short limb is close
    // enough to the joint to look right. Angles are in 0.1 degrees.
    const lv_obj_t* arms[] = {left_arm_, right_arm_};
    const int arm_angles[] = {arm_left, arm_right};
    for (int i = 0; i < 2; ++i) {
        if (arms[i] != nullptr) {
            lv_obj_set_style_transform_rotation(const_cast<lv_obj_t*>(arms[i]), arm_angles[i], 0);
            lv_obj_set_style_transform_pivot_x(const_cast<lv_obj_t*>(arms[i]),
                                               Scaled(kArmW / 2, scale_), 0);
            lv_obj_set_style_transform_pivot_y(const_cast<lv_obj_t*>(arms[i]), 0, 0);
        }
    }
    const lv_obj_t* legs[] = {left_leg_, right_leg_};
    const int leg_angles[] = {leg_left, leg_right};
    for (int i = 0; i < 2; ++i) {
        if (legs[i] != nullptr) {
            lv_obj_set_style_transform_rotation(const_cast<lv_obj_t*>(legs[i]), leg_angles[i], 0);
            lv_obj_set_style_transform_pivot_x(const_cast<lv_obj_t*>(legs[i]),
                                               Scaled(kLegW / 2, scale_), 0);
            lv_obj_set_style_transform_pivot_y(const_cast<lv_obj_t*>(legs[i]), 0, 0);
        }
    }
}

void AvatarWidget::ResetGesture() {
    SetLimbAngles(0, 0, 0, 0);
    gesture_until_tick_ = -1;
}

void AvatarWidget::ApplyMood() {
    if (left_eye_ == nullptr || mouth_ == nullptr) {
        return;
    }
    blinking_ = false;
    blink_end_tick_ = -1;

    const bool happy =
        mood_ == "happy" || mood_ == "laughing" || mood_ == "funny" || mood_ == "loving";
    const bool sad = mood_ == "sad" || mood_ == "crying" || mood_ == "cancel";
    const bool angry = mood_ == "angry";
    const bool sleepy = mood_ == "sleepy";
    const bool surprised = mood_ == "surprised" || mood_ == "shocked";
    const bool confused = mood_ == "confused";
    const bool winking = mood_ == "winking";

    int eye_h = kEyeH;
    if (sleepy) {
        eye_h = 5;
    } else if (surprised) {
        eye_h = 32;
    } else if (happy || winking) {
        eye_h = 12;
    } else if (angry) {
        eye_h = 15;
    } else if (sad) {
        eye_h = 17;
    } else if (avatar_cfg::kEye == avatar_cfg::Eye::kArc) {
        eye_h = 12;
    }
    ApplyEyeShape(eye_h, winking ? 3 : (confused ? eye_h - 6 : eye_h));

    // Gaze direction is part of the expression: thinking looks up and away,
    // listening looks slightly toward the user, sad looks down. Without this the
    // face changes size but never seems to *look* anywhere.
    int look_x = 0;
    int look_y = 0;
    if (thinking_) {
        look_x = 4;
        look_y = -2;
    } else if (listening_) {
        look_x = 2;
        look_y = 0;
    } else if (sad) {
        look_x = -1;
        look_y = 2;
    } else if (surprised) {
        look_y = -1;
    } else if (angry) {
        look_x = 0;
        look_y = 1;
    } else if (happy) {
        look_y = -1;
    }
    ApplyEyeLook(look_x, look_y);

    // Brows carry most of the expression. They are deliberately NOT rotated:
    // LVGL's transform_rotation sign did not match the intuition twice in a row
    // on real hardware (the pair flipped between "friendly" and "worried"), and
    // a wrong sign turns a cute robot into a cross one. Height, length and
    // vertical offset are unambiguous and still give every mood a distinct face.
    //
    //   brow_lift  : how far the brow sits above the visor (px)
    //   brow_w     : length; short brows read as "raised / surprised"
    //   brow_inner : extra offset of the inner end, faked by shrinking from the
    //                inside so the brow appears to slant toward the nose.
    int brow_lift = 6;
    int brow_w = 16;
    int brow_left_x = kVisorX + 6;
    int brow_right_x = kVisorX + kVisorW - 22;
    if (happy) {
        brow_lift = 10;
        brow_w = 14;
    } else if (sad) {
        // Inner ends drop and the brows shorten from the outside: the classic
        // "worried" shape without needing rotation.
        brow_lift = 3;
        brow_w = 12;
        brow_left_x += 5;
        brow_right_x -= 5;
    } else if (angry) {
        brow_lift = 2;
        brow_w = 13;
        brow_left_x += 4;
        brow_right_x -= 4;
    } else if (surprised) {
        brow_lift = 13;
        brow_w = 11;
    } else if (thinking_) {
        brow_lift = 7;
        brow_w = 14;
    } else if (listening_) {
        brow_lift = 9;
        brow_w = 15;
    }

    if (left_brow_ != nullptr) {
        lv_obj_set_width(left_brow_, Scaled(brow_w, scale_));
        lv_obj_set_x(left_brow_, Scaled(brow_left_x, scale_));
        lv_obj_set_y(left_brow_, Scaled(kVisorY - brow_lift, scale_));
    }
    if (right_brow_ != nullptr) {
        lv_obj_set_width(right_brow_, Scaled(brow_w, scale_));
        lv_obj_set_x(right_brow_, Scaled(brow_right_x, scale_));
        lv_obj_set_y(right_brow_, Scaled(kVisorY - brow_lift, scale_));
    }
    if (left_brow_ != nullptr) {
        lv_obj_set_style_transform_rotation(left_brow_, 0, 0);
        lv_obj_set_y(left_brow_, Scaled(kVisorY - brow_lift, scale_));
    }
    if (right_brow_ != nullptr) {
        lv_obj_set_style_transform_rotation(right_brow_, 0, 0);
        lv_obj_set_y(right_brow_, Scaled(kVisorY - brow_lift, scale_));
    }

    uint32_t mouth_color = avatar_cfg::kPrimary;
    int mouth_w = 36;
    int mouth_h = 9;
    // When true, the mouth is drawn as a real curved arc instead of a bar.
    bool use_curve = false;
    int curve_half = 40;  // degrees swept each side of "straight down"

    if (happy) {
        mouth_w = 48;
        mouth_h = 16;
        use_curve = true;
        curve_half = 52;  // wide grin
    } else if (sad) {
        mouth_color = kCoral;
        mouth_w = 26;
        mouth_h = 6;
    } else if (angry) {
        mouth_color = kCoral;
        mouth_w = 30;
        mouth_h = 6;
    } else if (surprised) {
        mouth_w = 14;
        mouth_h = 14;
    } else if (thinking_) {
        mouth_w = 22;
        mouth_h = 6;
    } else if (listening_) {
        // Listening keeps the SAME curve as idle/happy -- only the colour and
        // width change -- so the mouth never flips to a different shape between
        // pages or scenes.
        mouth_w = 36;
        mouth_h = 11;
        mouth_color = avatar_cfg::kAccent;
        use_curve = true;
        curve_half = 40;
    } else if (!speaking_) {
        // Idle: a gentle curved smile rather than a flat bar.
        mouth_w = 40;
        mouth_h = 11;
        use_curve = true;
        curve_half = 38;
    }
    ApplyMouth(mouth_color, mouth_w, mouth_h);
    SetSmileCurve(use_curve, mouth_color, mouth_w, curve_half);
    // Idle and happy moods get the rounded "smile" treatment; the negative and
    // surprised moods keep a plain rounded bar so they stay readable as such.
    ApplySmile(happy || (!sad && !angry && !surprised && !thinking_ && !speaking_), mouth_h);

    if (left_blush_ != nullptr && right_blush_ != nullptr) {
        const bool show = happy || angry || sad || confused;
        const lv_opa_t opa = happy ? LV_OPA_80 : LV_OPA_50;
        const uint32_t color = angry ? kCoral : kAvatarBlush;
        lv_obj_t* blushes[] = {left_blush_, right_blush_};
        for (lv_obj_t* blush : blushes) {
            lv_obj_set_style_bg_color(blush, lv_color_hex(color), 0);
            lv_obj_set_style_bg_opa(blush, opa, 0);
            if (show) {
                lv_obj_remove_flag(blush, LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_add_flag(blush, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }

    if (tuft_ball_ != nullptr) {
        const uint32_t color = listening_ ? avatar_cfg::kAccent : (thinking_ ? kAmber : 0xF472B6);
        lv_obj_set_style_bg_color(tuft_ball_, lv_color_hex(color), 0);
        lv_obj_set_style_shadow_color(tuft_ball_, lv_color_hex(color), 0);
    }
    if (chest_light_ != nullptr) {
        lv_obj_set_style_bg_color(chest_light_, lv_color_hex(mouth_color), 0);
    }
}

void AvatarWidget::SetMood(const std::string& emotion) {
    mood_ = emotion.empty() ? "neutral" : emotion;
    ApplyMood();
}

void AvatarWidget::SetSpeaking(bool speaking) {
    speaking_ = speaking;
    mouth_open_ = false;
    if (!speaking_) {
        ApplyMood();
    }
}

void AvatarWidget::SetListening(bool listening) {
    if (listening_ == listening) {
        return;
    }
    listening_ = listening;
    ApplyMood();
}

void AvatarWidget::SetThinking(bool thinking) {
    if (thinking_ == thinking) {
        return;
    }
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
    if (enabled_) {
        tick_count_ = 0;
        next_blink_tick_ = RandomRange(kBlinkIntervalMin, kBlinkIntervalMax);
        blink_end_tick_ = -1;
    }
}

void AvatarWidget::PlayTouchFeedback() {
    if (!enabled_) {
        return;
    }
    // Raise one arm and hop slightly: the reaction a child expects from a toy.
    gesture_until_tick_ = static_cast<int>(tick_count_) + kTouchFeedbackTicks;
    gesture_kind_ = 1;
    SetLimbAngles(-220, 30, 0, 0);
    if (tuft_ball_ != nullptr) {
        lv_obj_set_style_shadow_opa(tuft_ball_, LV_OPA_90, 0);
    }
    ApplyEyeShape(static_cast<int>(kEyeH * 1.15f), static_cast<int>(kEyeH * 1.15f));
}

void AvatarWidget::Tick() {
    if (!enabled_ || root_ == nullptr) {
        return;
    }
    ++tick_count_;
    const int tick = static_cast<int>(tick_count_);

    // --- Blink -------------------------------------------------------------
    if (blink_end_tick_ >= 0) {
        if (tick >= blink_end_tick_) {
            blink_end_tick_ = -1;
            blinking_ = false;
            ApplyMood();
        }
    } else if (tick >= next_blink_tick_) {
        blinking_ = true;
        blink_end_tick_ = tick + kBlinkDuration;
        ApplyEyeShape(3, 3);
        next_blink_tick_ = tick + RandomRange(kBlinkIntervalMin, kBlinkIntervalMax);
    }

    // --- Tuft wobble -------------------------------------------------------
    // A triangle wave on translate_x/y, offset from the head bob so the tuft
    // lags behind: that lag is what makes it look like a soft tuft rather than
    // a rigid antenna.
    if (tuft_ball_ != nullptr && tuft_stem_ != nullptr) {
        const int phase = tick % 24;
        const int swing = phase < 12 ? phase - 6 : 6 - (phase - 12);
        const int dx = Scaled(swing / 2, scale_);
        const int dy = Scaled(-(swing > 0 ? swing : -swing) / 4, scale_);
        lv_obj_set_style_translate_x(tuft_ball_, dx, 0);
        lv_obj_set_style_translate_y(tuft_ball_, dy, 0);
        lv_obj_set_style_translate_x(tuft_stem_, dx / 2, 0);
        // The tuft glows in step with the breathing, but at double rate so it
        // feels lively rather than sleepy.
        const int glow = tick % 16;
        const int level = glow < 8 ? glow : 16 - glow;
        lv_obj_set_style_bg_opa(tuft_ball_, static_cast<lv_opa_t>(LV_OPA_50 + level * 6), 0);
    }

    // --- Chest light -------------------------------------------------------
    if (chest_light_ != nullptr) {
        const int phase = (tick / 2) % 12;
        const int level = phase < 6 ? phase : 12 - phase;
        lv_obj_set_style_bg_opa(chest_light_, static_cast<lv_opa_t>(LV_OPA_50 + level * 8), 0);
    }

    // --- Speaking mouth ----------------------------------------------------
    if (speaking_) {
        if (tick % 2 == 0) {
            mouth_open_ = !mouth_open_;
            // Talking is the SAME continuous curve, just deeper and wider when
            // "open". No flat bar anywhere, so the character keeps one elegant
            // mouth shape on every page and in every scene.
            SetSmileCurve(true, mouth_open_ ? avatar_cfg::kAccent : avatar_cfg::kPrimary,
                          mouth_open_ ? 44 : 34, mouth_open_ ? 54 : 36);
        }
    }

    // --- Limb gestures -----------------------------------------------------
    // One gesture at a time. Each is a short scripted pose held for a few ticks,
    // which at 10 fps reads as a deliberate movement rather than noise.
    if (gesture_until_tick_ >= 0 && tick >= gesture_until_tick_) {
        ResetGesture();
        next_gesture_tick_ = tick + RandomRange(kIdleGestureMin, kIdleGestureMax);
    }

    if (gesture_until_tick_ < 0 && tick >= next_gesture_tick_) {
        // Idle gestures. Kinds 0/1 are the tap reactions; 2..7 are ambient
        // behaviour. Each pose is held for ~0.8 s and then animated with a small
        // oscillation, which at 10 fps reads as a deliberate movement.
        //
        // Amplitudes stay modest: a 30-degree arm swing already reaches the head
        // at this scale, and a larger one hides the face.
        gesture_kind_ = 2 + static_cast<int>(esp_random() % 6);
        gesture_until_tick_ = tick + 9;
        switch (gesture_kind_) {
            case 2:  // wave hello with the left arm
                SetLimbAngles(-220, 30, 0, 0);
                break;
            case 3:  // both arms out: "yay"
                SetLimbAngles(-200, 200, 0, 0);
                break;
            case 4:  // legs apart, arms slightly out: a little stretch
                SetLimbAngles(-110, 110, -70, 70);
                break;
            case 5:  // shy: arms tucked in, feet together
                SetLimbAngles(40, -40, 20, -20);
                break;
            case 6:  // pointing up with the right arm, head cocked
                SetLimbAngles(20, -240, 0, 0);
                break;
            default:  // little dance
                SetLimbAngles(-150, 150, -50, 50);
                break;
        }
    }

    if (gesture_until_tick_ >= 0) {
        // Add a small oscillation so a held pose still looks alive.
        const int wobble = (tick % 4 < 2) ? 25 : -25;
        if (gesture_kind_ == 2) {
            SetLimbAngles(-220 + wobble, 30, 0, 0);
        } else if (gesture_kind_ == 4) {
            SetLimbAngles(-110 + wobble, 110 - wobble, -70, 70);
        } else if (gesture_kind_ == 5) {
            SetLimbAngles(40 + wobble / 2, -40 - wobble / 2, 20, -20);
        } else if (gesture_kind_ == 6) {
            SetLimbAngles(20, -240 - wobble, 0, 0);
        } else if (gesture_kind_ == 0 || gesture_kind_ == 1) {
            SetLimbAngles(-220 + wobble, 30, 0, 0);
        }
    }

    // --- Legs while speaking ----------------------------------------------
    // Subtle: the robot shifts its weight while talking, which keeps the lower
    // half from looking frozen without distracting from the face.
    if (speaking_ && gesture_until_tick_ < 0) {
        const int phase = tick % 20;
        const int sway = phase < 10 ? 40 : -40;
        SetLimbAngles(0, 0, -sway / 4, sway / 4);
    }
}

void AvatarWidget::BreatheCallback(void* object, int32_t value) {
    lv_obj_set_style_translate_y(static_cast<lv_obj_t*>(object), value, 0);
}

}  // namespace richui
