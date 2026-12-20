#pragma once

// A UTC time as text, "YYYY-MM-DDTHH:MM:SSZ" (Freelancer Essentials' [essentials] last_active).

#include <chrono>
#include <string>

namespace fr {

// p_At, to the second (rounded down), in UTC.
std::string UtcText(std::chrono::system_clock::time_point p_At);

} // namespace fr
