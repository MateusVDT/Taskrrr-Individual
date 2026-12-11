#include "HourFields.h"
#include "Lang.h"

#include <cfloat>

#include "imgui.h"

#include "Validation.h"

void HourFields::Reset(int pessoa, const std::string& solicitante) {
    pessoa_ = pessoa;
    CopyToBuf(solicitante_, sizeof solicitante_, solicitante);
    ClearEntry();
}

// Limpa data, horários e observação. A tarefa NÃO é limpa: a última escolhida fica na
// memória até que outra seja selecionada (facilita vários lançamentos seguidos).
void HourFields::ClearEntry() {
    tipo_   = 0;
    CopyToBuf(data_, sizeof data_, TodayBR());
    inicio_[0] = '\0';
    fim_[0]    = '\0';
    obs_[0]    = '\0';
}

void HourFields::Load(const HoraRow& row) {
    pessoa_ = row.e.pessoa;
    tarefa_ = row.e.tarefa;
    tipo_   = IndexOfLabel(kTipos, kTipoCount, row.e.tipo);
    if (tipo_ < 0) tipo_ = 0;
    CopyToBuf(solicitante_, sizeof solicitante_, row.e.solicitante);
    CopyToBuf(data_, sizeof data_, IsoToBR(row.e.data));
    CopyToBuf(inicio_, sizeof inicio_, row.e.inicio);
    CopyToBuf(fim_, sizeof fim_, row.e.fim);
    CopyToBuf(obs_, sizeof obs_, row.e.observacao);
}

void HourFields::PrepareNext(const std::string& lastFim) {
    CopyToBuf(inicio_, sizeof inicio_, lastFim);
    fim_[0] = '\0';
    obs_[0] = '\0';
}

void HourFields::SetDateIso(const std::string& iso) {
    CopyToBuf(data_, sizeof data_, IsoToBR(iso));
}

void HourFields::SetTimes(int startMinutes, int endMinutes) {
    CopyToBuf(inicio_, sizeof inicio_, MinutesToHM(startMinutes));
    CopyToBuf(fim_, sizeof fim_, MinutesToHM(endMinutes));
}

bool HourFields::Validate(const std::vector<TaskRow>& selectable, HoraEntry& e,
                          std::string& err, bool requireTimes) const {
    if (pessoa_ <= 0) { err = Tr("ID da pessoa inválido. Verifique [Pessoa] ID no arquivo INI."); return false; }

    bool taskAllowed = false;
    for (const TaskRow& t : selectable) {
        if (t.id == tarefa_) { taskAllowed = true; break; }
    }
    if (tarefa_ <= 0 || !taskAllowed) {
        err = Tr("Tarefa: selecione uma tarefa em aberto da lista.");
        return false;
    }
    if (tipo_ < 0 || tipo_ >= kTipoCount) { err = Tr("Tipo inválido."); return false; }

    const std::string solicitante = TrimCopy(solicitante_);
    if (solicitante.empty()) { err = Tr("Solicitante: informe o ID do time."); return false; }

    std::string data, inicio, fim;
    if (requireTimes) {
        if (!ParseDateBR(data_, data))     { err = Tr("Data inválida. Use DD/MM/AAAA."); return false; }
        if (!ParseTimeHM(inicio_, inicio)) { err = Tr("Início inválido. Use HH:MM."); return false; }
        if (!ParseTimeHM(fim_, fim))       { err = Tr("Fim inválido. Use HH:MM."); return false; }
        if (fim <= inicio)                 { err = Tr("O Fim deve ser maior que o Início."); return false; }
    }

    e.pessoa      = pessoa_;
    e.tarefa      = tarefa_;
    e.tipo        = kTipos[tipo_];
    e.solicitante = solicitante;
    e.data        = data;
    e.inicio      = inicio;
    e.fim         = fim;
    e.observacao  = requireTimes ? TrimCopy(obs_) : std::string();
    return true;
}

void HourFields::Draw(const std::vector<TaskRow>& selectable, bool timerMode, Database& db) {
    if (!ImGui::BeginTable("##campos", 2)) return;
    ImGui::TableSetupColumn("##rotulo", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("##campo", ImGuiTableColumnFlags_WidthStretch);

    auto row = [](const char* label) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::TableSetColumnIndex(1);
    };

    const float btnW = ImGui::GetFontSize() * 4.5f;
    const float gap  = ImGui::GetStyle().ItemSpacing.x;

    row(Tr("Tarefa"));
    picker_.Draw("##tarefa", tarefa_, selectable, nullptr, -FLT_MIN);
    if (selectable.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ColorErr());
        ImGui::TextWrapped("%s", Tr("Nenhuma tarefa em aberto. Cadastre em Gerenciador > Tarefas."));
        ImGui::PopStyleColor();
    }

    row(Tr("Tipo"));
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::Combo("##tipo", &tipo_, TrList(kTipos, kTipoCount), kTipoCount);

    row(Tr("Solicitante (Time)"));
    SuggestInput("##solicitante", solicitante_, sizeof solicitante_, db.Solicitantes(pessoa_), -FLT_MIN);

    if (!timerMode) {
        row(Tr("Data"));
        ImGui::SetNextItemWidth(-(btnW + gap));
        ImGui::InputTextWithHint("##data", Tr("DD/MM/AAAA"), data_, sizeof data_,
                                 ImGuiInputTextFlags_CallbackCharFilter, FilterDateChars);
        ImGui::SameLine();
        if (ImGui::Button(Tr("Hoje"), ImVec2(btnW, 0.0f))) CopyToBuf(data_, sizeof data_, TodayBR());

        row(Tr("Início"));
        ImGui::SetNextItemWidth(-(btnW + gap));
        ImGui::InputTextWithHint("##inicio", Tr("HH:MM"), inicio_, sizeof inicio_,
                                 ImGuiInputTextFlags_CallbackCharFilter, FilterTimeChars);
        ImGui::SameLine();
        if (ImGui::Button(Tr("Agora##ini"), ImVec2(btnW, 0.0f))) {
            CopyToBuf(inicio_, sizeof inicio_, NowHM());
        }

        row(Tr("Fim"));
        ImGui::SetNextItemWidth(-(btnW + gap));
        ImGui::InputTextWithHint("##fim", Tr("HH:MM"), fim_, sizeof fim_,
                                 ImGuiInputTextFlags_CallbackCharFilter, FilterTimeChars);
        ImGui::SameLine();
        if (ImGui::Button(Tr("Agora##fim"), ImVec2(btnW, 0.0f))) CopyToBuf(fim_, sizeof fim_, NowHM());

        row(Tr("Observação"));
        ImGui::InputTextMultiline("##obs", obs_, sizeof obs_,
                                  ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 4.0f));
    }

    ImGui::EndTable();
}
