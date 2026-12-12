#pragma once

#include <cstdint>

// Compile-time appearance of the "小智" robot. The defaults reproduce the
// design in docs/rich-ui/02-ui-spec.md §6; Kconfig can swap the palette and the
// silhouette without touching the drawing code, so a fork can restyle the
// character without merging conflicts.
//
// Every value here is a build-time constant: the avatar allocates no strings and
// performs no lookups at runtime, which keeps the 100 ms UI tick cheap.

#if defined(__has_include)
#if __has_include("sdkconfig.h")
#include "sdkconfig.h"
#endif
#endif

namespace richui {
namespace avatar_cfg {

enum class Style : uint8_t {
    kRobot = 0,  // Round head with a dark visor: the default design.
    kRound = 1,  // Softer, larger-radius head with no visor.
    kSquare = 2, // Squarer head, useful on a larger display.
};

enum class Eye : uint8_t {
    kDot = 0,    // Rounded rectangle eyes.
    kOval = 1,   // Taller ovals.
    kArc = 2,    // Wide, short arcs (reads as a friendly squint at rest).
};

#ifndef CONFIG_RICH_UI_AVATAR_STYLE
#define CONFIG_RICH_UI_AVATAR_STYLE 0
#endif
#ifndef CONFIG_RICH_UI_AVATAR_EYE
#define CONFIG_RICH_UI_AVATAR_EYE 0
#endif
#ifndef CONFIG_RICH_UI_AVATAR_PRIMARY_COLOR
#define CONFIG_RICH_UI_AVATAR_PRIMARY_COLOR 0x5EEAD4
#endif
#ifndef CONFIG_RICH_UI_AVATAR_ACCENT_COLOR
#define CONFIG_RICH_UI_AVATAR_ACCENT_COLOR 0x818CF8
#endif
#ifndef CONFIG_RICH_UI_AVATAR_BLUSH_ENABLE
#define CONFIG_RICH_UI_AVATAR_BLUSH_ENABLE 1
#endif
#ifndef CONFIG_RICH_UI_AVATAR_VISOR_ENABLE
#define CONFIG_RICH_UI_AVATAR_VISOR_ENABLE 1
#endif
#ifndef CONFIG_RICH_UI_AVATAR_ANTENNA_ENABLE
#define CONFIG_RICH_UI_AVATAR_ANTENNA_ENABLE 1
#endif
#ifndef CONFIG_RICH_UI_AVATAR_CHEST_LIGHT_ENABLE
#define CONFIG_RICH_UI_AVATAR_CHEST_LIGHT_ENABLE 1
#endif

constexpr Style kStyle = static_cast<Style>(CONFIG_RICH_UI_AVATAR_STYLE);
constexpr Eye kEye = static_cast<Eye>(CONFIG_RICH_UI_AVATAR_EYE);
constexpr uint32_t kPrimary = CONFIG_RICH_UI_AVATAR_PRIMARY_COLOR;
constexpr uint32_t kAccent = CONFIG_RICH_UI_AVATAR_ACCENT_COLOR;
constexpr bool kBlush = CONFIG_RICH_UI_AVATAR_BLUSH_ENABLE != 0;
constexpr bool kVisor = CONFIG_RICH_UI_AVATAR_VISOR_ENABLE != 0;
constexpr bool kAntenna = CONFIG_RICH_UI_AVATAR_ANTENNA_ENABLE != 0;
constexpr bool kChestLight = CONFIG_RICH_UI_AVATAR_CHEST_LIGHT_ENABLE != 0;

// Head corner radius per style. A round head reads better on a 320x240 panel
// because the visor and eyes keep more room.
constexpr int HeadRadius() {
    return kStyle == Style::kSquare ? 18 : (kStyle == Style::kRound ? 44 : 30);
}

}  // namespace avatar_cfg
}  // namespace richui
