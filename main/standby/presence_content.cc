#include "presence_content.h"

#include <array>
#include <cstddef>

namespace {

struct FragmentEntry {
    PresenceFragment id;
    const char* text;
};

// 片段表。顺序必须与 PresenceFragment 枚举一致（下面有编译期检查）。
//
// 文字写法约定（生成脚本按此合成语音）：
//   * 句中片段以「，」结尾，句末片段以「。」结尾，语音会在标点处自然停顿；
//   * kCity 的文字是占位，实际城市名在构建时取自 CONFIG_RICH_UI_WEATHER_CITY。
//
// 整句长度：问候 4 + 城市 2 + 天气 ≤8 + 气温 ≤5 + 建议 ≤13 ≈ 32 字，略超 30 字的
// 极端组合会在拼句时丢弃可选片段，见 ComposePresenceUtterance。
constexpr FragmentEntry kFragments[] = {
    // ---- 问候 ----
    {PresenceFragment::kGreetMorning, "早上好，"},
    {PresenceFragment::kGreetForenoon, "上午好，"},
    {PresenceFragment::kGreetNoon, "中午好，"},
    {PresenceFragment::kGreetAfternoon, "下午好，"},
    {PresenceFragment::kGreetEvening, "晚上好，"},
    {PresenceFragment::kGreetLateNight, "夜深了，"},
    {PresenceFragment::kGreetHello, "你好呀，"},

    // ---- 位置 ----
    {PresenceFragment::kCity, "{city}"},

    // ---- 天气 ----
    {PresenceFragment::kWxSunny, "现在天气晴朗，"},
    {PresenceFragment::kWxPartlyCloudy, "现在晴间多云，"},
    {PresenceFragment::kWxCloudy, "现在是阴天，"},
    {PresenceFragment::kWxFog, "现在有雾，"},
    {PresenceFragment::kWxDrizzle, "现在飘着小雨，"},
    {PresenceFragment::kWxRain, "现在在下雨，"},
    {PresenceFragment::kWxSnow, "现在在下雪，"},
    {PresenceFragment::kWxThunder, "现在有雷雨，"},

    // ---- 气温 ----
    {PresenceFragment::kTempCold, "气温很低，"},
    {PresenceFragment::kTempCool, "有点凉，"},
    {PresenceFragment::kTempComfort, "温度舒适，"},
    {PresenceFragment::kTempWarm, "有点热，"},
    {PresenceFragment::kTempHot, "气温很高，"},

    // ---- 建议 ----
    {PresenceFragment::kAdvRainA, "出门记得带伞。"},
    {PresenceFragment::kAdvRainB, "路上湿滑，小心一点。"},
    {PresenceFragment::kAdvMaybeRain, "待会儿可能下雨，带把伞吧。"},
    {PresenceFragment::kAdvSnow, "路上滑，出门慢一点。"},
    {PresenceFragment::kAdvFog, "能见度低，出行注意安全。"},
    {PresenceFragment::kAdvThunder, "打雷时尽量待在室内。"},
    {PresenceFragment::kAdvHotA, "注意防晒，多喝点水。"},
    {PresenceFragment::kAdvHotB, "别中暑，记得补水。"},
    {PresenceFragment::kAdvCold, "多穿一点，别着凉。"},
    {PresenceFragment::kAdvCool, "出门加件外套吧。"},
    {PresenceFragment::kAdvLateNight, "时间不早了，早点休息吧。"},
    {PresenceFragment::kAdvMorning, "新的一天，加油。"},
    {PresenceFragment::kAdvNoon, "记得按时吃午饭。"},
    {PresenceFragment::kAdvEvening, "辛苦一天了，好好放松。"},
    {PresenceFragment::kAdvWeekend, "周末愉快，慢慢来。"},
    {PresenceFragment::kAdvNiceA, "适合出去走走。"},
    {PresenceFragment::kAdvNiceB, "祝你今天心情愉快。"},
};

constexpr size_t kFragmentCount = sizeof(kFragments) / sizeof(kFragments[0]);

// 编译期检查：表的顺序必须与枚举一致，否则「按 ID 取片段」会取错语音。
constexpr bool FragmentTableIsOrdered() {
    for (size_t i = 0; i < kFragmentCount; ++i) {
        if (static_cast<size_t>(kFragments[i].id) != i) {
            return false;
        }
    }
    return true;
}
static_assert(kFragmentCount == static_cast<size_t>(PresenceFragment::kCount),
              "kFragments[] 条数必须与 PresenceFragment 一致");
static_assert(FragmentTableIsOrdered(), "kFragments[] 顺序必须与 PresenceFragment 一致");

// 字幕最多容纳的 UTF-8 字节数：30 个汉字 × 3 字节。
constexpr size_t kMaxTextBytes = 90;

enum class Period { kMorning, kForenoon, kNoon, kAfternoon, kEvening, kLateNight };

Period PeriodOf(int hour) {
    if (hour >= 5 && hour <= 8) return Period::kMorning;
    if (hour >= 9 && hour <= 10) return Period::kForenoon;
    if (hour >= 11 && hour <= 12) return Period::kNoon;
    if (hour >= 13 && hour <= 17) return Period::kAfternoon;
    if (hour >= 18 && hour <= 22) return Period::kEvening;
    return Period::kLateNight;
}

PresenceFragment GreetingFor(Period period) {
    switch (period) {
        case Period::kMorning:
            return PresenceFragment::kGreetMorning;
        case Period::kForenoon:
            return PresenceFragment::kGreetForenoon;
        case Period::kNoon:
            return PresenceFragment::kGreetNoon;
        case Period::kAfternoon:
            return PresenceFragment::kGreetAfternoon;
        case Period::kEvening:
            return PresenceFragment::kGreetEvening;
        case Period::kLateNight:
            return PresenceFragment::kGreetLateNight;
    }
    return PresenceFragment::kGreetHello;
}

bool WeatherFragmentFor(UiWeatherKind kind, PresenceFragment& out) {
    switch (kind) {
        case UiWeatherKind::kSunny:
            out = PresenceFragment::kWxSunny;
            return true;
        case UiWeatherKind::kPartlyCloudy:
            out = PresenceFragment::kWxPartlyCloudy;
            return true;
        case UiWeatherKind::kCloudy:
            out = PresenceFragment::kWxCloudy;
            return true;
        case UiWeatherKind::kFog:
            out = PresenceFragment::kWxFog;
            return true;
        case UiWeatherKind::kDrizzle:
            out = PresenceFragment::kWxDrizzle;
            return true;
        case UiWeatherKind::kRain:
            out = PresenceFragment::kWxRain;
            return true;
        case UiWeatherKind::kSnow:
            out = PresenceFragment::kWxSnow;
            return true;
        case UiWeatherKind::kThunder:
            out = PresenceFragment::kWxThunder;
            return true;
        case UiWeatherKind::kUnknown:
            break;
    }
    // 未知天气不说：「广州现在…」后面接不上任何话，不如整段天气都省略。
    return false;
}

enum class TempBand { kCold, kCool, kComfort, kWarm, kHot };

TempBand TempBandOf(float celsius) {
    if (celsius < 10.0f) return TempBand::kCold;
    if (celsius < 18.0f) return TempBand::kCool;
    if (celsius < 28.0f) return TempBand::kComfort;
    if (celsius < 34.0f) return TempBand::kWarm;
    return TempBand::kHot;
}

PresenceFragment TempFragmentFor(TempBand band) {
    switch (band) {
        case TempBand::kCold:
            return PresenceFragment::kTempCold;
        case TempBand::kCool:
            return PresenceFragment::kTempCool;
        case TempBand::kComfort:
            return PresenceFragment::kTempComfort;
        case TempBand::kWarm:
            return PresenceFragment::kTempWarm;
        case TempBand::kHot:
            return PresenceFragment::kTempHot;
    }
    return PresenceFragment::kTempComfort;
}

// 从两个候选里挑一个，用 random 的不同位，避免与别处的选择完全相关。
PresenceFragment PickOf(uint32_t random, PresenceFragment a, PresenceFragment b) {
    return ((random >> 8) & 1u) ? b : a;
}

// 选「建议」片段。优先级从「影响安全/出行」到「只是应景」：
//   深夜 > 降水/雾/雷 > 极端气温 > 降水概率高 > 偏凉 > 周末/时段 > 泛泛祝福
// 深夜排在最前：半夜不该劝人出门带伞，该劝人睡觉。
PresenceFragment AdviceFor(const PresenceContext& ctx, bool has_period, Period period,
                           bool has_weather, UiWeatherKind kind, TempBand band, uint32_t random) {
    if (has_period && period == Period::kLateNight) {
        return PresenceFragment::kAdvLateNight;
    }

    if (has_weather) {
        switch (kind) {
            case UiWeatherKind::kRain:
            case UiWeatherKind::kDrizzle:
                return PickOf(random, PresenceFragment::kAdvRainA, PresenceFragment::kAdvRainB);
            case UiWeatherKind::kSnow:
                return PresenceFragment::kAdvSnow;
            case UiWeatherKind::kFog:
                return PresenceFragment::kAdvFog;
            case UiWeatherKind::kThunder:
                return PresenceFragment::kAdvThunder;
            default:
                break;
        }
        if (band == TempBand::kHot || band == TempBand::kWarm) {
            // 「有点热」只在晴/少云时劝防晒；阴天说防晒就不合理了，落到后面的泛祝福。
            if (band == TempBand::kHot ||
                kind == UiWeatherKind::kSunny || kind == UiWeatherKind::kPartlyCloudy) {
                return PickOf(random, PresenceFragment::kAdvHotA, PresenceFragment::kAdvHotB);
            }
        }
        if (band == TempBand::kCold) {
            return PresenceFragment::kAdvCold;
        }
        if (ctx.precipitation_probability >= 60) {
            return PresenceFragment::kAdvMaybeRain;
        }
        if (band == TempBand::kCool) {
            return PresenceFragment::kAdvCool;
        }
    }

    if (has_period) {
        const bool weekend = ctx.weekday == 0 || ctx.weekday == 6;
        // 周末与时段建议各占一半，免得周末每次都是同一句。
        if (weekend && ((random >> 16) & 1u)) {
            return PresenceFragment::kAdvWeekend;
        }
        switch (period) {
            case Period::kMorning:
                return PresenceFragment::kAdvMorning;
            case Period::kNoon:
                return PresenceFragment::kAdvNoon;
            case Period::kEvening:
                return PresenceFragment::kAdvEvening;
            default:
                break;
        }
    }

    return PickOf(random, PresenceFragment::kAdvNiceA, PresenceFragment::kAdvNiceB);
}

struct Part {
    PresenceFragment fragment;
    std::string text;
};

}  // namespace

const char* PresenceFragmentText(PresenceFragment fragment) {
    const size_t index = static_cast<size_t>(fragment);
    if (index >= kFragmentCount || fragment == PresenceFragment::kCity) {
        return "";
    }
    return kFragments[index].text;
}

PresenceUtterance ComposePresenceUtterance(const PresenceContext& ctx, uint32_t random) {
    std::vector<Part> parts;
    auto add = [&parts](PresenceFragment fragment) {
        parts.push_back({fragment, PresenceFragmentText(fragment)});
    };

    // 1. 问候：时间没同步就退回「你好呀」，不能瞎猜时段。
    const bool has_period = ctx.time_valid;
    const Period period = PeriodOf(ctx.hour);
    add(has_period ? GreetingFor(period) : PresenceFragment::kGreetHello);

    // 2. 位置 + 天气 + 气温。
    PresenceFragment weather_fragment = PresenceFragment::kWxSunny;
    const bool has_weather =
        ctx.weather_valid && WeatherFragmentFor(ctx.kind, weather_fragment);
    const TempBand band = TempBandOf(ctx.temperature);
    if (has_weather) {
        if (ctx.city_voice_available && !ctx.city.empty()) {
            parts.push_back({PresenceFragment::kCity, ctx.city});
        }
        add(weather_fragment);
        // 深夜不报气温：这时候话要短，而且气温对「该睡了」没有帮助。
        if (!(has_period && period == Period::kLateNight)) {
            add(TempFragmentFor(band));
        }
    }

    // 3. 建议。
    add(AdviceFor(ctx, has_period, period, has_weather, ctx.kind, band, random));

    // 4. 超长保护：字幕只放得下约 30 个汉字。依次丢弃气温、城市这两个最不关键的片段；
    //    语音和字幕用的是同一份 parts，所以丢弃后两者仍然一致。
    auto total_bytes = [&parts]() {
        size_t total = 0;
        for (const auto& part : parts) total += part.text.size();
        return total;
    };
    auto drop_if = [&parts](auto match) {
        for (auto it = parts.begin(); it != parts.end(); ++it) {
            if (match(it->fragment)) {
                parts.erase(it);
                return;
            }
        }
    };
    if (total_bytes() > kMaxTextBytes) {
        drop_if([](PresenceFragment f) {
            return f >= PresenceFragment::kTempCold && f <= PresenceFragment::kTempHot;
        });
    }
    if (total_bytes() > kMaxTextBytes) {
        drop_if([](PresenceFragment f) { return f == PresenceFragment::kCity; });
    }

    PresenceUtterance utterance;
    utterance.fragments.reserve(parts.size());
    for (const auto& part : parts) {
        utterance.text += part.text;
        utterance.fragments.push_back(part.fragment);
    }
    return utterance;
}
