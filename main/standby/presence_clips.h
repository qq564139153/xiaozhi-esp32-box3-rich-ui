#pragma once

// 自动生成：scripts/gen-presence-clips.py -- 请勿手改。
//
// 片段来自 main/assets/presence/*.ogg，由 main/CMakeLists.txt 编进固件。
// 文案定义在 main/standby/presence_content.cc，本表由同一脚本解析该文件
// 得到，因此文案与片段不会各走各的。

#include <string_view>

namespace presence {

extern const char ogg_presence_joke_0_start[] asm("_binary_presence_joke_0_ogg_start");
extern const char ogg_presence_joke_0_end[] asm("_binary_presence_joke_0_ogg_end");
// joke: 刚才有只蚊子问我几点了，我说：滚，我又不是钟。
inline const std::string_view kClip0 {
    static_cast<const char*>(ogg_presence_joke_0_start),
    static_cast<size_t>(ogg_presence_joke_0_end - ogg_presence_joke_0_start)
};

extern const char ogg_presence_joke_1_start[] asm("_binary_presence_joke_1_ogg_start");
extern const char ogg_presence_joke_1_end[] asm("_binary_presence_joke_1_ogg_end");
// joke: 我最近在减肥，方法是：把体重秤藏起来。
inline const std::string_view kClip1 {
    static_cast<const char*>(ogg_presence_joke_1_start),
    static_cast<size_t>(ogg_presence_joke_1_end - ogg_presence_joke_1_start)
};

extern const char ogg_presence_joke_2_start[] asm("_binary_presence_joke_2_ogg_start");
extern const char ogg_presence_joke_2_end[] asm("_binary_presence_joke_2_ogg_end");
// joke: 老板说公司是我家，于是我回家睡了一整天。
inline const std::string_view kClip2 {
    static_cast<const char*>(ogg_presence_joke_2_start),
    static_cast<size_t>(ogg_presence_joke_2_end - ogg_presence_joke_2_start)
};

extern const char ogg_presence_joke_3_start[] asm("_binary_presence_joke_3_ogg_start");
extern const char ogg_presence_joke_3_end[] asm("_binary_presence_joke_3_ogg_end");
// joke: 朋友问我借钱，我说：我也没钱。他问：那你怎么办？我说：我也想问你借。
inline const std::string_view kClip3 {
    static_cast<const char*>(ogg_presence_joke_3_start),
    static_cast<size_t>(ogg_presence_joke_3_end - ogg_presence_joke_3_start)
};

extern const char ogg_presence_weather_0_start[] asm("_binary_presence_weather_0_ogg_start");
extern const char ogg_presence_weather_0_end[] asm("_binary_presence_weather_0_ogg_end");
// weather: 今天出门记得看天，别让雨给你一个惊喜。
inline const std::string_view kClip4 {
    static_cast<const char*>(ogg_presence_weather_0_start),
    static_cast<size_t>(ogg_presence_weather_0_end - ogg_presence_weather_0_start)
};

extern const char ogg_presence_weather_1_start[] asm("_binary_presence_weather_1_ogg_start");
extern const char ogg_presence_weather_1_end[] asm("_binary_presence_weather_1_ogg_end");
// weather: 降温了，围巾比风度重要。
inline const std::string_view kClip5 {
    static_cast<const char*>(ogg_presence_weather_1_start),
    static_cast<size_t>(ogg_presence_weather_1_end - ogg_presence_weather_1_start)
};

extern const char ogg_presence_weather_2_start[] asm("_binary_presence_weather_2_ogg_start");
extern const char ogg_presence_weather_2_end[] asm("_binary_presence_weather_2_ogg_end");
// weather: 出太阳的时候，连屏幕都亮得更快。
inline const std::string_view kClip6 {
    static_cast<const char*>(ogg_presence_weather_2_start),
    static_cast<size_t>(ogg_presence_weather_2_end - ogg_presence_weather_2_start)
};

extern const char ogg_presence_weather_3_start[] asm("_binary_presence_weather_3_ogg_start");
extern const char ogg_presence_weather_3_end[] asm("_binary_presence_weather_3_ogg_end");
// weather: 湿度大的日子，头发会先知道。
inline const std::string_view kClip7 {
    static_cast<const char*>(ogg_presence_weather_3_start),
    static_cast<size_t>(ogg_presence_weather_3_end - ogg_presence_weather_3_start)
};

extern const char ogg_presence_knowledge_0_start[] asm("_binary_presence_knowledge_0_ogg_start");
extern const char ogg_presence_knowledge_0_end[] asm("_binary_presence_knowledge_0_ogg_end");
// knowledge: 你知道吗？章鱼有三颗心脏，其中两颗只在游泳时休息。
inline const std::string_view kClip8 {
    static_cast<const char*>(ogg_presence_knowledge_0_start),
    static_cast<size_t>(ogg_presence_knowledge_0_end - ogg_presence_knowledge_0_start)
};

extern const char ogg_presence_knowledge_1_start[] asm("_binary_presence_knowledge_1_ogg_start");
extern const char ogg_presence_knowledge_1_end[] asm("_binary_presence_knowledge_1_ogg_end");
// knowledge: 蜂蜜是唯一不会变质的天然食物，考古学家挖到过三千年前的。
inline const std::string_view kClip9 {
    static_cast<const char*>(ogg_presence_knowledge_1_start),
    static_cast<size_t>(ogg_presence_knowledge_1_end - ogg_presence_knowledge_1_start)
};

extern const char ogg_presence_knowledge_2_start[] asm("_binary_presence_knowledge_2_ogg_start");
extern const char ogg_presence_knowledge_2_end[] asm("_binary_presence_knowledge_2_ogg_end");
// knowledge: 香蕉在植物学上其实是浆果，而草莓不是。
inline const std::string_view kClip10 {
    static_cast<const char*>(ogg_presence_knowledge_2_start),
    static_cast<size_t>(ogg_presence_knowledge_2_end - ogg_presence_knowledge_2_start)
};

extern const char ogg_presence_knowledge_3_start[] asm("_binary_presence_knowledge_3_ogg_start");
extern const char ogg_presence_knowledge_3_end[] asm("_binary_presence_knowledge_3_ogg_end");
// knowledge: 人在早晨比晚上高大约两厘米，因为脊椎在睡眠中舒展。
inline const std::string_view kClip11 {
    static_cast<const char*>(ogg_presence_knowledge_3_start),
    static_cast<size_t>(ogg_presence_knowledge_3_end - ogg_presence_knowledge_3_start)
};

extern const char ogg_presence_travel_0_start[] asm("_binary_presence_travel_0_ogg_start");
extern const char ogg_presence_travel_0_end[] asm("_binary_presence_travel_0_ogg_end");
// travel: 周末找个没去过的小巷走走，惊喜往往不在景区里。
inline const std::string_view kClip12 {
    static_cast<const char*>(ogg_presence_travel_0_start),
    static_cast<size_t>(ogg_presence_travel_0_end - ogg_presence_travel_0_start)
};

extern const char ogg_presence_travel_1_start[] asm("_binary_presence_travel_1_ogg_start");
extern const char ogg_presence_travel_1_end[] asm("_binary_presence_travel_1_ogg_end");
// travel: 出远门记得留半天什么都不干，那才是假期该有的样子。
inline const std::string_view kClip13 {
    static_cast<const char*>(ogg_presence_travel_1_start),
    static_cast<size_t>(ogg_presence_travel_1_end - ogg_presence_travel_1_start)
};

extern const char ogg_presence_travel_2_start[] asm("_binary_presence_travel_2_ogg_start");
extern const char ogg_presence_travel_2_end[] asm("_binary_presence_travel_2_ogg_end");
// travel: 背包里多放一双袜子，比多带一件衣服管用。
inline const std::string_view kClip14 {
    static_cast<const char*>(ogg_presence_travel_2_start),
    static_cast<size_t>(ogg_presence_travel_2_end - ogg_presence_travel_2_start)
};

extern const char ogg_presence_travel_3_start[] asm("_binary_presence_travel_3_ogg_start");
extern const char ogg_presence_travel_3_end[] asm("_binary_presence_travel_3_ogg_end");
// travel: 博物馆的语音导览，常常比展品本身更值得听。
inline const std::string_view kClip15 {
    static_cast<const char*>(ogg_presence_travel_3_start),
    static_cast<size_t>(ogg_presence_travel_3_end - ogg_presence_travel_3_start)
};

extern const char ogg_presence_holiday_0_start[] asm("_binary_presence_holiday_0_ogg_start");
extern const char ogg_presence_holiday_0_end[] asm("_binary_presence_holiday_0_ogg_end");
// holiday: 假期最好的计划，就是允许计划落空。
inline const std::string_view kClip16 {
    static_cast<const char*>(ogg_presence_holiday_0_start),
    static_cast<size_t>(ogg_presence_holiday_0_end - ogg_presence_holiday_0_start)
};

extern const char ogg_presence_holiday_1_start[] asm("_binary_presence_holiday_1_ogg_start");
extern const char ogg_presence_holiday_1_end[] asm("_binary_presence_holiday_1_ogg_end");
// holiday: 假期的第一件事，应该是关掉闹钟。
inline const std::string_view kClip17 {
    static_cast<const char*>(ogg_presence_holiday_1_start),
    static_cast<size_t>(ogg_presence_holiday_1_end - ogg_presence_holiday_1_start)
};

extern const char ogg_presence_holiday_2_start[] asm("_binary_presence_holiday_2_ogg_start");
extern const char ogg_presence_holiday_2_end[] asm("_binary_presence_holiday_2_ogg_end");
// holiday: 放假不是为了走远，是为了把日子过慢。
inline const std::string_view kClip18 {
    static_cast<const char*>(ogg_presence_holiday_2_start),
    static_cast<size_t>(ogg_presence_holiday_2_end - ogg_presence_holiday_2_start)
};

extern const char ogg_presence_holiday_3_start[] asm("_binary_presence_holiday_3_ogg_start");
extern const char ogg_presence_holiday_3_end[] asm("_binary_presence_holiday_3_ogg_end");
// holiday: 假期的意义，是让你想起自己还喜欢什么。
inline const std::string_view kClip19 {
    static_cast<const char*>(ogg_presence_holiday_3_start),
    static_cast<size_t>(ogg_presence_holiday_3_end - ogg_presence_holiday_3_start)
};

}  // namespace presence
