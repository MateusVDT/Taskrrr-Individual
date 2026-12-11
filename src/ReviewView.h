#pragma once
#include <set>
#include <string>
#include <vector>

#include "Database.h"
#include "HourFields.h"
#include "Review.h"

class TaskCache;
struct AppConfig;

// Aba "Revisão" do Gerenciador: visão mensal dos MEUS inputs (pessoa do INI) com avisos de
// espaços sem inputs, duplicados, falta de inputs no horário definido e horas extras.
class ReviewView {
public:
    ReviewView(Database& db, TaskCache& tasks, AppConfig& cfg);
    void Draw();

private:
    struct DayInfo {
        std::string      iso;                 // AAAA-MM-DD
        int              day     = 0;
        int              weekday = 0;         // 0 = segunda
        bool             today   = false;
        bool             future  = false;
        bool             dayOff  = false;     // folga marcada
        DaySchedule      effective;           // gabarito aplicado (desativado em folga)
        std::vector<int> rows;                // índices em rows_, por horário de início
        DayReview        review;
    };

    void Reload();
    void Analyze(const std::string& now);
    void SetMonth(int year, int month);
    void DrawHeader();
    void DrawSummary();
    void DrawDays(float height);
    void DrawDetail();
    void DrawTimeline(const DayInfo& d);
    void BeginAdd(const DayInfo& d, int startMinutes, int endMinutes);
    void BeginEdit(const HoraRow& row);
    void DrawEditPopup(const char* name, bool adding);
    void BeginDelete(int indice);
    void DrawDeletePopup();

    Database&  db_;
    TaskCache& tasks_;
    AppConfig& cfg_;

    int year_     = 2000;
    int month_    = 1;
    int selected_ = 1;   // dia do mês selecionado

    std::vector<HoraRow>  rows_;
    std::set<std::string> daysOff_;
    std::vector<DayInfo>  days_;

    unsigned    loadedVersion_ = 0;
    unsigned    seenRevision_  = 0;
    int         loadedPessoa_  = 0;
    bool        needReload_    = true;
    bool        needAnalyze_   = true;
    std::string stamp_;          // "AAAA-MM-DD HH:MM": reanalisa a cada minuto (hoje muda)
    // Adicionar / editar inputs
    HourFields           editFields_;
    std::vector<TaskRow> editSelectable_;
    int                  editIndice_ = 0;
    std::string          editErr_;
    bool                 openAdd_  = false;
    bool                 openEdit_ = false;

    std::string error_;
    int                  deleteIndice_ = 0;
    bool                 openDelete_   = false;

    std::string message_;
    bool        messageOk_     = false;
};
