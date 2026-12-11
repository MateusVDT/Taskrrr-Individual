#pragma once
#include <string>
#include <vector>

#include "Database.h"
#include "Reports.h"
#include "Widgets.h"

class TaskCache;
struct AppConfig;

// Aba "Relatórios": gera vários gráficos de uma vez, mostra no programa e exporta em PDF.
class ReportsView {
public:
    ReportsView(Database& db, TaskCache& tasks, AppConfig& cfg);
    void Draw();

private:
    void Generate();
    void RefreshAll();
    void ExportPdf();
    void SetPeriod(const std::string& isoFrom, const std::string& isoTo);
    void DrawControls();
    void DrawCharts();
    bool DrawCard(ChartInstance& c, float width);
    void LoadSaved();
    void DrawSaved();
    bool ComputeSaved(const SavedChart& s, ChartData& out);
    void AddSaved(int id);
    const SavedChart* FindSaved(int id) const;

    Database&  db_;
    TaskCache& tasks_;
    AppConfig& cfg_;

    char       from_[16] = {};
    char       to_[16]   = {};
    bool       reportSel_[kReportCount] = { true, false, false };
    bool       chartSel_[kChartCount]   = { true, false, true, false };   // Pizza + Waffle
    int        tipoSel_   = 0;   // 0 padrão do relatório, 1 Trabalho, 2 Interrupção, 3 Todos
    int        metricSel_ = 0;   // 0 padrão, 1 tempo, 2 quantidade
    int        tarefa_    = 0;
    TaskPicker picker_;
    int        scheme_    = 0;

    std::vector<ChartInstance> charts_;
    std::string                message_;
    bool                       messageOk_ = false;
    std::wstring               lastPdf_;

    std::vector<SavedChart>    saved_;
    bool                       savedLoaded_  = false;
    unsigned                   savedVersion_ = 0;
};
