#pragma once
#include <ctime>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "Database.h"
#include "HourFields.h"

class TaskCache;
struct AppConfig;

struct FormActions {
    std::function<void()> openManager;
    std::function<void()> quit;
};

// Janela de registro rápido: cronômetro (iniciar/encerrar) e lançamento manual.
class HoursForm {
public:
    HoursForm(Database& db, AppConfig& cfg, TaskCache& tasks, FormActions actions);
    void Draw();   // chamar entre ImGui::NewFrame() e ImGui::Render()

private:
    struct NoteBuf {
        char text[256] = {};
    };

    struct RowActions {
        int end       = 0;
        int discard   = 0;
        int interrupt = 0;
        int resume    = 0;
    };

    void SyncTimers();
    void DrawTimerTab();
    void DrawManualTab();
    void DrawStatus();
    void DrawFooter();
    void DrawPopups();
    void DrawTimerRow(const TimerRow& t, RowActions& act);

    bool HasTimerFor(int pessoa) const;
    void StartTimer();
    void BeginEndTimer(const TimerRow& t, const std::string& note);
    void BeginInterrupt(const TimerRow& t, const std::string& note);
    bool ConfirmInterrupt(std::string& err);
    void ResumeWork(const TimerRow& t, const std::string& note);
    bool FinishTimer(const TimerRow& t, const std::string& fim, const std::string& note,
                     std::string& err);
    void SaveManual();
    void OpenBackdate();
    bool StartBackdated(std::string& err);
    void DrawBackdatePopup();
    void SetStatus(bool ok, const std::string& msg);

    Database&   db_;
    AppConfig&  cfg_;
    TaskCache&  tasks_;
    FormActions actions_;

    HourFields  fields_;
    std::string status_;
    bool        statusOk_ = false;

    // Cronômetros em andamento
    std::vector<TimerRow>  timers_;
    bool                   timersLoaded_  = false;
    unsigned               timersVersion_ = 0;
    std::string            timersError_;
    std::map<int, NoteBuf> notes_;           // observação digitada em cada cronômetro
    std::time_t            nowT_ = 0;        // atualizados a cada quadro
    std::string            nowStr_;

    // Encerrar cronômetro iniciado em outro dia (pede a hora final)
    TimerRow    stopTimer_;
    std::string stopNote_;
    char        stopFim_[8] = {};
    std::string stopErr_;
    bool        openStop_   = false;

    // Interromper o apontamento vigente (abre uma interrupção na mesma tarefa)
    TimerRow    interruptTimer_;
    std::string interruptNote_;
    int         motivo_ = 0;
    char        interruptSolic_[64] = {};
    char        interruptObs_[128]  = {};
    std::string interruptErr_;
    bool        openInterrupt_ = false;

    // Iniciar a partir de um horário passado (hoje)
    bool      openBackdate_ = false;
    char      backdateTime_[8] = {};
    std::string backdateErr_;
    HoraEntry backdateBase_;   // tarefa, tipo e solicitante herdados

    // Descartar cronômetro (confirmação)
    int  discardId_   = 0;
    bool openDiscard_ = false;
};
