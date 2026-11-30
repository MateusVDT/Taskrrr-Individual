#pragma once
#include <string>
#include <vector>

struct AppConfig;

// Aba "Configurações" do Gerenciador: tema, janelas e opções gravadas no INI.
class SettingsView {
public:
    explicit SettingsView(AppConfig& cfg) : cfg_(cfg) {}
    void Draw();

private:
    struct IntervalEdit {
        char start[8] = {};
        char end[8]   = {};
    };

    void DrawSchedule();
    void RebuildEdits();
    void ScheduleChanged();   // regrava o INI e avisa a aba Revisão

    AppConfig&                cfg_;
    std::vector<IntervalEdit> edits_[7];   // espelha cfg_.schedule (mesma ordem)
    bool                      built_ = false;
    std::string               scheduleMsg_;
};
