#pragma once
// Minimal self-contained test framework (no external dependency).
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace tf {
struct Case { std::string name; std::function<void()> fn; };
inline std::vector<Case>& registry() { static std::vector<Case> r; return r; }
struct Registrar { Registrar(const char* n, std::function<void()> f) { registry().push_back({n, std::move(f)}); } };
struct Failure { std::string msg; };
}  // namespace tf

#define TEST(name)                                         \
    static void test_##name();                             \
    static tf::Registrar reg_##name(#name, test_##name);   \
    static void test_##name()

#define CHECK(cond) do { if (!(cond)) throw tf::Failure{std::string(__FILE__) + ":" + std::to_string(__LINE__) + ": CHECK(" #cond ")"}; } while (0)
#define CHECK_EQ(a, b) do { auto _a = (a); auto _b = (b); if (!(_a == _b)) { std::ostringstream _o; _o << __FILE__ << ":" << __LINE__ << ": " #a " == " #b "  (" << _a << " vs " << _b << ")"; throw tf::Failure{_o.str()}; } } while (0)
#define CHECK_THROWS(expr, ExType) do { bool _ok = false; try { (void)(expr); } catch (const ExType&) { _ok = true; } catch (...) {} if (!_ok) throw tf::Failure{std::string(__FILE__) + ":" + std::to_string(__LINE__) + ": expected " #ExType " from " #expr}; } while (0)
