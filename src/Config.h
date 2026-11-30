#pragma once
#include <string>

#include "Review.h"

struct AppConfig {
    std::wstring iniPath;
    std::wstring dbPath;
    int          windowWidth     = 560;
    int          windowHeight    = 640;
    int          managerWidth    = 1100;
    int          managerHeight   = 680;
    bool         startHidden     = false;
    std::string  theme           = "padrao";   // id do tema (Themes.h)
    std::string  colorScheme     = "vibrante"; // esquema de cores dos gráficos (ColorSchemes.h)
    std::string  language        = "auto";     // "auto", "pt-BR", "en" ou "fr" ([Language] Code)
    unsigned     themeRevision   = 0;          // aumenta a cada troca de tema
    bool         hideClosedDefault = true;     // Tarefas: ocultar concluídas e canceladas
    WeekSchedule schedule = DefaultWeekSchedule();   // gabarito de horários ([Horarios])
    int          gapMinutes       = 5;         // tolerância da revisão ([Review] GapMinutes)
    unsigned     scheduleRevision = 0;         // aumenta quando o gabarito/tolerância mudam
    int          pessoaId        = 1;     // [Pessoa] ID no INI (não editável na tela)
    std::string  lastSolicitante;     // UTF-8
};

// ID efetivo da pessoa: o do INI se for válido (> 0); senão o valor antigo de
// [Defaults] Pessoa (migração) se for válido; senão 1.
inline int ResolvePessoaId(int fromIni, int legacy) {
    if (fromIni > 0) return fromIni;
    if (legacy > 0) return legacy;
    return 1;
}

inline int ClampValue(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

inline void ClampWindowSizes(AppConfig& c) {
    c.windowWidth   = ClampValue(c.windowWidth, 520, 2000);
    c.windowHeight  = ClampValue(c.windowHeight, 620, 2000);
    c.managerWidth  = ClampValue(c.managerWidth, 760, 4000);
    c.managerHeight = ClampValue(c.managerHeight, 460, 3000);
}

// Cria <exe>.ini ao lado do executável se não existir e carrega os valores.
bool LoadConfig(AppConfig& cfg);
void SaveLastUsed(const AppConfig& cfg);
void SaveSettings(const AppConfig& cfg);   // tema, janelas e opções da aba Configurações

std::string  WideToUtf8(const std::wstring& w);
std::wstring Utf8ToWide(const std::string& s);
