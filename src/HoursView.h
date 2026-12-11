#pragma once
#include <string>
#include <vector>

#include "Database.h"
#include "HourFields.h"
#include "Widgets.h"

class TaskCache;

// Aba "Horas" do Gerenciador: filtrar, listar e editar lançamentos.
class HoursView {
public:
    HoursView(Database& db, TaskCache& tasks, int pessoaId);
    void Draw();

private:
    void Reload();
    void DrawFilters();
    void DrawTable();
    void DrawFooter();
    void DrawEditPopup();
    void DrawDeletePopup();
    void ClearFilters();
    HoraFilter CurrentFilter() const;
    void SetPeriod(const std::string& isoFrom, const std::string& isoTo);
    void DrawPeriodShortcuts();
    void DrawBuilder();
    void AddDraftSeries();
    void SaveDraftChart();
    void SortRows(const ImGuiTableSortSpecs* specs);
    std::vector<TaskRow> BuildSelectable(int currentTask);

    Database&  db_;
    TaskCache& tasks_;
    int        pessoaId_ = 1;   // a pessoa do INI: a versão individual só mostra esta

    // Filtros
    char       dataDe_[16]       = {};
    char       dataAte_[16]      = {};
    int        tarefa_           = 0;
    int        tipo_             = 0;     // 0 = todos; i+1 = kTipos[i]
    char       solicitante_[64]  = {};
    char       texto_[128]       = {};
    TaskPicker filterPicker_;
    bool       dirty_            = true;

    // Dados carregados
    std::vector<HoraRow> rows_;
    bool                 loaded_        = false;
    unsigned             loadedVersion_ = 0;
    bool                 resort_        = true;   // reaplicar a ordenação após recarregar
    int                  totalMinutes_  = 0;
    std::string          error_;
    std::string          message_;
    bool                 messageOk_     = false;

    // Edição
    HourFields           edit_;
    std::vector<TaskRow> editSelectable_;
    int                  editIndice_ = 0;
    bool                 openEdit_   = false;
    std::string          editErr_;

    // Exclusão (com confirmação)
    int                  deleteIndice_ = 0;
    bool                 openDelete_   = false;

    // Montar gráfico para Relatórios
    char                       chartName_[64]  = {};
    int                        chartModelo_    = 0;
    int                        chartMedida_    = 0;
    int                        chartAgrupar_   = 0;
    char                       seriesName_[64] = {};
    std::vector<DatasetSeries> draftSeries_;
};
