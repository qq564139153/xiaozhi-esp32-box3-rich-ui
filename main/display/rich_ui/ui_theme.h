#pragma once

#include <cstdint>

namespace richui {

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
constexpr int kStatusBarHeight = 26;
constexpr int kScreenWidth = 320;
constexpr int kScreenHeight = 240;
constexpr int kContentY = kStatusBarHeight;
constexpr int kContentHeight = kScreenHeight - kStatusBarHeight;

}  // namespace richui
