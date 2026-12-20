#include "UtcText.h"

#include <cstdio>

namespace fr {

std::string UtcText(std::chrono::system_clock::time_point p_At) {
    using namespace std::chrono;
    const sys_seconds s_At = floor<seconds>(p_At);
    const sys_days s_Day = floor<days>(s_At);
    const year_month_day s_Date(s_Day);
    const hh_mm_ss<seconds> s_Time(s_At - s_Day);
    char s_Text[32] {};
    std::snprintf(s_Text, sizeof(s_Text), "%04d-%02u-%02uT%02d:%02d:%02dZ", static_cast<int>(s_Date.year()),
                  static_cast<unsigned>(s_Date.month()), static_cast<unsigned>(s_Date.day()),
                  static_cast<int>(s_Time.hours().count()), static_cast<int>(s_Time.minutes().count()),
                  static_cast<int>(s_Time.seconds().count()));
    return s_Text;
}

} // namespace fr
