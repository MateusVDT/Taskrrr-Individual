#pragma once
#include <ctime>
#include <string>
#include <vector>

#include "Database.h"

struct TrayStatus {
    bool        running = false;
    std::time_t start   = 0;
    std::string label;          // ex.: "Trabalho #A00001"
};

// Primeiro cronômetro da pessoa (o banco garante um por pessoa).
TrayStatus ComputeTrayStatus(const std::vector<TimerRow>& timers, int pessoa);

// "Registro de Horas" ou "Registro de Horas - Trabalho #A00001 - 1h05 contando" (UTF-8).
std::string TrayTooltipText(const TrayStatus& status, std::time_t now);
