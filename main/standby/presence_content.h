#pragma once

#include <cstdint>
#include <string>
#include <vector>

// 有人靠近时说的话。
//
// 为什么分五类：需求是「笑话、天气、知识、游玩出行、假期」，每一类都要能
// 被单独选中，也都要能随机轮换。把它们做成带分类的结构体而不是一坨字符串，
// 是为了两件事：
//   1. 可以按分类轮流，保证短时间内不重复同一个类别；
//   2. 每条文案自带屏幕字幕，气泡上的字和喇叭里说的话必须一致。
//
// 每条文案都同时用于喇叭和屏幕，所以长度受 320×240 屏幕的气泡限制：assistant
// 气泡内高 54 px、16 px 字体，行高 20 px，最多 3 行；每行约 10 个汉字（气泡内
// 宽约 166 px）。所以单条文案控制在 30 个汉字以内。
//
// 语音来源：文案本身是纯文本，出声靠「预生成的 ogg 片段」而不是运行时合成。
// 运行时合成在这块板上放不下 —— esp-sr 的中文音色库有 3.49 MB，而 app 分区
// 只剩 1.23 MB 余量，详见 docs/rich-ui/14-presence.md。
struct PresenceLine {
    // 分类：决定轮换顺序，也用于 /presence?category= 指定调试。
    enum class Category : uint8_t {
        kJoke,       // 笑话
        kWeather,    // 天气
        kKnowledge,  // 知识
        kTravel,     // 游玩出行
        kHoliday,    // 假期
    };

    Category category;
    const char* text;
};

// 分类的中文名，用于 /presence 端点回显。
const char* PresenceCategoryName(PresenceLine::Category category);

// 全部文案，按分类连续存放。
const std::vector<PresenceLine>& PresenceLines();

// 分类数量，用于轮换。
int PresenceCategoryCount();
