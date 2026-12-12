#include "presence_content.h"

namespace {

// 每类 4 条，总共 20 条。数量取 4 是因为轮换只需要「不连续重复同一类」，
// 4 条已经足够让人短时间内听不到重样；再多只会白占 flash。
//
// 每条都不超过 30 个汉字：屏幕气泡最多 3 行、每行约 10 个汉字。超长的话
// 字幕会被裁掉，而喇叭里还在念完整句，屏幕和声音就对不上了。
constexpr PresenceLine kLines[] = {
    // ---- 笑话 ----
    {PresenceLine::Category::kJoke, "刚才有只蚊子问我几点了，我说：滚，我又不是钟。"},
    {PresenceLine::Category::kJoke, "我最近在减肥，方法是：把体重秤藏起来。"},
    {PresenceLine::Category::kJoke, "老板说公司是我家，于是我回家睡了一整天。"},
    {PresenceLine::Category::kJoke, "朋友问我借钱，我说：我也没钱。他问：那你怎么办？我说：我也想问你借。"},

    // ---- 天气 ----
    {PresenceLine::Category::kWeather, "今天出门记得看天，别让雨给你一个惊喜。"},
    {PresenceLine::Category::kWeather, "降温了，围巾比风度重要。"},
    {PresenceLine::Category::kWeather, "出太阳的时候，连屏幕都亮得更快。"},
    {PresenceLine::Category::kWeather, "湿度大的日子，头发会先知道。"},

    // ---- 知识 ----
    {PresenceLine::Category::kKnowledge, "你知道吗？章鱼有三颗心脏，其中两颗只在游泳时休息。"},
    {PresenceLine::Category::kKnowledge, "蜂蜜是唯一不会变质的天然食物，考古学家挖到过三千年前的。"},
    {PresenceLine::Category::kKnowledge, "香蕉在植物学上其实是浆果，而草莓不是。"},
    {PresenceLine::Category::kKnowledge, "人在早晨比晚上高大约两厘米，因为脊椎在睡眠中舒展。"},

    // ---- 游玩出行 ----
    {PresenceLine::Category::kTravel, "周末找个没去过的小巷走走，惊喜往往不在景区里。"},
    {PresenceLine::Category::kTravel, "出远门记得留半天什么都不干，那才是假期该有的样子。"},
    {PresenceLine::Category::kTravel, "背包里多放一双袜子，比多带一件衣服管用。"},
    {PresenceLine::Category::kTravel, "博物馆的语音导览，常常比展品本身更值得听。"},

    // ---- 假期 ----
    {PresenceLine::Category::kHoliday, "假期最好的计划，就是允许计划落空。"},
    {PresenceLine::Category::kHoliday, "假期的第一件事，应该是关掉闹钟。"},
    {PresenceLine::Category::kHoliday, "放假不是为了走远，是为了把日子过慢。"},
    {PresenceLine::Category::kHoliday, "假期的意义，是让你想起自己还喜欢什么。"},
};

}  // namespace

const char* PresenceCategoryName(PresenceLine::Category category) {
    switch (category) {
        case PresenceLine::Category::kJoke:
            return "joke";
        case PresenceLine::Category::kWeather:
            return "weather";
        case PresenceLine::Category::kKnowledge:
            return "knowledge";
        case PresenceLine::Category::kTravel:
            return "travel";
        case PresenceLine::Category::kHoliday:
            return "holiday";
    }
    return "unknown";
}

const std::vector<PresenceLine>& PresenceLines() {
    // 静态容器：首调用时构建一次，避免每次有人靠近都重新分配内存。
    static const std::vector<PresenceLine> lines(std::begin(kLines), std::end(kLines));
    return lines;
}

int PresenceCategoryCount() {
    return static_cast<int>(PresenceLine::Category::kHoliday) + 1;
}
