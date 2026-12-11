#include "Validation.h"

#include <cstdio>
#include <ctime>

namespace {

bool IsDigit(char c) { return c >= '0' && c <= '9'; }

bool ReadNumber(const char*& p, int minDigits, int maxDigits, int& out) {
    int count = 0;
    int value = 0;
    while (count < maxDigits && IsDigit(*p)) {
        value = value * 10 + (*p - '0');
        ++p;
        ++count;
    }
    if (count < minDigits) return false;
    out = value;
    return true;
}

bool Expect(const char*& p, char c) {
    if (*p != c) return false;
    ++p;
    return true;
}

int TimeToMinutes(const std::string& hm) {
    if (hm.size() != 5 || hm[2] != ':') return -1;
    if (!IsDigit(hm[0]) || !IsDigit(hm[1]) || !IsDigit(hm[3]) || !IsDigit(hm[4])) return -1;
    const int h = (hm[0] - '0') * 10 + (hm[1] - '0');
    const int m = (hm[3] - '0') * 10 + (hm[4] - '0');
    if (h > 23 || m > 59) return -1;
    return h * 60 + m;
}

char LowerAscii(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : c; }

bool IsLeap(int y) { return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0); }

bool IsValidDate(int d, int m, int y) {
    if (y < 1900 || y > 2100 || m < 1 || m > 12 || d < 1) return false;
    static const int kDays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    int maxDay = kDays[m - 1];
    if (m == 2 && IsLeap(y)) maxDay = 29;
    return d <= maxDay;
}

} // namespace

bool ParseDateBR(const char* text, std::string& iso) {
    if (!text) return false;
    const char* p = text;
    int d = 0, m = 0, y = 0;
    if (!ReadNumber(p, 1, 2, d) || !Expect(p, '/') ||
        !ReadNumber(p, 1, 2, m) || !Expect(p, '/') ||
        !ReadNumber(p, 4, 4, y) || *p != '\0') {
        return false;
    }
    if (!IsValidDate(d, m, y)) return false;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", y, m, d);
    iso = buf;
    return true;
}

bool ParseTimeHM(const char* text, std::string& normalized) {
    if (!text) return false;
    const char* p = text;
    int h = 0, min = 0;
    if (!ReadNumber(p, 1, 2, h)) return false;
    if (*p != ':' && *p != ',' && *p != '.') return false;
    ++p;
    if (!ReadNumber(p, 2, 2, min) || *p != '\0') return false;
    if (h > 23 || min > 59) return false;
    char buf[16];
    std::snprintf(buf, sizeof buf, "%02d:%02d", h, min);
    normalized = buf;
    return true;
}

std::string TrimCopy(const char* text) {
    if (!text) return std::string();
    const std::string s(text);
    const char* ws = " \t\r\n";
    const std::size_t b = s.find_first_not_of(ws);
    if (b == std::string::npos) return std::string();
    const std::size_t e = s.find_last_not_of(ws);
    return s.substr(b, e - b + 1);
}

std::string TodayBR() {
    const std::time_t t = std::time(nullptr);
    const std::tm* lt = std::localtime(&t);
    if (!lt) return std::string();
    char buf[32];
    std::snprintf(buf, sizeof buf, "%02d/%02d/%04d", lt->tm_mday, lt->tm_mon + 1, lt->tm_year + 1900);
    return buf;
}

std::string NowHM() {
    const std::time_t t = std::time(nullptr);
    const std::tm* lt = std::localtime(&t);
    if (!lt) return std::string();
    char buf[16];
    std::snprintf(buf, sizeof buf, "%02d:%02d", lt->tm_hour, lt->tm_min);
    return buf;
}

std::string IsoToBR(const std::string& iso) {
    if (iso.size() != 10 || iso[4] != '-' || iso[7] != '-') return iso;
    return iso.substr(8, 2) + "/" + iso.substr(5, 2) + "/" + iso.substr(0, 4);
}

int DurationMinutes(const std::string& inicio, const std::string& fim) {
    const int a = TimeToMinutes(inicio);
    const int b = TimeToMinutes(fim);
    if (a < 0 || b < 0 || b < a) return 0;
    return b - a;
}

std::string FormatDuration(int minutes) {
    if (minutes < 0) minutes = 0;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%dh%02d", minutes / 60, minutes % 60);
    return buf;
}

std::string FlattenLines(const std::string& text) {
    std::string r = text;
    for (char& ch : r) {
        if (ch == '\r' || ch == '\n' || ch == '\t') ch = ' ';
    }
    return r;
}

bool ContainsNoCase(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) return true;
    if (needle.size() > haystack.size()) return false;
    std::string h = haystack, n = needle;
    for (char& ch : h) ch = LowerAscii(ch);
    for (char& ch : n) ch = LowerAscii(ch);
    return h.find(n) != std::string::npos;
}

std::string NowDateTimeLocal() {
    const std::time_t t = std::time(nullptr);
    const std::tm* lt = std::localtime(&t);
    if (!lt) return std::string();
    char buf[96];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d:%02d", lt->tm_year + 1900,
                  lt->tm_mon + 1, lt->tm_mday, lt->tm_hour, lt->tm_min, lt->tm_sec);
    return buf;
}

bool ParseDateTimeLocal(const std::string& s, std::time_t& out) {
    if (s.size() != 19 || s[4] != '-' || s[7] != '-' || s[10] != ' ' || s[13] != ':' ||
        s[16] != ':') {
        return false;
    }
    int v[6];
    const int pos[6] = { 0, 5, 8, 11, 14, 17 };
    const int len[6] = { 4, 2, 2, 2, 2, 2 };
    for (int i = 0; i < 6; ++i) {
        int n = 0;
        for (int k = 0; k < len[i]; ++k) {
            const char ch = s[static_cast<size_t>(pos[i] + k)];
            if (!IsDigit(ch)) return false;
            n = n * 10 + (ch - '0');
        }
        v[i] = n;
    }
    if (v[1] < 1 || v[1] > 12 || v[2] < 1 || v[2] > 31 || v[3] > 23 || v[4] > 59 || v[5] > 59) {
        return false;
    }
    std::tm tmv = {};
    tmv.tm_year  = v[0] - 1900;
    tmv.tm_mon   = v[1] - 1;
    tmv.tm_mday  = v[2];
    tmv.tm_hour  = v[3];
    tmv.tm_min   = v[4];
    tmv.tm_sec   = v[5];
    tmv.tm_isdst = -1;
    const std::time_t t = std::mktime(&tmv);
    if (t == static_cast<std::time_t>(-1)) return false;
    out = t;
    return true;
}

std::string FormatElapsed(long long seconds) {
    if (seconds < 0) seconds = 0;
    const int total = static_cast<int>(seconds > 2000000000LL ? 2000000000LL : seconds);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%02d:%02d:%02d", total / 3600, (total % 3600) / 60, total % 60);
    return buf;
}

int CompareNoCase(const std::string& a, const std::string& b) {
    const std::size_t n = a.size() < b.size() ? a.size() : b.size();
    for (std::size_t i = 0; i < n; ++i) {
        const unsigned char x = static_cast<unsigned char>(LowerAscii(a[i]));
        const unsigned char y = static_cast<unsigned char>(LowerAscii(b[i]));
        if (x != y) return x < y ? -1 : 1;
    }
    if (a.size() == b.size()) return 0;
    return a.size() < b.size() ? -1 : 1;
}

int HMToMinutes(const std::string& hm) { return TimeToMinutes(hm); }

std::string MinutesToHM(int minutes) {
    if (minutes < 0) minutes = 0;
    if (minutes > 23 * 60 + 59) minutes = 23 * 60 + 59;
    char buf[16];
    std::snprintf(buf, sizeof buf, "%02d:%02d", minutes / 60, minutes % 60);
    return buf;
}

TextTerms ParseTextTerms(const std::string& text) {
    TextTerms out;
    auto flush = [&out](const std::string& raw) {
        const std::string::size_type a = raw.find_first_not_of(" \t");
        if (a == std::string::npos) return;
        const std::string t = raw.substr(a, raw.find_last_not_of(" \t") - a + 1);
        if (t[0] == '!') {
            const std::string::size_type b = t.find_first_not_of(" \t", 1);
            if (b != std::string::npos) out.exclude.push_back(t.substr(b));
        } else {
            out.include.push_back(t);
        }
    };
    std::string cur;
    for (char c : text) {
        if (c == ',') {
            flush(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    flush(cur);
    return out;
}
