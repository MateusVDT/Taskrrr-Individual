#pragma once
#include <string>
#include <vector>

// Lógica de revisão (sem interface): gabarito semanal e análise de um dia.

struct Interval {
    int start = 0;   // minutos desde 00:00
    int end   = 0;   // exclusivo; start < end
};

struct DaySchedule {
    bool                  enabled = false;
    std::vector<Interval> intervals;   // ordenados e sem sobreposição
};

struct WeekSchedule {
    DaySchedule day[7];   // 0 = segunda ... 6 = domingo
};

// Padrão: 07:00-11:45 e 13:00-17:00. Seg-sex ativos; sáb e dom desativados.
DaySchedule  DefaultDaySchedule(bool enabled);
WeekSchedule DefaultWeekSchedule();

// Ordena, descarta intervalos inválidos e funde os que se sobrepõem ou se tocam.
void NormalizeIntervals(std::vector<Interval>& v);

// "1|07:00-11:45|13:00-17:00" (1 = dia ativo). Parse devolve false se malformado.
std::string FormatDaySchedule(const DaySchedule& d);
bool        ParseDaySchedule(const std::string& text, DaySchedule& out);

// "07:00-11:45, 13:00-17:00"
std::string IntervalsText(const std::vector<Interval>& v);

int WeekdayIndex(int year, int month, int day);   // 0 = segunda ... 6 = domingo
int DaysInMonth(int year, int month);

// Distribui intervalos em raias sem sobreposição (guloso). Devolve a raia de cada item
// (mesma ordem da entrada) e o total de raias; usada na linha do tempo do dia.
std::vector<int> AssignLanes(const std::vector<Interval>& items, int& laneCount);

// ---- Análise de um dia

struct Entry {
    int start  = 0;   // minutos
    int end    = 0;
    int tarefa = 0;
    int tipo   = 0;
};

enum class WarnKind {
    NoInputs,          // nenhum input em um dia com horário definido
    MissingSchedule,   // horário definido sem inputs (antes do primeiro / depois do último)
    Gap,               // espaço sem inputs entre dois inputs, dentro do horário definido
    Duplicate,         // inputs idênticos
    Overlap,           // inputs que se sobrepõem
    Overtime           // inputs fora do horário definido
};

struct Warning {
    WarnKind    kind    = WarnKind::Gap;
    int         start   = -1;
    int         end     = -1;
    int         minutes = 0;
    std::string text;
};

struct DayReview {
    int                  scheduledMinutes = 0;   // previsto no gabarito (dia inteiro)
    int                  dueMinutes       = 0;   // previsto já cobrável (hoje: até agora; futuro: 0)
    int                  workedMinutes    = 0;   // coberto por inputs (sem contar sobreposição)
    int                  overtimeMinutes  = 0;   // inputs fora do horário
    std::vector<Warning> warnings;
};

// gapMinutes: só avisa quando o espaço (ou a hora extra) for MAIOR que isso.
// capMinute: -1 = o dia já passou; >= 0 = hoje (só cobra o horário até esse minuto);
//            0 também serve para dias futuros (nada é cobrado).
DayReview AnalyzeDay(const DaySchedule& schedule, std::vector<Entry> entries, int gapMinutes,
                     int capMinute);
