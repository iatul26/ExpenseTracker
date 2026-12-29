#include "util/DateUtil.h"

#include <cctype>
#include <cstdio>
#include <ctime>

namespace et::date {

namespace {
bool isLeap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
std::string fmt(int y, int m, int d) {
    char buf[48];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", y, m, d);
    return buf;
}
std::tm localNow() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return tm;
}
}  // namespace

int daysInMonth(int year, int month) {
    static const int d[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return (month == 2 && isLeap(year)) ? 29 : d[month - 1];
}

bool isValid(const std::string& s) {
    if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
    for (size_t i : {0u, 1u, 2u, 3u, 5u, 6u, 8u, 9u})
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
    const int y = std::stoi(s.substr(0, 4)), m = std::stoi(s.substr(5, 2)), d = std::stoi(s.substr(8, 2));
    if (y < 1900 || y > 2200 || m < 1 || m > 12 || d < 1) return false;
    return d <= daysInMonth(y, m);
}

std::string today() {
    const std::tm tm = localNow();
    return fmt(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
}
int currentYear() { return localNow().tm_year + 1900; }
int currentMonth() { return localNow().tm_mon + 1; }

std::string monthStart(int y, int m) { return fmt(y, m, 1); }
std::string monthEnd(int y, int m) { return fmt(y, m, daysInMonth(y, m)); }
std::string nextMonthStart(int y, int m) { return m == 12 ? fmt(y + 1, 1, 1) : fmt(y, m + 1, 1); }
std::string yearStart(int y) { return fmt(y, 1, 1); }
std::string yearEnd(int y) { return fmt(y, 12, 31); }

}  // namespace et::date
