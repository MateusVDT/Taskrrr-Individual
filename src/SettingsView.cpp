#include "SettingsView.h"

#include <cfloat>

#include "imgui.h"

#include <algorithm>

#include "ColorSchemes.h"
#include "Config.h"
#include "Lang.h"
#include "Review.h"
#include "Themes.h"
#include "Validation.h"
#include "Widgets.h"

namespace {

// Pasta "lang" ao lado do programa (mesma pasta do INI).
std::wstring LangDir(const AppConfig& c) {
    const size_t slash = c.iniPath.find_last_of(L"\\/");
    return (slash == std::wstring::npos ? std::wstring() : c.iniPath.substr(0, slash)) + L"\\lang";
}

} // namespace

void SettingsView::Draw() {
    const float u = ImGui::GetFontSize();

    auto row = [](const char* label) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::TableSetColumnIndex(1);
    };
    auto beginTable = [](const char* id) {
        if (!ImGui::BeginTable(id, 2)) return false;
        ImGui::TableSetupColumn("##r", ImGuiTableColumnFlags_WidthFixed, 16.0f * ImGui::GetFontSize());
        ImGui::TableSetupColumn("##c", ImGuiTableColumnFlags_WidthStretch);
        return true;
    };

    // ---- Aparência
    ImGui::SeparatorText(Tr("Aparência"));
    if (beginTable("##aparencia")) {
        row(Tr("Tema"));
        const int current = ThemeIndexById(cfg_.theme);
        ImGui::SetNextItemWidth(u * 16.0f);
        if (ImGui::BeginCombo("##tema", Tr(ThemeAt(current).name))) {
            for (int i = 0; i < ThemeCount(); ++i) {
                if (ImGui::Selectable(Tr(ThemeAt(i).name), i == current) && i != current) {
                    cfg_.theme = ThemeAt(i).id;
                    ++cfg_.themeRevision;   // cada janela reaplica o tema no próximo quadro
                    SaveSettings(cfg_);
                }
            }
            ImGui::EndCombo();
        }
        row(Tr("Idioma"));
        {
            const char* const labels[4] = { Tr("Automático (do sistema)"), Tr("Português (Brasil)"), Tr("English"), Tr("Français") };
            const char* const codes[4]  = { Tr("auto"), Tr("pt-BR"), Tr("en"), Tr("fr") };
            int langIdx = 0;
            for (int k = 0; k < 4; ++k) {
                if (cfg_.language == codes[k]) langIdx = k;
            }
            ImGui::SetNextItemWidth(u * 16.0f);
            if (ImGui::BeginCombo("##idioma", Tr(labels[langIdx]))) {
                for (int k = 0; k < 4; ++k) {
                    if (ImGui::Selectable(Tr(labels[k]), k == langIdx) && k != langIdx) {
                        cfg_.language = codes[k];
                        Lang::Load(LangDir(cfg_), Lang::Resolve(cfg_.language));
                        SaveSettings(cfg_);
                    }
                }
                ImGui::EndCombo();
            }
        }
        ImGui::EndTable();
    }

    // ---- Gráficos
    ImGui::SeparatorText(Tr("Gráficos"));
    if (beginTable("##graficos")) {
        row(Tr("Esquema de cores padrão"));
        int scheme = SchemeIndexById(cfg_.colorScheme);
        if (ColorSchemeCombo("##esquema", scheme, u * 16.0f)) {
            cfg_.colorScheme = SchemeAt(scheme).id;
            SaveSettings(cfg_);
        }
        ImGui::EndTable();
    }
    ImGui::TextDisabled("%s", Tr("Usado na linha do tempo da Revisão e como padrão ao gerar relatórios."));

    // ---- Janelas
    ImGui::SeparatorText(Tr("Janelas"));
    bool changed = false;
    if (beginTable("##janelas")) {
        row(Tr("Iniciar oculto na bandeja"));
        if (ImGui::Checkbox("##oculto", &cfg_.startHidden)) changed = true;

        auto size = [&](const char* label, const char* idW, const char* idH, int& w, int& h) {
            row(label);
            ImGui::SetNextItemWidth(u * 6.0f);
            ImGui::InputInt(idW, &w, 0, 0);
            if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
            ImGui::SameLine();
            ImGui::TextUnformatted(Tr("x"));
            ImGui::SameLine();
            ImGui::SetNextItemWidth(u * 6.0f);
            ImGui::InputInt(idH, &h, 0, 0);
            if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
        };
        size(Tr("Registro (largura x altura)"), "##rw", "##rh", cfg_.windowWidth, cfg_.windowHeight);
        size(Tr("Gerenciador (largura x altura)"), "##gw", "##gh", cfg_.managerWidth, cfg_.managerHeight);
        ImGui::EndTable();
    }
    ImGui::TextDisabled("%s", Tr("Os tamanhos e o início oculto valem na próxima vez que o programa abrir."));

    // ---- Tarefas
    ImGui::SeparatorText(Tr("Tarefas"));
    if (beginTable("##tarefas")) {
        row(Tr("Ocultar concluídas e canceladas"));
        if (ImGui::Checkbox("##ocultar", &cfg_.hideClosedDefault)) changed = true;
        ImGui::EndTable();
    }
    ImGui::TextDisabled("%s", Tr("Define o estado inicial da caixa na aba Tarefas (vale ao reabrir o programa)."));

    if (changed) {
        ClampWindowSizes(cfg_);
        SaveSettings(cfg_);
    }

    DrawSchedule();

    // ---- Informações (somente leitura)
    ImGui::SeparatorText(Tr("Informações"));
    if (beginTable("##info")) {
        row(Tr("Idioma em uso"));
        ImGui::TextWrapped("%s", Lang::Describe().c_str());
        row(Tr("Banco de dados"));
        ImGui::TextWrapped("%s", WideToUtf8(cfg_.dbPath).c_str());
        row(Tr("Arquivo INI"));
        ImGui::TextWrapped("%s", WideToUtf8(cfg_.iniPath).c_str());
        ImGui::EndTable();
    }
    ImGui::TextDisabled("%s", Tr("O caminho do banco e o arquivo de configuração ficam na pasta do programa."));
}

void SettingsView::RebuildEdits() {
    for (int d = 0; d < 7; ++d) {
        edits_[d].clear();
        for (const Interval& iv : cfg_.schedule.day[d].intervals) {
            IntervalEdit e;
            CopyToBuf(e.start, sizeof e.start, MinutesToHM(iv.start));
            CopyToBuf(e.end, sizeof e.end, MinutesToHM(iv.end));
            edits_[d].push_back(e);
        }
    }
    built_ = true;
}

void SettingsView::ScheduleChanged() {
    ++cfg_.scheduleRevision;
    SaveSettings(cfg_);
}

void SettingsView::DrawSchedule() {
    const char* const kNames[7] = { Tr("Segunda"), Tr("Terça"), Tr("Quarta"), Tr("Quinta"), Tr("Sexta"),
                                           Tr("Sábado"),  Tr("Domingo") };
    const float u = ImGui::GetFontSize();
    if (!built_) RebuildEdits();

    ImGui::SeparatorText(Tr("Horário de trabalho (gabarito da revisão)"));
    ImGui::TextDisabled("%s", Tr("Marque os dias em que você trabalha e ajuste os intervalos (sábado e domingo também podem ter expediente)."));

    bool dirty      = false;
    bool rebuild    = false;
    int  commitDay  = -1, commitIdx = -1;
    int  removeDay  = -1, removeIdx = -1;
    int  addDay     = -1;
    int  resetDay   = -1;

    if (ImGui::BeginTable("##horarios", 3)) {
        ImGui::TableSetupColumn("##dia", ImGuiTableColumnFlags_WidthFixed, u * 9.0f);
        ImGui::TableSetupColumn("##intervalos", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("##padrao", ImGuiTableColumnFlags_WidthFixed, u * 6.5f);

        for (int d = 0; d < 7; ++d) {
            DaySchedule& day = cfg_.schedule.day[d];
            ImGui::PushID(d);
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            if (ImGui::Checkbox(kNames[d], &day.enabled)) dirty = true;

            ImGui::TableSetColumnIndex(1);
            for (std::size_t i = 0; i < edits_[d].size(); ++i) {
                IntervalEdit& e = edits_[d][i];
                ImGui::PushID(static_cast<int>(i));

                ImGui::SetNextItemWidth(u * 4.2f);
                ImGui::InputTextWithHint("##ini", Tr("HH:MM"), e.start, sizeof e.start,
                                         ImGuiInputTextFlags_CallbackCharFilter, FilterTimeChars);
                if (ImGui::IsItemDeactivatedAfterEdit()) { commitDay = d; commitIdx = static_cast<int>(i); }

                ImGui::SameLine();
                ImGui::TextUnformatted("-");
                ImGui::SameLine();

                ImGui::SetNextItemWidth(u * 4.2f);
                ImGui::InputTextWithHint("##fim", Tr("HH:MM"), e.end, sizeof e.end,
                                         ImGuiInputTextFlags_CallbackCharFilter, FilterTimeChars);
                if (ImGui::IsItemDeactivatedAfterEdit()) { commitDay = d; commitIdx = static_cast<int>(i); }

                ImGui::SameLine();
                if (ImGui::SmallButton(Tr("x"))) { removeDay = d; removeIdx = static_cast<int>(i); }
                ImGui::SameLine(0.0f, u * 1.2f);

                ImGui::PopID();
            }
            if (ImGui::SmallButton(Tr("+ Intervalo"))) addDay = d;

            ImGui::TableSetColumnIndex(2);
            if (ImGui::SmallButton(Tr("Padrão"))) resetDay = d;

            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    // Edição de um horário: aplicada no lugar (sem reordenar); inválido volta ao valor anterior.
    if (commitDay >= 0 && commitIdx < static_cast<int>(cfg_.schedule.day[commitDay].intervals.size())) {
        IntervalEdit& e  = edits_[commitDay][static_cast<std::size_t>(commitIdx)];
        Interval&     iv = cfg_.schedule.day[commitDay].intervals[static_cast<std::size_t>(commitIdx)];
        std::string   s, f;
        if (ParseTimeHM(e.start, s) && ParseTimeHM(e.end, f) && HMToMinutes(s) < HMToMinutes(f)) {
            iv.start = HMToMinutes(s);
            iv.end   = HMToMinutes(f);
            scheduleMsg_.clear();
            dirty = true;
        } else {
            scheduleMsg_ = Tr("Horário inválido: use HH:MM e o início deve ser menor que o fim.");
        }
        CopyToBuf(e.start, sizeof e.start, MinutesToHM(iv.start));   // mostra o valor normalizado/revertido
        CopyToBuf(e.end, sizeof e.end, MinutesToHM(iv.end));
    }

    if (removeDay >= 0) {
        std::vector<Interval>& v = cfg_.schedule.day[removeDay].intervals;
        if (removeIdx < static_cast<int>(v.size())) v.erase(v.begin() + removeIdx);
        dirty = rebuild = true;
    }
    if (addDay >= 0) {
        std::vector<Interval>& v = cfg_.schedule.day[addDay].intervals;
        int start = 8 * 60;
        for (const Interval& iv : v) start = std::max(start, iv.end + 60);
        if (v.empty()) start = 8 * 60;
        if (start + 30 > 23 * 60 + 59) {
            scheduleMsg_ = Tr("Não há espaço para outro intervalo neste dia.");
        } else {
            v.push_back(Interval{ start, std::min(start + 60, 23 * 60 + 59) });
            scheduleMsg_.clear();
            dirty = rebuild = true;
        }
    }
    if (resetDay >= 0) {
        const bool enabled = cfg_.schedule.day[resetDay].enabled;
        cfg_.schedule.day[resetDay] = DefaultDaySchedule(enabled);
        scheduleMsg_.clear();
        dirty = rebuild = true;
    }

    // Tolerância da revisão
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(Tr("Avisar espaços sem inputs e horas extras acima de"));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(u * 4.5f);
    ImGui::InputInt("##gap", &cfg_.gapMinutes, 0, 0);
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        cfg_.gapMinutes = ClampValue(cfg_.gapMinutes, 1, 120);
        dirty = true;
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(Tr("minutos"));

    if (!scheduleMsg_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ColorErr());
        ImGui::TextUnformatted(scheduleMsg_.c_str());
        ImGui::PopStyleColor();
    }

    if (rebuild) RebuildEdits();
    if (dirty) ScheduleChanged();
}
