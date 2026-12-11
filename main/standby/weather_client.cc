#include "weather_client.h"

#include "board.h"
#include "network_interface.h"

#include <esp_log.h>
#include <cJSON.h>

#include <cstdio>
#include <ctime>
#include <string>

#define TAG "WeatherClient"

namespace {

double NumberValue(const cJSON* object, const char* key, double fallback) {
    const cJSON* item = cJSON_GetObjectItemCaseSensitive(object, key);
    return cJSON_IsNumber(item) ? item->valuedouble : fallback;
}

int IntValue(const cJSON* object, const char* key, int fallback) {
    const cJSON* item = cJSON_GetObjectItemCaseSensitive(object, key);
    return cJSON_IsNumber(item) ? item->valueint : fallback;
}

double ArrayNumber(const cJSON* array, int index, double fallback) {
    if (!cJSON_IsArray(array)) {
        return fallback;
    }
    const cJSON* item = cJSON_GetArrayItem(array, index);
    return cJSON_IsNumber(item) ? item->valuedouble : fallback;
}

int ArrayInt(const cJSON* array, int index, int fallback) {
    if (!cJSON_IsArray(array)) {
        return fallback;
    }
    const cJSON* item = cJSON_GetArrayItem(array, index);
    return cJSON_IsNumber(item) ? item->valueint : fallback;
}

}  // namespace

bool WeatherClient::Fetch(UiWeatherInfo& out) const {
    char url[512];
    int written =
        snprintf(url, sizeof(url),
                 "https://api.open-meteo.com/v1/forecast"
                 "?latitude=%s&longitude=%s"
                 "&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,"
                 "precipitation,weather_code,wind_speed_10m"
                 "&daily=weather_code,temperature_2m_max,temperature_2m_min,"
                 "precipitation_probability_max"
                 "&timezone=auto&forecast_days=1",
                 CONFIG_RICH_UI_WEATHER_LATITUDE, CONFIG_RICH_UI_WEATHER_LONGITUDE);
    if (written <= 0 || written >= static_cast<int>(sizeof(url))) {
        ESP_LOGE(TAG, "Weather URL is too long");
        return false;
    }

    auto network = Board::GetInstance().GetNetwork();
    if (network == nullptr) {
        return false;
    }
    auto http = network->CreateHttp(0);
    if (http == nullptr) {
        ESP_LOGW(TAG, "Failed to create HTTP client");
        return false;
    }

    http->SetTimeout(10000);
    http->SetHeader("User-Agent", "xiaozhi-esp32-box3-rich-ui/0.1");
    http->SetHeader("Accept", "application/json");
    auto opened = http->Open("GET", url);
    if (!opened) {
        ESP_LOGW(TAG, "Weather request failed: %s", opened.error().ToString().c_str());
        return false;
    }

    auto status = http->GetStatusCode();
    if (!status || *status != 200) {
        ESP_LOGW(TAG, "Weather HTTP status: %d", status ? *status : -1);
        http->Close();
        return false;
    }

    size_t content_length = http->GetBodyLength();
    constexpr size_t kMaxBodyLength = 32768;
    if (content_length > kMaxBodyLength) {
        ESP_LOGW(TAG, "Weather response too large: %u", static_cast<unsigned>(content_length));
        http->Close();
        return false;
    }

    std::string body = http->ReadAll();
    http->Close();
    if (body.empty() || body.size() > kMaxBodyLength) {
        ESP_LOGW(TAG, "Invalid weather response size: %u", static_cast<unsigned>(body.size()));
        return false;
    }

    cJSON* root = cJSON_ParseWithLength(body.data(), body.size());
    if (root == nullptr) {
        ESP_LOGW(TAG, "Failed to parse weather JSON");
        return false;
    }

    const cJSON* current = cJSON_GetObjectItemCaseSensitive(root, "current");
    const cJSON* daily = cJSON_GetObjectItemCaseSensitive(root, "daily");
    if (!cJSON_IsObject(current) || !cJSON_IsObject(daily)) {
        ESP_LOGW(TAG, "Weather JSON is missing current/daily data");
        cJSON_Delete(root);
        return false;
    }

    int current_code = IntValue(current, "weather_code", -1);
    int daily_code =
        ArrayInt(cJSON_GetObjectItemCaseSensitive(daily, "weather_code"), 0, current_code);
    int code = daily_code >= 0 ? daily_code : current_code;

    out.valid = true;
    out.is_day = IntValue(current, "is_day", 1) != 0;
    out.code = code;
    out.kind = KindFromWmo(code);
    out.temperature = NumberValue(current, "temperature_2m", 0);
    out.temperature_max = ArrayNumber(cJSON_GetObjectItemCaseSensitive(daily, "temperature_2m_max"),
                                      0, out.temperature);
    out.temperature_min = ArrayNumber(cJSON_GetObjectItemCaseSensitive(daily, "temperature_2m_min"),
                                      0, out.temperature);
    out.feels_like = NumberValue(current, "apparent_temperature", out.temperature);
    out.humidity = IntValue(current, "relative_humidity_2m", 0);
    out.precipitation_probability =
        ArrayInt(cJSON_GetObjectItemCaseSensitive(daily, "precipitation_probability_max"), 0, 0);
    out.city = CONFIG_RICH_UI_WEATHER_CITY;
    out.condition = ConditionFromWmo(code);

    time_t now = time(nullptr);
    struct tm local = {};
    localtime_r(&now, &local);
    if (local.tm_year >= 2025 - 1900) {
        char updated[8];
        snprintf(updated, sizeof(updated), "%02d:%02d", local.tm_hour, local.tm_min);
        out.updated = updated;
    }

    cJSON_Delete(root);
    ESP_LOGI(TAG, "Weather updated: %.1f C, code=%d, humidity=%d%%", out.temperature, out.code,
             out.humidity);
    return true;
}

UiWeatherKind WeatherClient::KindFromWmo(int code) {
    if (code == 0) {
        return UiWeatherKind::kSunny;
    }
    if (code == 1 || code == 2) {
        return UiWeatherKind::kPartlyCloudy;
    }
    if (code == 3) {
        return UiWeatherKind::kCloudy;
    }
    if (code == 45 || code == 48) {
        return UiWeatherKind::kFog;
    }
    if ((code >= 51 && code <= 57)) {
        return UiWeatherKind::kDrizzle;
    }
    if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) {
        return UiWeatherKind::kRain;
    }
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) {
        return UiWeatherKind::kSnow;
    }
    if (code == 95 || code == 96 || code == 99) {
        return UiWeatherKind::kThunder;
    }
    return UiWeatherKind::kUnknown;
}

const char* WeatherClient::ConditionFromWmo(int code) {
    switch (code) {
        case 0:
            return "晴";
        case 1:
            return "大部晴朗";
        case 2:
            return "多云";
        case 3:
            return "阴";
        case 45:
        case 48:
            return "雾";
        case 51:
        case 53:
        case 55:
        case 56:
        case 57:
            return "毛毛雨";
        case 61:
            return "小雨";
        case 63:
            return "中雨";
        case 65:
        case 66:
        case 67:
            return "大雨";
        case 71:
            return "小雪";
        case 73:
            return "中雪";
        case 75:
        case 77:
            return "大雪";
        case 80:
        case 81:
        case 82:
            return "阵雨";
        case 85:
        case 86:
            return "阵雪";
        case 95:
        case 96:
        case 99:
            return "雷雨";
        default:
            return "未知";
    }
}
