#include "Config.h"

#ifndef NOMINMAX
#define NOMINMAX   // evita as macros min/max do Windows (conflitam com std::min/std::max)
#endif
#include <windows.h>

#include <vector>

namespace {

std::wstring ReadString(const std::wstring& ini, const wchar_t* section, const wchar_t* key,
                        const wchar_t* def) {
    std::vector<wchar_t> buf(4096, L'\0');
    const DWORD n = GetPrivateProfileStringW(section, key, def, buf.data(),
                                             static_cast<DWORD>(buf.size()), ini.c_str());
    return std::wstring(buf.data(), n);
}

int ReadInt(const std::wstring& ini, const wchar_t* section, const wchar_t* key, int def) {
    return static_cast<int>(GetPrivateProfileIntW(section, key, def, ini.c_str()));
}

void WriteString(const std::wstring& ini, const wchar_t* section, const wchar_t* key,
                 const std::wstring& value) {
    WritePrivateProfileStringW(section, key, value.c_str(), ini.c_str());
}

// Chaves dos dias no INI, na ordem segunda..domingo.
const wchar_t* const kDayKeys[7] = { L"Seg", L"Ter", L"Qua", L"Qui", L"Sex", L"Sab", L"Dom" };

bool IsAbsolutePath(const std::wstring& p) {
    if (p.size() >= 2 && p[1] == L':') return true;
    return !p.empty() && (p[0] == L'\\' || p[0] == L'/');
}

} // namespace

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
                                      nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
                        &s[0], n, nullptr, nullptr);
    return s;
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &w[0], n);
    return w;
}

bool LoadConfig(AppConfig& cfg) {
    std::vector<wchar_t> buf(32768, L'\0');
    const DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (len == 0 || len >= buf.size()) return false;

    const std::wstring exe(buf.data(), len);
    const size_t slash = exe.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return false;

    const std::wstring dir = exe.substr(0, slash);
    std::wstring stem = exe.substr(slash + 1);
    const size_t dot = stem.find_last_of(L'.');
    if (dot != std::wstring::npos) stem.erase(dot);

    cfg.iniPath = dir + L"\\" + stem + L".ini";
    const std::wstring& ini = cfg.iniPath;

    if (GetFileAttributesW(ini.c_str()) == INVALID_FILE_ATTRIBUTES) {
        WriteString(ini, L"Database", L"File", L"horas.db");
        WriteString(ini, L"Pessoa", L"ID", L"1");
        WriteString(ini, L"Appearance", L"Theme", L"padrao");
        WriteString(ini, L"Tasks", L"HideClosed", L"1");
        WriteString(ini, L"Charts", L"ColorScheme", L"vibrante");
        WriteString(ini, L"Language", L"Code", L"auto");
        {
            const WeekSchedule def = DefaultWeekSchedule();
            for (int i = 0; i < 7; ++i) {
                WriteString(ini, L"Horarios", kDayKeys[i], Utf8ToWide(FormatDaySchedule(def.day[i])));
            }
        }
        WriteString(ini, L"Review", L"GapMinutes", L"5");
        WriteString(ini, L"Window", L"Width", L"560");
        WriteString(ini, L"Window", L"Height", L"640");
        WriteString(ini, L"Manager", L"Width", L"1100");
        WriteString(ini, L"Manager", L"Height", L"680");
        WriteString(ini, L"Window", L"StartHidden", L"0");
        WriteString(ini, L"Defaults", L"Solicitante", L"");
    }

    std::wstring file = ReadString(ini, L"Database", L"File", L"horas.db");
    if (file.empty()) file = L"horas.db";
    cfg.dbPath = IsAbsolutePath(file) ? file : dir + L"\\" + file;

    cfg.windowWidth   = ReadInt(ini, L"Window", L"Width", 560);
    cfg.windowHeight  = ReadInt(ini, L"Window", L"Height", 640);
    cfg.managerWidth  = ReadInt(ini, L"Manager", L"Width", 1100);
    cfg.managerHeight = ReadInt(ini, L"Manager", L"Height", 680);
    ClampWindowSizes(cfg);

    cfg.theme = WideToUtf8(ReadString(ini, L"Appearance", L"Theme", L"padrao"));
    if (cfg.theme.empty()) cfg.theme = "padrao";
    cfg.hideClosedDefault = ReadInt(ini, L"Tasks", L"HideClosed", 1) != 0;
    cfg.colorScheme = WideToUtf8(ReadString(ini, L"Charts", L"ColorScheme", L"vibrante"));
    if (cfg.colorScheme.empty()) cfg.colorScheme = "vibrante";
    cfg.language = WideToUtf8(ReadString(ini, L"Language", L"Code", L"auto"));
    if (cfg.language.empty()) cfg.language = "auto";

    // Gabarito de horários por dia da semana (padrão: 07:00-11:45 e 13:00-17:00, seg-sex).
    cfg.schedule = DefaultWeekSchedule();
    for (int i = 0; i < 7; ++i) {
        DaySchedule d;
        if (ParseDaySchedule(WideToUtf8(ReadString(ini, L"Horarios", kDayKeys[i], L"")), d)) {
            cfg.schedule.day[i] = d;
        }
    }
    cfg.gapMinutes = ClampValue(ReadInt(ini, L"Review", L"GapMinutes", 5), 1, 120);
    cfg.startHidden  = ReadInt(ini, L"Window", L"StartHidden", 0) != 0;

    // ID da pessoa: cria [Pessoa] ID=1 se o INI ainda não tiver um ID válido
    // (aproveitando o valor antigo de [Defaults] Pessoa, se existir).
    const int iniId = ReadInt(ini, L"Pessoa", L"ID", 0);
    const std::wstring legacyRaw = ReadString(ini, L"Defaults", L"Pessoa", L"");
    cfg.pessoaId = ResolvePessoaId(iniId, ReadInt(ini, L"Defaults", L"Pessoa", 0));
    if (cfg.pessoaId != iniId) WriteString(ini, L"Pessoa", L"ID", std::to_wstring(cfg.pessoaId));
    if (!legacyRaw.empty()) WritePrivateProfileStringW(L"Defaults", L"Pessoa", nullptr, ini.c_str());
    cfg.lastSolicitante = WideToUtf8(ReadString(ini, L"Defaults", L"Solicitante", L""));
    return true;
}

void SaveLastUsed(const AppConfig& cfg) {
    if (cfg.iniPath.empty()) return;
    WriteString(cfg.iniPath, L"Defaults", L"Solicitante", Utf8ToWide(cfg.lastSolicitante));
}

void SaveSettings(const AppConfig& cfg) {
    if (cfg.iniPath.empty()) return;
    const std::wstring& ini = cfg.iniPath;
    WriteString(ini, L"Appearance", L"Theme", Utf8ToWide(cfg.theme));
    WriteString(ini, L"Tasks", L"HideClosed", cfg.hideClosedDefault ? L"1" : L"0");
    WriteString(ini, L"Charts", L"ColorScheme", Utf8ToWide(cfg.colorScheme));
    WriteString(ini, L"Language", L"Code", Utf8ToWide(cfg.language));
    WriteString(ini, L"Window", L"StartHidden", cfg.startHidden ? L"1" : L"0");
    WriteString(ini, L"Window", L"Width", std::to_wstring(cfg.windowWidth));
    WriteString(ini, L"Window", L"Height", std::to_wstring(cfg.windowHeight));
    WriteString(ini, L"Manager", L"Width", std::to_wstring(cfg.managerWidth));
    WriteString(ini, L"Manager", L"Height", std::to_wstring(cfg.managerHeight));
    for (int i = 0; i < 7; ++i) {
        WriteString(ini, L"Horarios", kDayKeys[i], Utf8ToWide(FormatDaySchedule(cfg.schedule.day[i])));
    }
    WriteString(ini, L"Review", L"GapMinutes", std::to_wstring(cfg.gapMinutes));
}
