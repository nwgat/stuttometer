#pragma once

#include <windows.h>
#include <cstdarg>
#include <cstddef>
#include <cwchar>
#include <string>
#include <string_view>

#include "stuttometer/privilege_utils.hpp"

namespace stuttometer::gui {

// Stack-buffer wide-string formatting. Zero heap allocation for short strings.
// Returns character count written (excluding NUL), or 0 on failure.
template <std::size_t N>
inline int wfmt(wchar_t (&buf)[N], const wchar_t* fmt, ...) noexcept {
    if constexpr (N == 0) {
        return 0;
    }
    va_list args;
    va_start(args, fmt);
    const int n = _vsnwprintf_s(buf, N, _TRUNCATE, fmt, args);
    va_end(args);
    if (n >= 0) {
        return n;
    }
    return static_cast<int>(wcsnlen(buf, N - 1));
}

// Centralized UTF-8 to UTF-16 wide string conversion.
// Forwards to stuttometer::utf8_to_utf16.
inline std::wstring utf8_to_wide(std::string_view utf8) {
    return stuttometer::utf8_to_utf16(utf8);
}

// Parses a UTC timestamp string ("YYYY-MM-DDTHH:MM:SS[.mmm]Z" or "YYYY-MM-DD HH:MM:SS UTC")
// into a SYSTEMTIME in UTC. Returns false if the input does not match a supported format.
inline bool parse_utc_timestamp_to_systemtime(std::string_view ts, SYSTEMTIME& out_utc) noexcept {
    if (ts.size() < 19) return false;
    auto parse_digits = [&](size_t pos, size_t count, WORD& val) noexcept -> bool {
        if (pos + count > ts.size()) return false;
        unsigned v = 0;
        for (size_t i = 0; i < count; ++i) {
            const char c = ts[pos + i];
            if (c < '0' || c > '9') return false;
            v = v * 10u + static_cast<unsigned>(c - '0');
        }
        val = static_cast<WORD>(v);
        return true;
    };
    if (ts[4] != '-' || ts[7] != '-' || (ts[10] != 'T' && ts[10] != ' ') ||
        ts[13] != ':' || ts[16] != ':') {
        return false;
    }

    SYSTEMTIME st{};
    if (!parse_digits(0, 4, st.wYear) ||
        !parse_digits(5, 2, st.wMonth) ||
        !parse_digits(8, 2, st.wDay) ||
        !parse_digits(11, 2, st.wHour) ||
        !parse_digits(14, 2, st.wMinute) ||
        !parse_digits(17, 2, st.wSecond)) {
        return false;
    }

    if (st.wYear < 1601 || st.wMonth < 1 || st.wMonth > 12 ||
        st.wDay < 1 || st.wDay > 31 || st.wHour > 23 ||
        st.wMinute > 59 || st.wSecond > 59) {
        return false;
    }

    if (ts.size() > 19 && ts[19] == '.') {
        WORD ms = 0;
        size_t digits = 0;
        size_t pos = 20;
        while (pos < ts.size() && ts[pos] >= '0' && ts[pos] <= '9') {
            if (digits < 3) {
                ms = static_cast<WORD>(ms * 10u + static_cast<unsigned>(ts[pos] - '0'));
                ++digits;
            }
            ++pos;
        }
        while (digits > 0 && digits < 3) {
            ms = static_cast<WORD>(ms * 10u);
            ++digits;
        }
        st.wMilliseconds = ms;
    }

    out_utc = st;
    return true;
}

// Formats a UTC timestamp string using the machine's local timezone and user date/time locale.
// Falls back to the original string if parsing or formatting fails.
inline std::wstring format_utc_to_local_datetime(std::string_view utc_ts) {
    if (utc_ts.empty()) return L"N/A";
    SYSTEMTIME utc_st{};
    SYSTEMTIME local_st{};
    if (!parse_utc_timestamp_to_systemtime(utc_ts, utc_st) ||
        !SystemTimeToTzSpecificLocalTime(nullptr, &utc_st, &local_st)) {
        return utf8_to_wide(utc_ts);
    }

    wchar_t date_buf[64]{};
    wchar_t time_buf[64]{};
    const int dlen = GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &local_st, nullptr, date_buf, 64, nullptr);
    const int tlen = GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &local_st, nullptr, time_buf, 64);
    if (dlen > 0 && tlen > 0) {
        std::wstring result(date_buf);
        result.push_back(L' ');
        result.append(time_buf);
        return result;
    }
    return utf8_to_wide(utc_ts);
}

// Formats a UTC timestamp string as local machine time (respecting user timezone and 12/24h locale).
// Falls back to extracting the time component if parsing or formatting fails.
inline std::wstring format_utc_to_local_time(std::string_view utc_ts) {
    if (utc_ts.empty()) return L"";
    SYSTEMTIME utc_st{};
    SYSTEMTIME local_st{};
    if (parse_utc_timestamp_to_systemtime(utc_ts, utc_st) &&
        SystemTimeToTzSpecificLocalTime(nullptr, &utc_st, &local_st)) {
        wchar_t time_buf[64]{};
        if (GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &local_st, nullptr, time_buf, 64) > 0) {
            return std::wstring(time_buf);
        }
    }

    std::wstring fallback = utf8_to_wide(utc_ts);
    if (auto t_pos = fallback.find(L'T'); t_pos != std::wstring::npos) {
        fallback.erase(0, t_pos + 1);
    }
    if (!fallback.empty() && fallback.back() == L'Z') {
        fallback.pop_back();
    }
    return fallback;
}

} // namespace stuttometer::gui
