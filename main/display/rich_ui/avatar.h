#pragma once

#include <lvgl.h>

#include <array>
#include <cstdint>
#include <string>

namespace richui {

// The "小智" character: a small round robot with a bobbing antenna tuft
// ("小啾啾"), two arms, two legs, and a face that reacts to what the device is
// doing.
//
// Design constraints that shaped this widget:
//   * It is the primary thing a five-year-old looks at, so it must read as a
//     character rather than a status panel: big head, big eyes, visible limbs,
//     and constant gentle motion.
//   * Everything is drawn with LVGL primitives. No image assets, so the face
//     stays sharp at any scale and costs no flash beyond the code.
//   * Only small objects animate. The head bobs, the tuft wobbles, the arms and
//     legs swing; nothing transforms a full-screen container.
//   * Emotions follow the server vocabulary. Unknown values fall back to
//     neutral rather than leaving the face half-updated.
//
// All animation is driven from Tick(), called by the display's 100 ms UI timer,
// so the whole character shares one clock and one place to reason about timing.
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
    // Brief squash-and-stretch plus a wave, used when the child taps the robot.
    void PlayTouchFeedback();
    // Idle animation step. Called from the display's UI timer.
    void Tick();

    lv_obj_t* root() const { return root_; }

    // Bounds of the head in screen coordinates, valid immediately after Create().
    // The display uses this to centre the listening halo on the face instead of
    // guessing offsets: hard-coded ring coordinates did not match the scaled head
    // and the halo looked crooked.
    //
    // The origin is the value passed to Create(), not lv_obj_get_x(root_):
    // LVGL applies alignment during the next layout pass, so reading the object
    // position here would return 0 and shift the halo by the avatar's offset.
    void HeadBounds(int& x, int& y, int& w, int& h) const;
    // Corner radius of the head, so an overlay can match its silhouette instead
    // of imposing a different shape (a stadium-shaped halo around a rounded
    // rectangle head looked like two unrelated shapes stacked together).
    int HeadCornerRadius() const;

private:
    void BuildLimbs();
    void BuildBody();
    void BuildFace();
    void BuildTuft();

    void ApplyMood();
    void ApplyEyeShape(int left_height, int right_height);
    void ApplyEyeLook(int dx, int dy);
    void ApplyMouth(uint32_t color, int width, int height);
    void ApplySmile(bool smile, int height);
    // Shows the curved smile arc and hides the rectangular mouth (and vice
    // versa). `curve` > 0 widens the arc's sweep.
    void SetSmileCurve(bool enabled, uint32_t color, int width, int curve);
    void SetLimbAngles(int arm_left, int arm_right, int leg_left, int leg_right);
    void ResetGesture();

    static int32_t Scaled(int value, float scale);
    static void BreatheCallback(void* object, int32_t value);

    lv_obj_t* root_ = nullptr;

    // Limbs
    lv_obj_t* left_arm_ = nullptr;
    lv_obj_t* right_arm_ = nullptr;
    lv_obj_t* left_hand_ = nullptr;
    lv_obj_t* right_hand_ = nullptr;
    lv_obj_t* left_leg_ = nullptr;
    lv_obj_t* right_leg_ = nullptr;
    lv_obj_t* left_foot_ = nullptr;
    lv_obj_t* right_foot_ = nullptr;

    // Body
    lv_obj_t* body_ = nullptr;
    lv_obj_t* scarf_ = nullptr;
    lv_obj_t* chest_light_ = nullptr;
    lv_obj_t* head_ = nullptr;
    lv_obj_t* visor_ = nullptr;

    // Face
    lv_obj_t* left_eye_ = nullptr;
    lv_obj_t* right_eye_ = nullptr;
    lv_obj_t* left_highlight_ = nullptr;
    lv_obj_t* right_highlight_ = nullptr;
    lv_obj_t* left_brow_ = nullptr;
    lv_obj_t* right_brow_ = nullptr;
    lv_obj_t* mouth_ = nullptr;
    // One continuous smile line shared by all three pages (chat / listening /
    // weather): a lv_line along a parabola, with round caps. lv_arc and a row of
    // dots were both tried and dropped; the line is the only version that reads
    // as an elegant, single stroke at this resolution.
    lv_obj_t* smile_line_ = nullptr;
    static constexpr int kSmilePoints = 13;
    // lv_line_set_points keeps only the ADDRESS of the array, so it must live as
    // long as the widget.
    std::array<lv_point_precise_t, kSmilePoints> smile_points_{};
    lv_obj_t* left_blush_ = nullptr;
    lv_obj_t* right_blush_ = nullptr;

    // Antenna tuft ("小啾啾")
    lv_obj_t* tuft_stem_ = nullptr;
    lv_obj_t* tuft_ball_ = nullptr;

    lv_anim_t breathing_animation_{};
    std::string mood_ = "neutral";

    bool speaking_ = false;
    bool listening_ = false;
    bool thinking_ = false;
    bool enabled_ = true;
    bool blinking_ = false;
    bool mouth_open_ = false;
    float scale_ = 1.0f;
    int origin_x_ = 0;
    int origin_y_ = 0;

    // Animation state, advanced by Tick() (10 ticks per second).
    uint32_t tick_count_ = 0;
    int next_blink_tick_ = 0;
    int blink_end_tick_ = -1;
    int gesture_until_tick_ = -1;
    int next_gesture_tick_ = 0;
    int gesture_kind_ = 0;
};

}  // namespace richui
