#include "device_controls.h"

#include "audio_codec.h"
#include "backlight.h"
#include "board.h"

#include <algorithm>

namespace richui {
namespace {

constexpr int kDefaultBrightness = 75;
constexpr int kDefaultVolume = 70;
constexpr int kNightBrightness = 20;

}  // namespace

int DeviceControls::brightness() const {
    auto* backlight = Board::GetInstance().GetBacklight();
    return backlight != nullptr ? backlight->brightness() : kDefaultBrightness;
}

void DeviceControls::SetBrightness(int percent, bool persist) {
    auto* backlight = Board::GetInstance().GetBacklight();
    if (backlight == nullptr) {
        // No backlight on this board: nothing to do, and the UI must not care.
        return;
    }
    const int clamped = std::clamp(percent, 5, 100);
    if (clamped == backlight->brightness()) {
        return;
    }
    backlight->SetBrightness(static_cast<uint8_t>(clamped), persist);
}

void DeviceControls::SetNightMode(bool on) {
    if (on == night_mode_) {
        return;
    }
    night_mode_ = on;
    if (on) {
        // Remember what to come back to. Reading the hardware here is correct
        // because it has not been dimmed yet; reading it on the way out (the old
        // bug) returned the already-dimmed value and the screen stayed dark.
        const int current = brightness();
        if (current > kNightBrightness) {
            brightness_before_night_ = current;
        }
        if (brightness_before_night_ <= 0) {
            brightness_before_night_ = kDefaultBrightness;
        }
        SetBrightness(kNightBrightness, /*persist=*/false);
    } else {
        const int restore =
            brightness_before_night_ > 0 ? brightness_before_night_ : kDefaultBrightness;
        SetBrightness(restore, /*persist=*/false);
    }
}

int DeviceControls::volume() const {
    auto* codec = Board::GetInstance().GetAudioCodec();
    return codec != nullptr ? codec->output_volume() : kDefaultVolume;
}

void DeviceControls::SetVolume(int percent) {
    auto* codec = Board::GetInstance().GetAudioCodec();
    if (codec == nullptr) {
        return;
    }
    const int clamped = std::clamp(percent, 0, 100);
    if (clamped == codec->output_volume()) {
        return;
    }
    codec->SetOutputVolume(clamped);
}

bool DeviceControls::muted() const { return volume() == 0; }

void DeviceControls::SetMuted(bool muted) {
    if (muted) {
        const int current = volume();
        if (current > 0) {
            saved_volume_ = current;
        }
        SetVolume(0);
    } else {
        SetVolume(saved_volume_ > 0 ? saved_volume_ : kDefaultVolume);
    }
}

bool DeviceControls::ReadBattery(int& level, bool& charging, bool& discharging) const {
    return Board::GetInstance().GetBatteryLevel(level, charging, discharging);
}

}  // namespace richui
