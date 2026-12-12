#pragma once

#include <cstdint>

namespace richui {

// Background and surface tokens (see docs/rich-ui/02-ui-spec.md §3.1).
constexpr uint32_t kBgDeep = 0x070A14;
constexpr uint32_t kBgTop = 0x101A2E;
constexpr uint32_t kPanel = 0x121A2B;
constexpr uint32_t kPanelRaised = 0x182238;
constexpr uint32_t kPanelStroke = 0x26344B;
constexpr uint32_t kTextPrimary = 0xF8FAFC;
constexpr uint32_t kTextSecondary = 0xA8B4C7;
constexpr uint32_t kTextTertiary = 0x64748B;
constexpr uint32_t kMint = 0x5EEAD4;
constexpr uint32_t kIndigo = 0x818CF8;
constexpr uint32_t kCoral = 0xFB7185;
constexpr uint32_t kAmber = 0xFBBF24;
constexpr uint32_t kSuccess = 0x34D399;

// Avatar palette. The face mask is deliberately darker than the panel so the
// eyes read as glowing rather than as flat shapes.
constexpr uint32_t kAvatarMask = 0x0B1220;
constexpr uint32_t kAvatarBlush = 0xFB7185;
constexpr uint32_t kAvatarRod = 0x334155;

constexpr int kScreenWidth = 320;
constexpr int kScreenHeight = 240;

// Status bar geometry. Height 26 leaves the content area at 26..232 and the
// bottom 8 px as a safe margin, matching the spec canvas.
constexpr int kStatusBarHeight = 26;
constexpr int kContentY = kStatusBarHeight;
constexpr int kContentHeight = kScreenHeight - kStatusBarHeight;

// Quick control panel. It slides down from the status bar and covers most of
// the content area when open; the underlying scene is never destroyed.
// Height covers: grab strip (30) + header (28) + toggles (52) + two slider rows
// (56) + footer (20) + padding. Anything shorter clips the footer into the
// sliders, which is what an earlier 168 px height did.
constexpr int kQuickPanelHeight = 205;
constexpr int kQuickPanelGrabHeight = 30;

// Conversation layout. The user and assistant bubbles are separate objects:
// the previous implementation stacked two labels inside one 66 px box, which
// made them overlap by 16 px and clipped the second line.
constexpr int kBubbleX = 8;
constexpr int kBubbleWidth = 304;
constexpr int kUserBubbleY = 104;
constexpr int kUserBubbleHeight = 32;
constexpr int kAssistantBubbleY = 140;
constexpr int kAssistantBubbleHeight = 66;

// Ambient layout (see docs/rich-ui/02-ui-spec.md §5.5), content-relative.
constexpr int kAmbientClockX = 16;
constexpr int kAmbientClockY = 10;
constexpr int kAmbientDateX = 16;
constexpr int kAmbientDateY = 70;
constexpr int kAmbientCardX = 196;
constexpr int kAmbientCardY = 8;
constexpr int kAmbientCardWidth = 112;
constexpr int kAmbientCardHeight = 184;

}  // namespace richui
