#pragma once

#include <cstdint>
#include <string>

namespace richui {

// Hardware-facing facade for the controls the UI exposes.
//
// Why this exists: the display used to call Board::GetInstance().GetBacklight()
// and GetAudioCodec() directly in six places. That coupled the UI layer to the
// board layer, so the UI could not be exercised without hardware and every board
// difference leaked into drawing code. This facade is the only place in the UI
// that knows about backlight/codec/battery; everything above it just says "set
// brightness to 40".
//
// It also owns the two bits of policy that used to be smeared across callers:
//   * night mode dims temporarily and must not be persisted
//   * mute remembers the previous level so unmute restores it exactly
//
// Every method is safe to call when the hardware is absent: a board without a
// backlight simply ignores brightness changes, and the UI keeps working.
class DeviceControls {
public:
    // ---- brightness ----
    // Returns the current level, or the default when there is no backlight.
    int brightness() const;
    // Sets the level (clamped to 5..100). `persist` is false for temporary dims
    // such as night mode, so a reboot does not come back dark.
    void SetBrightness(int percent, bool persist);
    // Night mode is a temporary dim: entering saves the current level, leaving
    // restores exactly that level. Calling it twice with the same value is a
    // no-op, which keeps the toggle idempotent.
    void SetNightMode(bool on);
    bool night_mode() const { return night_mode_; }

    // ---- volume ----
    int volume() const;
    void SetVolume(int percent);
    // Muting stores the current level; unmuting restores it. A level of 0 is
    // treated as muted so the slider and the toggle cannot disagree.
    void SetMuted(bool muted);
    bool muted() const;

    // ---- battery ----
    // Returns false when the board reports no battery (no fuel gauge, no
    // divider). Callers must hide the battery UI in that case rather than draw a
    // placeholder that looks like a broken icon.
    bool ReadBattery(int& level, bool& charging, bool& discharging) const;

private:
    bool night_mode_ = false;
    int brightness_before_night_ = 0;
    int saved_volume_ = 0;
};

}  // namespace richui
