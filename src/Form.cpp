#include "Form.h"
#include "Lang.h"

#include <algorithm>
#include <cfloat>
#include <cstdlib>
#include <iterator>
#include <utility>

#include "imgui.h"

#include "Config.h"
#include "Database.h"
#include "Review.h"
#include "TaskCache.h"
#include "Validation.h"
#include "Widgets.h"

namespace {

struct EndInfo {
    bool        ok      = false;
    bool        sameDay = false;   // o cronômetro começou hoje
    bool        record  = false;   // dá para gravar (fim > início, ambos HH:MM)
    std::string now;               // "AAAA-MM-DD HH:MM:SS"
    std::string fim;               // "HH:MM"
};

EndInfo ComputeEnd(const TimerRow& t) {
    EndInfo r;
    r.now = NowDateTimeLocal();
    if (r.now.size() != 19 || t.iniciadoEm.size() != 19) return r;
    r.ok      = true;
    r.sameDay = r.now.compare(0, 10, t.iniciadoEm, 0, 10) == 0;
    r.fim     = r.now.substr(11, 5);
    r.record  = r.sameDay && r.fim > t.iniciadoEm.substr(11, 5);
    return r;
}

bool IsInterruption(const TimerRow& t) { return t.tipo == kTipos[1]; }

// Início sugerido (HH:MM) pelo gabarito do dia: o período mais recente que já começou
// ou, se nenhum começou, o primeiro. Vazio se o dia não tem expediente.
std::string ScheduleStart(const WeekSchedule& sched, int weekday, bool dayOff, int nowMin) {
    if (dayOff || weekday < 0 || weekday > 6) return std::string();
    const DaySchedule& d = sched.day[weekday];
    if (!d.enabled || d.intervals.empty()) return std::string();
    int pick = -1;
    for (const Interval& iv : d.intervals) {
        if (iv.start <= nowMin) pick = iv.start;   // intervalos ordenados: fica o último que começou
    }
    if (pick < 0) pick = d.intervals.front().start;
    return MinutesToHM(pick);
}

} // namespace

HoursForm::HoursForm(Database& db, AppConfig& cfg, TaskCache& tasks, FormActions actions)
    : db_(db), cfg_(cfg), tasks_(tasks), actions_(std::move(actions)) {
    fields_.Reset(cfg.pessoaId, cfg.lastSolicitante);
}

void HoursForm::SetStatus(bool ok, const std::string& msg) {
    statusOk_ = ok;
    status_   = msg;
}

void HoursForm::SyncTimers() {
    if (timersLoaded_ && timersVersion_ == db_.Version()) return;

    timers_.clear();
    timersError_.clear();
    if (db_.IsOpen() && !db_.ListTimers(timers_)) timersError_ = db_.Error();
    timersVersion_ = db_.Version();
    timersLoaded_  = true;

    // Descarta observações de cronômetros que não existem mais.
    for (auto it = notes_.begin(); it != notes_.end();) {
        const int id = it->first;
        const bool found = std::any_of(timers_.begin(), timers_.end(),
                                       [id](const TimerRow& t) { return t.id == id; });
        it = found ? std::next(it) : notes_.erase(it);
    }
}

// ---------------------------------------------------------------- ações

bool HoursForm::HasTimerFor(int pessoa) const {
    return std::any_of(timers_.begin(), timers_.end(),
                       [pessoa](const TimerRow& t) { return t.pessoa == pessoa; });
}

void HoursForm::StartTimer() {
    HoraEntry   e;
    std::string err;
    if (!fields_.Validate(tasks_.Open(), e, err, false)) {
        SetStatus(false, err);
        return;
    }
    if (HasTimerFor(e.pessoa)) {
        SetStatus(false, Tr("Já existe um cronômetro em andamento. Encerre-o antes de iniciar outro."));
        return;
    }

    TimerRow t;
    t.pessoa      = e.pessoa;
    t.tarefa      = e.tarefa;
    t.tipo        = e.tipo;
    t.solicitante = e.solicitante;
    t.iniciadoEm  = NowDateTimeLocal();
    if (t.iniciadoEm.size() != 19) {
        SetStatus(false, Tr("Não foi possível obter a hora atual."));
        return;
    }

    int newId = 0;
    if (!db_.StartTimer(t, newId)) {
        SetStatus(false, Tr("Falha ao iniciar: ") + db_.Error());
        return;
    }

    cfg_.lastSolicitante = e.solicitante;
    SaveLastUsed(cfg_);

    SetStatus(true, Tr("Cronômetro iniciado às ") + t.iniciadoEm.substr(11, 5) + ".");
}

bool HoursForm::FinishTimer(const TimerRow& t, const std::string& fim, const std::string& note,
                            std::string& err) {
    if (t.iniciadoEm.size() != 19) {
        err = Tr("Cronômetro com data de início inválida.");
        return false;
    }
    const std::string inicio = t.iniciadoEm.substr(11, 5);
    if (fim <= inicio) {
        err = Tr("O Fim deve ser maior que o Início (") + inicio + ").";
        return false;
    }

    long long newId = 0;
    if (!db_.StopTimer(t.id, fim, TrimCopy(note.c_str()), newId)) {
        err = Tr("Falha ao gravar: ") + db_.Error();
        return false;
    }

    SetStatus(true, Tr("Registro #") + std::to_string(newId) + Tr(" salvo: ") + inicio + " - " + fim +
                        " (" + FormatDuration(DurationMinutes(inicio, fim)) + ").");
    return true;
}

void HoursForm::BeginEndTimer(const TimerRow& t, const std::string& note) {
    const std::string now = NowDateTimeLocal();
    if (now.size() != 19 || t.iniciadoEm.size() != 19) {
        SetStatus(false, Tr("Não foi possível obter a hora atual."));
        return;
    }

    if (now.compare(0, 10, t.iniciadoEm, 0, 10) != 0) {
        // Iniciado em outro dia: o registro tem uma única data, então pede a hora final.
        stopTimer_ = t;
        stopNote_  = note;
        stopFim_[0] = '\0';
        stopErr_.clear();
        openStop_ = true;
        return;
    }

    const std::string fim = now.substr(11, 5);
    if (fim <= t.iniciadoEm.substr(11, 5)) {
        SetStatus(false, Tr("Menos de 1 minuto de duração. Aguarde ou use Descartar."));
        return;
    }
    std::string err;
    if (!FinishTimer(t, fim, note, err)) SetStatus(false, err);
}

void HoursForm::BeginInterrupt(const TimerRow& t, const std::string& note) {
    interruptTimer_ = t;
    interruptNote_  = note;
    motivo_         = 0;
    CopyToBuf(interruptSolic_, sizeof interruptSolic_, t.solicitante);
    interruptObs_[0] = '\0';
    interruptErr_.clear();
    openInterrupt_ = true;
}

// Encerra o trabalho em andamento (registrando até agora) e inicia uma interrupção
// na mesma tarefa, em uma única transação.
bool HoursForm::ConfirmInterrupt(std::string& err) {
    const std::string solicitante = TrimCopy(interruptSolic_);
    if (solicitante.empty()) {
        err = Tr("Informe o solicitante (time) da interrupção.");
        return false;
    }

    const EndInfo e = ComputeEnd(interruptTimer_);
    if (!e.ok) {
        err = Tr("Não foi possível obter a hora atual.");
        return false;
    }
    if (!e.sameDay) {
        err = Tr("Este cronômetro foi iniciado em outro dia. Encerre-o primeiro, informando a hora final.");
        return false;
    }

    const std::string extra = TrimCopy(interruptObs_);
    TimerRow next;
    next.pessoa      = interruptTimer_.pessoa;
    next.tarefa      = interruptTimer_.tarefa;
    next.tipo        = kTipos[1];
    next.solicitante = solicitante;
    next.observacao  = std::string(kMotivos[motivo_]) + (extra.empty() ? "" : " - " + extra);
    next.iniciadoEm  = e.now;

    int       newTimerId = 0;
    long long newIndice  = 0;
    if (!db_.SwitchTimer(interruptTimer_.id, e.record, e.fim, TrimCopy(interruptNote_.c_str()),
                         next, newTimerId, newIndice)) {
        err = Tr("Falha ao interromper: ") + db_.Error();
        return false;
    }

    if (e.record) {
        SetStatus(true, Tr("Trabalho registrado (#") + std::to_string(newIndice) + ", " +
                            interruptTimer_.iniciadoEm.substr(11, 5) + " - " + e.fim +
                            Tr("). Interrupção iniciada."));
    } else {
        SetStatus(true, Tr("Interrupção iniciada (o trabalho, com menos de 1 minuto, não foi registrado)."));
    }
    return true;
}

// Encerra a interrupção (registrando até agora) e volta ao trabalho na mesma tarefa.
void HoursForm::ResumeWork(const TimerRow& t, const std::string& note) {
    const EndInfo e = ComputeEnd(t);
    if (!e.ok) {
        SetStatus(false, Tr("Não foi possível obter a hora atual."));
        return;
    }
    if (!e.sameDay) {
        SetStatus(false, Tr("Esta interrupção foi iniciada em outro dia. Encerre-a primeiro, informando a hora final."));
        return;
    }

    std::string solicitante;
    if (!db_.LastWorkRequester(t.pessoa, t.tarefa, solicitante)) solicitante = cfg_.lastSolicitante;
    if (solicitante.empty()) solicitante = t.solicitante;

    TimerRow next;
    next.pessoa      = t.pessoa;
    next.tarefa      = t.tarefa;
    next.tipo        = kTipos[0];
    next.solicitante = solicitante;
    next.iniciadoEm  = e.now;

    int       newTimerId = 0;
    long long newIndice  = 0;
    if (!db_.SwitchTimer(t.id, e.record, e.fim, TrimCopy(note.c_str()), next, newTimerId,
                         newIndice)) {
        SetStatus(false, Tr("Falha ao retomar: ") + db_.Error());
        return;
    }

    if (e.record) {
        SetStatus(true, Tr("Interrupção registrada (#") + std::to_string(newIndice) + ", " +
                            t.iniciadoEm.substr(11, 5) + " - " + e.fim + Tr("). Trabalho retomado."));
    } else {
        SetStatus(true, Tr("Trabalho retomado (a interrupção, com menos de 1 minuto, não foi registrada)."));
    }
}

void HoursForm::SaveManual() {
    HoraEntry   e;
    std::string err;
    if (!fields_.Validate(tasks_.Open(), e, err, true)) {
        SetStatus(false, err);
        return;
    }

    long long newId = 0;
    if (!db_.Insert(e, newId)) {
        SetStatus(false, Tr("Falha ao gravar: ") + db_.Error());
        return;
    }

    SetStatus(true, Tr("Registro #") + std::to_string(newId) + Tr(" salvo."));

    cfg_.lastSolicitante = e.solicitante;
    SaveLastUsed(cfg_);

    fields_.PrepareNext(e.fim);   // próximo lançamento: início = fim anterior
}

// ---------------------------------------------------------------- desenho

void HoursForm::DrawStatus() {
    if (!db_.IsOpen()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ColorErr());
        ImGui::TextWrapped(Tr("Banco de dados indisponível: %s"), db_.Error().c_str());
        ImGui::PopStyleColor();
    } else if (!status_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, statusOk_ ? ColorOk() : ColorErr());
        ImGui::TextWrapped("%s", status_.c_str());
        ImGui::PopStyleColor();
    }
}

void HoursForm::DrawTimerRow(const TimerRow& t, RowActions& act) {
    const float u = ImGui::GetFontSize();
    const bool  interruption = IsInterruption(t);

    ImGui::PushID(t.id);

    const TaskRow* task = tasks_.Find(t.tarefa);
    const std::string title =
        TaskCode(t.tarefa) + "  " + (task ? task->titulo : std::string(Tr("(sem cadastro)")));
    ImGui::PushStyleColor(ImGuiCol_Text, task ? PriorityColor(PriorityIndex(task->prioridade))
                                              : ImGui::GetStyleColorVec4(ImGuiCol_Text));
    ImGui::TextUnformatted(title.c_str());
    ImGui::PopStyleColor();

    std::time_t start = 0;
    const std::string elapsed =
        ParseDateTimeLocal(t.iniciadoEm, start)
            ? FormatElapsed(static_cast<long long>(std::difftime(nowT_, start)))
            : std::string("--:--:--");

    std::string since = "?";
    if (t.iniciadoEm.size() == 19) {
        since = t.iniciadoEm.substr(11, 5);
        if (t.iniciadoEm.compare(0, 10, nowStr_, 0, 10) != 0) {
            since = IsoToBR(t.iniciadoEm.substr(0, 10)) + " " + since;
        }
    }

    ImGui::PushStyleColor(ImGuiCol_Text, interruption ? ColorWarn() : ColorOk());
    ImGui::TextUnformatted(elapsed.c_str());
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::TextDisabled(Tr("%s  -  %s  -  desde %s"), Tr(t.tipo.c_str()), t.solicitante.c_str(),
                        since.c_str());

    auto it = notes_.find(t.id);
    if (it == notes_.end()) {
        NoteBuf nb;
        CopyToBuf(nb.text, sizeof nb.text, t.observacao);
        it = notes_.emplace(t.id, nb).first;
    }
    NoteBuf& note = it->second;

    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##nota", Tr("Observação (opcional)"), note.text, sizeof note.text);
    if (ImGui::IsItemDeactivatedAfterEdit()) db_.UpdateTimerNote(t.id, TrimCopy(note.text));

    if (interruption) {
        if (ImGui::Button(Tr("Retomar trabalho"), ImVec2(u * 10.5f, 0.0f))) act.resume = t.id;
    } else {
        if (ImGui::Button(Tr("Interromper"), ImVec2(u * 7.5f, 0.0f))) act.interrupt = t.id;
    }
    ImGui::SameLine();
    if (ImGui::Button(Tr("Encerrar"), ImVec2(u * 5.5f, 0.0f))) act.end = t.id;
    ImGui::SameLine();
    if (ImGui::Button(Tr("Descartar"), ImVec2(u * 6.0f, 0.0f))) act.discard = t.id;

    ImGui::Separator();
    ImGui::PopID();
}

void HoursForm::DrawTimerTab() {
    const float u = ImGui::GetFontSize();

    fields_.Draw(tasks_.Open(), true, db_);

    ImGui::Spacing();
    const bool busy = HasTimerFor(fields_.Pessoa());   // uma tarefa por vez
    ImGui::BeginDisabled(!db_.IsOpen() || busy);
    if (ImGui::Button(Tr("Iniciar"), ImVec2(u * 9.0f, u * 2.2f))) StartTimer();
    ImGui::SameLine();
    if (ImGui::Button(Tr("Iniciar a partir de..."), ImVec2(u * 12.0f, u * 2.2f))) OpenBackdate();
    ImGui::EndDisabled();
    if (busy) ImGui::TextDisabled("%s", Tr("Encerre o cronômetro atual para iniciar outro."));
    DrawStatus();

    ImGui::SeparatorText((Tr("Em andamento (") + std::to_string(timers_.size()) + ")").c_str());

    const float footerH = u * 2.0f + ImGui::GetStyle().ItemSpacing.y * 2.0f;
    const float listH   = std::max(ImGui::GetContentRegionAvail().y - footerH, u * 6.0f);

    RowActions act;
    ImGui::BeginChild("##cronometros", ImVec2(0.0f, listH));
    if (!timersError_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ColorErr());
        ImGui::TextWrapped(Tr("Erro ao carregar cronômetros: %s"), timersError_.c_str());
        ImGui::PopStyleColor();
    } else if (timers_.empty()) {
        ImGui::TextDisabled("%s", Tr("Nenhum cronômetro em andamento."));
    }
    for (const TimerRow& t : timers_) DrawTimerRow(t, act);
    ImGui::EndChild();

    // Ações aplicadas após o laço (a lista pode ser recarregada pelo banco).
    auto findTimer = [this](int id) -> const TimerRow* {
        for (const TimerRow& t : timers_) {
            if (t.id == id) return &t;
        }
        return nullptr;
    };
    if (act.end > 0) {
        if (const TimerRow* t = findTimer(act.end)) {
            const TimerRow    copy = *t;
            const std::string note = notes_[act.end].text;
            BeginEndTimer(copy, note);
        }
    } else if (act.interrupt > 0) {
        if (const TimerRow* t = findTimer(act.interrupt)) {
            const TimerRow    copy = *t;
            const std::string note = notes_[act.interrupt].text;
            BeginInterrupt(copy, note);
        }
    } else if (act.resume > 0) {
        if (const TimerRow* t = findTimer(act.resume)) {
            const TimerRow    copy = *t;
            const std::string note = notes_[act.resume].text;
            ResumeWork(copy, note);
        }
    } else if (act.discard > 0) {
        discardId_   = act.discard;
        openDiscard_ = true;
    }
}

void HoursForm::DrawManualTab() {
    const float u = ImGui::GetFontSize();

    fields_.Draw(tasks_.Open(), false, db_);

    ImGui::Spacing();
    ImGui::BeginDisabled(!db_.IsOpen());
    if (ImGui::Button(Tr("Salvar registro"), ImVec2(u * 9.0f, u * 2.0f))) SaveManual();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(Tr("Limpar"), ImVec2(u * 5.5f, u * 2.0f))) {
        fields_.ClearEntry();
        status_.clear();
    }
    ImGui::Spacing();
    DrawStatus();
}

void HoursForm::DrawFooter() {
    const float u = ImGui::GetFontSize();

    // Ancorado na base da janela: a posição é a mesma em qualquer aba.
    const float bottomY = ImGui::GetWindowHeight() - ImGui::GetStyle().WindowPadding.y - u * 2.0f;
    if (bottomY > ImGui::GetCursorPosY()) ImGui::SetCursorPosY(bottomY);
    else                                  ImGui::Spacing();

    if (ImGui::Button(Tr("Gerenciador"), ImVec2(u * 9.0f, u * 2.0f)) && actions_.openManager) {
        actions_.openManager();
    }
    ImGui::SameLine();
    if (ImGui::Button(Tr("Sair"), ImVec2(u * 5.0f, u * 2.0f)) && actions_.quit) actions_.quit();
}

void HoursForm::DrawPopups() {
    const float u = ImGui::GetFontSize();
    const float w = std::min(u * 28.0f, ImGui::GetIO().DisplaySize.x - u);
    const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    const ImGuiWindowFlags pf = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings;

    if (openBackdate_) {
        ImGui::OpenPopup(Tr("Iniciar a partir de"));
        openBackdate_ = false;
    }
    DrawBackdatePopup();

    if (openStop_) {
        ImGui::OpenPopup(Tr("Encerrar cronômetro"));
        openStop_ = false;
    }
    if (openInterrupt_) {
        ImGui::OpenPopup(Tr("Interromper apontamento"));
        openInterrupt_ = false;
    }
    if (openDiscard_) {
        ImGui::OpenPopup(Tr("Descartar cronômetro"));
        openDiscard_ = false;
    }

    // ---- Encerrar cronômetro iniciado em outro dia
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(w, 0.0f));
    bool open = true;
    if (ImGui::BeginPopupModal(Tr("Encerrar cronômetro"), &open, pf)) {
        const std::string started = stopTimer_.iniciadoEm.size() == 19
                                        ? IsoToBR(stopTimer_.iniciadoEm.substr(0, 10)) + Tr(" às ") +
                                              stopTimer_.iniciadoEm.substr(11, 5)
                                        : std::string("?");
        ImGui::TextWrapped(
            Tr("Este cronômetro foi iniciado em %s e continuou aberto. Informe a hora em que terminou, nesse mesmo dia."),
            started.c_str());
        ImGui::Spacing();

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(Tr("Fim"));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(u * 8.0f);
        ImGui::InputTextWithHint("##fimstop", Tr("HH:MM"), stopFim_, sizeof stopFim_,
                                 ImGuiInputTextFlags_CallbackCharFilter, FilterTimeChars);

        if (!stopErr_.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ColorErr());
            ImGui::TextWrapped("%s", stopErr_.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::Spacing();

        if (ImGui::Button(Tr("Salvar"), ImVec2(u * 7.0f, 0.0f))) {
            std::string fim;
            std::string err;
            if (!ParseTimeHM(stopFim_, fim)) {
                stopErr_ = Tr("Hora inválida. Use HH:MM.");
            } else if (FinishTimer(stopTimer_, fim, stopNote_, err)) {
                ImGui::CloseCurrentPopup();
            } else {
                stopErr_ = err;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button(Tr("Cancelar"), ImVec2(u * 7.0f, 0.0f))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    // ---- Interromper o apontamento vigente
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(w, 0.0f));
    open = true;
    if (ImGui::BeginPopupModal(Tr("Interromper apontamento"), &open, pf)) {
        const TaskRow* task = tasks_.Find(interruptTimer_.tarefa);
        ImGui::TextWrapped(
            Tr("O trabalho na tarefa %s %s será registrado até agora e uma interrupção será iniciada nessa mesma tarefa."),
            TaskCode(interruptTimer_.tarefa).c_str(), task ? task->titulo.c_str() : "");
        ImGui::Spacing();

        if (ImGui::BeginTable("##interromper", 2)) {
            ImGui::TableSetupColumn("##r", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn("##c", ImGuiTableColumnFlags_WidthStretch);

            auto row = [](const char* label) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(label);
                ImGui::TableSetColumnIndex(1);
            };

            row(Tr("Motivo"));
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::Combo("##motivo", &motivo_, TrList(kMotivos, kMotivoCount), kMotivoCount);

            row(Tr("Solicitante (Time)"));
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputText("##isolic", interruptSolic_, sizeof interruptSolic_);

            row(Tr("Detalhe"));
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputTextWithHint("##idetalhe", Tr("opcional"), interruptObs_, sizeof interruptObs_);

            ImGui::EndTable();
        }

        if (!interruptErr_.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ColorErr());
            ImGui::TextWrapped("%s", interruptErr_.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::Spacing();

        if (ImGui::Button(Tr("Interromper"), ImVec2(u * 8.0f, 0.0f))) {
            std::string err;
            if (ConfirmInterrupt(err)) ImGui::CloseCurrentPopup();
            else                       interruptErr_ = err;
        }
        ImGui::SameLine();
        if (ImGui::Button(Tr("Cancelar"), ImVec2(u * 7.0f, 0.0f))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    // ---- Descartar cronômetro
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(w, 0.0f));
    open = true;
    if (ImGui::BeginPopupModal(Tr("Descartar cronômetro"), &open, pf)) {
        ImGui::TextWrapped("%s", Tr("Descartar este cronômetro? Nenhum registro de horas será criado."));
        ImGui::Spacing();
        if (ImGui::Button(Tr("Descartar"), ImVec2(u * 7.0f, 0.0f))) {
            if (db_.DiscardTimer(discardId_)) SetStatus(true, Tr("Cronômetro descartado."));
            else                              SetStatus(false, Tr("Falha ao descartar: ") + db_.Error());
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(Tr("Cancelar"), ImVec2(u * 7.0f, 0.0f))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void HoursForm::Draw() {
    nowT_   = std::time(nullptr);
    nowStr_ = NowDateTimeLocal();
    SyncTimers();

    const ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(io.DisplaySize);

    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                   ImGuiWindowFlags_NoSavedSettings;
    if (!ImGui::Begin("##principal", nullptr, flags)) {
        ImGui::End();
        return;
    }

    ImGui::Spacing();

    if (ImGui::BeginTabBar("##modo")) {
        if (ImGui::BeginTabItem(Tr("Cronômetro"))) {
            DrawTimerTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(Tr("Manual"))) {
            DrawManualTab();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    DrawFooter();
    DrawPopups();

    ImGui::End();
}

void HoursForm::OpenBackdate() {
    backdateErr_.clear();
    backdateTime_[0] = '\0';
    openBackdate_    = false;

    const std::string now = NowDateTimeLocal();
    if (now.size() != 19) {
        SetStatus(false, Tr("Não foi possível obter a hora atual."));
        return;
    }
    const std::string today  = now.substr(0, 10);
    const std::string nowHM  = now.substr(11, 5);
    const int         nowMin = HMToMinutes(nowHM);

    HoraEntry   current;
    std::string err;
    const bool  hasFields = fields_.Validate(tasks_.Open(), current, err, false);

    // Registros de hoje: o último (maior fim) fornece tarefa, tipo e solicitante.
    HoraFilter f;
    f.pessoa  = fields_.Pessoa();
    f.dataDe  = today;
    f.dataAte = today;
    std::vector<HoraRow> rows;
    if (!db_.QueryHours(f, rows)) {
        SetStatus(false, Tr("Falha ao consultar: ") + db_.Error());
        return;
    }
    const HoraRow* last = nullptr;
    for (const HoraRow& r : rows) {
        if (!last || r.e.fim > last->e.fim) last = &r;
    }

    if (last) {
        backdateBase_ = last->e;
    } else {
        if (!hasFields) {
            SetStatus(false, err);
            return;
        }
        backdateBase_ = current;
    }

    // Sugestão: fim do último registro (se já terminou); senão, pelo gabarito do dia.
    // Sugestão: início do último intervalo válido do gabarito (ou o primeiro, se nenhum começou).
    std::string start;
    {
        std::vector<std::string> folgas;
        if (!db_.ListDaysOff(f.pessoa, today, today, folgas)) {
            SetStatus(false, Tr("Falha ao consultar: ") + db_.Error());
            return;
        }
        const bool dayOff = std::find(folgas.begin(), folgas.end(), today) != folgas.end();
        const int  y     = std::atoi(now.substr(0, 4).c_str());
        const int  m     = std::atoi(now.substr(5, 2).c_str());
        const int  d     = std::atoi(now.substr(8, 2).c_str());
        start = ScheduleStart(cfg_.schedule, WeekdayIndex(y, m, d), dayOff, nowMin);
    }
    CopyToBuf(backdateTime_, sizeof backdateTime_, start);
    openBackdate_ = true;
}

bool HoursForm::StartBackdated(std::string& err) {
    std::string hm;
    if (!ParseTimeHM(backdateTime_, hm)) {
        err = Tr("Horário inválido. Use HH:MM.");
        return false;
    }
    const std::string now = NowDateTimeLocal();
    if (now.size() != 19) {
        err = Tr("Não foi possível obter a hora atual.");
        return false;
    }
    if (HasTimerFor(backdateBase_.pessoa)) {
        err = Tr("Já existe um cronômetro em andamento. Encerre-o antes de iniciar outro.");
        return false;
    }
    if (hm >= now.substr(11, 5)) {
        err = Tr("O horário deve ser anterior a agora.");
        return false;
    }

    TimerRow t;
    t.pessoa      = backdateBase_.pessoa;
    t.tarefa      = backdateBase_.tarefa;
    t.tipo        = backdateBase_.tipo;
    t.solicitante = backdateBase_.solicitante;
    t.iniciadoEm  = now.substr(0, 10) + " " + hm + ":00";

    int newId = 0;
    if (!db_.StartTimer(t, newId)) {
        err = Tr("Falha ao iniciar: ") + db_.Error();
        return false;
    }
    cfg_.lastSolicitante = t.solicitante;
    SaveLastUsed(cfg_);
    SetStatus(true, Tr("Cronômetro iniciado às ") + hm + ".");
    return true;
}

void HoursForm::DrawBackdatePopup() {
    const float u = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    bool open = true;
    if (!ImGui::BeginPopupModal(Tr("Iniciar a partir de"), &open,
                                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize |
                                    ImGuiWindowFlags_NoSavedSettings)) {
        return;
    }

    ImGui::PushTextWrapPos(u * 26.0f);
    ImGui::TextWrapped("%s", Tr("Informe o horário de hoje em que o cronômetro começou. A sugestão é o início do último intervalo de trabalho do gabarito."));
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    ImGui::SetNextItemWidth(u * 8.0f);
    ImGui::InputTextWithHint("##backtime", Tr("HH:MM"), backdateTime_, sizeof backdateTime_,
                             ImGuiInputTextFlags_CallbackCharFilter, FilterTimeChars);
    if (!backdateErr_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ColorErr());
        ImGui::TextWrapped("%s", backdateErr_.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::Spacing();
    if (ImGui::Button(Tr("Iniciar"), ImVec2(u * 7.0f, 0.0f))) {
        std::string err;
        if (StartBackdated(err)) ImGui::CloseCurrentPopup();
        else backdateErr_ = err;
    }
    ImGui::SameLine();
    if (ImGui::Button(Tr("Cancelar"), ImVec2(u * 7.0f, 0.0f))) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
