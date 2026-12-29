#pragma once
#include <string>

namespace et::date {

bool isValid(const std::string& isoDate);            // strict YYYY-MM-DD with real calendar check
std::string today();                                 // local date, YYYY-MM-DD
int currentYear();
int currentMonth();
int daysInMonth(int year, int month);
std::string monthStart(int year, int month);         // YYYY-MM-01
std::string monthEnd(int year, int month);           // last day of month
std::string nextMonthStart(int year, int month);     // first day of following month (exclusive upper bound)
std::string yearStart(int year);
std::string yearEnd(int year);

}  // namespace et::date
