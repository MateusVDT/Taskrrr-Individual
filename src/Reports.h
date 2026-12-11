#pragma once
#include <string>
#include <vector>

#include "Database.h"

// Lógica dos relatórios (sem interface): tipos, preparo dos dados e geometria dos gráficos.

enum class ReportKind { Atividades = 0, Interrupcoes = 1, Solicitantes = 2 };
enum class ChartKind  { Pizza = 0, Rosca = 1, Waffle = 2, Barras = 3 };
enum class Metric     { Padrao = 0, Tempo = 1, Quantidade = 2 };

inline constexpr int kReportCount = 3;
inline constexpr int kChartCount  = 4;

const char* ReportName(ReportKind r);
const char* ChartName(ChartKind c);

struct ChartSpec {
    ReportKind  report = ReportKind::Atividades;
    ChartKind   chart  = ChartKind::Pizza;
    std::string de;                    // AAAA-MM-DD
    std::string ate;                   // AAAA-MM-DD
    int         tipo   = 0;            // -1 todos, 0 Trabalho, 1 Interrupção (Atividades/Solicitantes)
    Metric      metric = Metric::Padrao;
    int         tarefa = 0;            // Interrupções: 0 = por tarefa; > 0 = por solicitante dessa tarefa
    int         scheme = 0;            // esquema de cores (ColorSchemes.h)
};

struct Slice {
    std::string label;
    double      value   = 0;           // horas (tempo) ou quantidade
    long long   minutes = 0;
    int         count   = 0;
    bool        others  = false;       // fatia "Outros"
};

struct ChartData {
    std::string        title;
    std::string        subtitle;
    std::string        countUnit;      // "inputs" ou "interrupções"
    bool               byTime       = true;
    std::vector<Slice> slices;         // do maior para o menor; "Outros" por último
    double             total        = 0;
    long long          totalMinutes = 0;
    int                totalCount   = 0;
};

// Um gráfico gerado: o que foi pedido e os dados calculados.
struct ChartInstance {
    ChartSpec spec;
    ChartData data;
    int       savedId = 0;   // > 0: gráfico salvo (aba Horas), recalculado ao atualizar
};

// Métrica efetiva: Padrão = tempo, exceto em "Interrupções" (quantidade).
bool ResolveByTime(const ChartSpec& spec);

// Consulta ao banco equivalente à especificação.
ReportQuery MakeQuery(const ChartSpec& spec, int pessoa);

// Monta os dados do gráfico. 'taskLabel' = rótulo da tarefa escolhida (só para o título).
ChartData BuildChartData(const ChartSpec& spec, const std::vector<ReportItem>& items,
                         const std::string& taskLabel, int maxSlices = 12);

// Gráfico salvo: 'slices' traz rótulo, minutos e quantidade; o valor segue 'byTime'.
ChartData BuildSavedChartData(const std::string& title, const std::string& subtitle, bool byTime,
                              std::vector<Slice> slices, int maxSlices = 12);

std::string SliceValueText(const ChartData& d, const Slice& s);   // "12h30" ou "34"
std::string PercentText(double fraction);                          // 0.345 -> "34,5%"
std::string TotalText(const ChartData& d);

// Distribui 'cells' células proporcionalmente aos valores (maior resto). Soma = cells.
// Todo valor > 0 recebe pelo menos 1 célula (quando há células suficientes).
std::vector<int> WaffleCells(const std::vector<double>& values, int cells = 100);

// Arcos de cada fatia em radianos: começa no topo (-pi/2) e segue no sentido horário.
struct SliceArc {
    double a0 = 0;
    double a1 = 0;
};
std::vector<SliceArc> SliceArcs(const std::vector<Slice>& slices);
