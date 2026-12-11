#include "ReviewView.h"
#include "Lang.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstdlib>
#include <map>

#include "imgui.h"

#include "ColorSchemes.h"
#include "Config.h"
#include "TaskCache.h"
#include "Validation.h"
#include "Widgets.h"

namespace {

// Nomes traduzidos na hora do uso (o idioma pode mudar em Configurações).
const char* MonthName(int m) {
    const char* const names[12] = { Tr("Janeiro"), Tr("Fevereiro"), Tr("Março"), Tr("Abril"), Tr("Maio"), Tr("Junho"),
                                    Tr("Julho"), Tr("Agosto"), Tr("Setembro"), Tr("Outubro"), Tr("Novembro"), Tr("Dezembro") };
    return names[m];
}

const char* WeekShort(int d) {
    const char* const names[7] = { Tr("Seg"), Tr("Ter"), Tr("Qua"), Tr("Qui"), Tr("Sex"), Tr("Sáb"), Tr("Dom") };
    return names[d];
}

const char* WeekLong(int d) {
    const char* const names[7] = { Tr("Segunda-feira"), Tr("Terça-feira"), Tr("Quarta-feira"), Tr("Quinta-feira"),
                                   Tr("Sexta-feira"), Tr("Sábado"), Tr("Domingo") };
    return names[d];
}

ImVec4 WarnColor(WarnKind k) {
    switch (k) {
    case WarnKind::Duplicate:
    case WarnKind::Overlap:  return ColorErr();
    case WarnKind::Overtime: return ColorInfo();
    default:                 return ColorWarn();
    }
}

int CountKind(const DayReview& r, WarnKind k) {
    int n = 0;
    for (const Warning& w : r.warnings) {
        if (w.kind == k) ++n;
    }
    return n;
}

void Join(std::string& dst, const std::string& part) {
    if (!dst.empty()) dst += "  |  ";
    dst += part;
}

// Resumo de um dia em uma linha e a cor da pior gravidade.
std::string SummaryText(const DayReview& r, bool future, bool hasSchedule, bool hasInputs,
                        ImVec4& color) {
    if (r.warnings.empty()) {
        if (future) { color = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled); return "-"; }
        if (!hasSchedule && !hasInputs) {
            color = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
            return Tr("Sem expediente");
        }
        color = ColorOk();
        return Tr("OK");
    }

    std::string s;
    if (CountKind(r, WarnKind::NoInputs) > 0)             Join(s, Tr("sem inputs no dia"));
    if (int n = CountKind(r, WarnKind::MissingSchedule))  Join(s, std::to_string(n) + Tr(" sem inputs no horário"));
    if (int n = CountKind(r, WarnKind::Gap))              Join(s, std::to_string(n) + (n == 1 ? Tr(" espaço") : Tr(" espaços")));
    if (int n = CountKind(r, WarnKind::Duplicate))        Join(s, std::to_string(n) + (n == 1 ? Tr(" duplicado") : Tr(" duplicados")));
    if (int n = CountKind(r, WarnKind::Overlap))          Join(s, std::to_string(n) + (n == 1 ? Tr(" sobreposição") : Tr(" sobreposições")));
    if (CountKind(r, WarnKind::Overtime) > 0)             Join(s, Tr("hora extra ") + FormatDuration(r.overtimeMinutes));

    if (CountKind(r, WarnKind::Duplicate) > 0 || CountKind(r, WarnKind::Overlap) > 0) color = ColorErr();
    else if (CountKind(r, WarnKind::Overtime) > 0 && r.warnings.size() == 1)         color = ColorInfo();
    else                                                                              color = ColorWarn();
    return s;
}

} // namespace

ReviewView::ReviewView(Database& db, TaskCache& tasks, AppConfig& cfg)
    : db_(db), tasks_(tasks), cfg_(cfg) {
    const std::string now = NowDateTimeLocal();
    if (now.size() == 19) {
        year_     = std::atoi(now.substr(0, 4).c_str());
        month_    = std::atoi(now.substr(5, 2).c_str());
        selected_ = std::atoi(now.substr(8, 2).c_str());
    }
    if (month_ < 1 || month_ > 12) month_ = 1;
}

void ReviewView::SetMonth(int year, int month) {
    while (month < 1)  { month += 12; --year; }
    while (month > 12) { month -= 12; ++year; }
    year_  = year;
    month_ = month;

    const std::string now = NowDateTimeLocal();
    const bool current = now.size() == 19 && std::atoi(now.substr(0, 4).c_str()) == year_ &&
                         std::atoi(now.substr(5, 2).c_str()) == month_;
    selected_    = current ? std::atoi(now.substr(8, 2).c_str()) : 1;
    needReload_  = true;
}

void ReviewView::Reload() {
    const int last = DaysInMonth(year_, month_);
    char from[16], to[16];
    std::snprintf(from, sizeof from, "%04d-%02d-01", year_, month_);
    std::snprintf(to, sizeof to, "%04d-%02d-%02d", year_, month_, last);

    HoraFilter f;
    f.pessoa  = cfg_.pessoaId;
    f.dataDe  = from;
    f.dataAte = to;
    if (db_.QueryHours(f, rows_)) error_.clear();
    else                          error_ = db_.Error();

    std::vector<std::string> off;
    if (db_.ListDaysOff(cfg_.pessoaId, from, to, off)) daysOff_ = std::set<std::string>(off.begin(), off.end());
    else                                               daysOff_.clear();

    loadedVersion_ = db_.Version();
    loadedPessoa_  = cfg_.pessoaId;
    needReload_    = false;
    needAnalyze_   = true;
}

void ReviewView::Analyze(const std::string& now) {
    days_.clear();
    const bool   haveNow  = now.size() == 19;
    const std::string todayIso = haveNow ? now.substr(0, 10) : std::string();
    const int    nowMin   = haveNow ? HMToMinutes(now.substr(11, 5)) : -1;
    const int    last     = DaysInMonth(year_, month_);

    std::map<std::string, std::vector<int>> byDate;
    for (std::size_t i = 0; i < rows_.size(); ++i) byDate[rows_[i].e.data].push_back(static_cast<int>(i));

    for (int day = 1; day <= last; ++day) {
        DayInfo di;
        char iso[16];
        std::snprintf(iso, sizeof iso, "%04d-%02d-%02d", year_, month_, day);
        di.iso     = iso;
        di.day     = day;
        di.weekday = WeekdayIndex(year_, month_, day);
        di.today   = haveNow && di.iso == todayIso;
        di.future  = haveNow && di.iso > todayIso;
        di.dayOff  = daysOff_.count(di.iso) > 0;

        di.effective = cfg_.schedule.day[di.weekday];
        if (di.dayOff) di.effective.enabled = false;

        const auto it = byDate.find(di.iso);
        if (it != byDate.end()) di.rows = it->second;
        std::sort(di.rows.begin(), di.rows.end(), [this](int a, int b) {
            const HoraEntry& x = rows_[static_cast<std::size_t>(a)].e;
            const HoraEntry& y = rows_[static_cast<std::size_t>(b)].e;
            if (x.inicio != y.inicio) return x.inicio < y.inicio;
            return x.fim < y.fim;
        });

        std::vector<Entry> entries;
        for (int idx : di.rows) {
            const HoraEntry& h = rows_[static_cast<std::size_t>(idx)].e;
            Entry e;
            e.start  = HMToMinutes(h.inicio);
            e.end    = HMToMinutes(h.fim);
            e.tarefa = h.tarefa;
            e.tipo   = std::max(0, IndexOfLabel(kTipos, kTipoCount, h.tipo));
            if (e.start >= 0 && e.end >= 0) entries.push_back(e);
        }

        const int cap = di.future ? 0 : (di.today ? nowMin : -1);
        di.review = AnalyzeDay(di.effective, entries, cfg_.gapMinutes, cap);
        days_.push_back(di);
    }

    seenRevision_ = cfg_.scheduleRevision;
    stamp_        = haveNow ? now.substr(0, 16) : std::string();
    needAnalyze_  = false;
    if (selected_ < 1) selected_ = 1;
    if (selected_ > last) selected_ = last;
}

void ReviewView::Draw() {
    const std::string now = NowDateTimeLocal();
    if (needReload_ || loadedVersion_ != db_.Version() || loadedPessoa_ != cfg_.pessoaId) Reload();
    if (needAnalyze_ || seenRevision_ != cfg_.scheduleRevision ||
        (now.size() == 19 && now.substr(0, 16) != stamp_)) {
        Analyze(now);
    }

    DrawHeader();
    DrawSummary();

    const float avail = ImGui::GetContentRegionAvail().y;
    DrawDays(std::max(avail * 0.40f, ImGui::GetFontSize() * 8.0f));
    DrawDetail();

    if (openAdd_) {
        ImGui::OpenPopup(Tr("Adicionar tempo"));
        openAdd_ = false;
    }
    if (openEdit_) {
        ImGui::OpenPopup(Tr("Editar input"));
        openEdit_ = false;
    }
    DrawEditPopup(Tr("Adicionar tempo"), true);
    DrawEditPopup(Tr("Editar input"), false);
    if (openDelete_) {
        ImGui::OpenPopup(Tr("Excluir registro"));
        openDelete_ = false;
    }
    DrawDeletePopup();
}

void ReviewView::BeginAdd(const DayInfo& d, int startMinutes, int endMinutes) {
    editFields_.Reset(cfg_.pessoaId, cfg_.lastSolicitante);
    editFields_.SetDateIso(d.iso);
    if (startMinutes >= 0 && endMinutes > startMinutes) editFields_.SetTimes(startMinutes, endMinutes);

    // Tarefa sugerida: a do último input que termina antes do horário a preencher.
    int task = 0;
    for (int idx : d.rows) {
        const HoraEntry& h = rows_[static_cast<std::size_t>(idx)].e;
        if (startMinutes < 0 || HMToMinutes(h.fim) <= startMinutes) task = h.tarefa;
    }
    editFields_.SetTask(task);
    editSelectable_ = tasks_.SelectableWith(task);
    editIndice_     = 0;
    editErr_.clear();
    openAdd_ = true;
}

void ReviewView::BeginEdit(const HoraRow& row) {
    editFields_.Load(row);
    editSelectable_ = tasks_.SelectableWith(row.e.tarefa);
    editIndice_     = row.indice;
    editErr_.clear();
    openEdit_ = true;
}

void ReviewView::DrawEditPopup(const char* name, bool adding) {
    const float u = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(u * 34.0f, 0.0f));

    bool open = true;
    if (!ImGui::BeginPopupModal(name, &open, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) return;

    editFields_.Draw(editSelectable_, false, db_);
    if (!editErr_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ColorErr());
        ImGui::TextWrapped("%s", editErr_.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::Spacing();

    if (ImGui::Button(Tr("Salvar"), ImVec2(u * 7.0f, 0.0f))) {
        HoraEntry   e;
        std::string err;
        long long   newId = 0;
        if (!editFields_.Validate(editSelectable_, e, err, true)) {
            editErr_ = err;
        } else if (adding ? !db_.Insert(e, newId) : !db_.UpdateHour(editIndice_, e)) {
            editErr_ = Tr("Falha ao gravar: ") + db_.Error();
        } else {
            message_   = adding ? Tr("Input #") + std::to_string(newId) + Tr(" adicionado.")
                                : Tr("Input #") + std::to_string(editIndice_) + Tr(" atualizado.");
            messageOk_ = true;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(Tr("Cancelar"), ImVec2(u * 7.0f, 0.0f))) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void ReviewView::DrawHeader() {
    const float u = ImGui::GetFontSize();

    if (ImGui::Button("<", ImVec2(u * 2.4f, 0.0f))) SetMonth(year_, month_ - 1);
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::Text(Tr("%s de %d"), MonthName(month_ - 1), year_);
    ImGui::SameLine(u * 14.0f);
    if (ImGui::Button(">", ImVec2(u * 2.4f, 0.0f))) SetMonth(year_, month_ + 1);
    ImGui::SameLine();
    if (ImGui::Button(Tr("Mês atual"))) {
        const std::string now = NowDateTimeLocal();
        if (now.size() == 19) SetMonth(std::atoi(now.substr(0, 4).c_str()), std::atoi(now.substr(5, 2).c_str()));
    }
    ImGui::SameLine();
    ImGui::TextDisabled(Tr("tolerância de %d min"), cfg_.gapMinutes);

    if (!error_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ColorErr());
        ImGui::TextWrapped(Tr("Erro ao consultar: %s"), error_.c_str());
        ImGui::PopStyleColor();
    }
}

void ReviewView::DrawSummary() {
    int worked = 0, planned = 0, overtime = 0;
    int daysWithWarnings = 0, noInputs = 0, missing = 0, gaps = 0, dups = 0, overlaps = 0, overDays = 0;
    for (const DayInfo& d : days_) {
        planned  += d.review.dueMinutes;
        worked   += d.review.workedMinutes;
        overtime += d.review.overtimeMinutes;
        if (!d.review.warnings.empty()) ++daysWithWarnings;
        noInputs += CountKind(d.review, WarnKind::NoInputs);
        missing  += CountKind(d.review, WarnKind::MissingSchedule);
        gaps     += CountKind(d.review, WarnKind::Gap);
        dups     += CountKind(d.review, WarnKind::Duplicate);
        overlaps += CountKind(d.review, WarnKind::Overlap);
        if (CountKind(d.review, WarnKind::Overtime) > 0) ++overDays;
    }

    ImGui::Spacing();
    ImGui::Text(Tr("Registrado: %s   |   Previsto até agora: %s   |   Horas fora do horário: %s"),
                FormatDuration(worked).c_str(), FormatDuration(planned).c_str(),
                FormatDuration(overtime).c_str());

    ImGui::PushStyleColor(ImGuiCol_Text, daysWithWarnings == 0 ? ColorOk() : ColorWarn());
    ImGui::Text(Tr("Dias com avisos: %d"), daysWithWarnings);
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::TextDisabled(Tr("  Sem inputs no dia: %d   Sem inputs no horário: %d   Espaços: %d"), noInputs, missing, gaps);
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Text, (dups + overlaps) == 0 ? ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled) : ColorErr());
    ImGui::Text(Tr("  Duplicados: %d   Sobreposições: %d"), dups, overlaps);
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Text, overDays == 0 ? ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled) : ColorInfo());
    ImGui::Text(Tr("  Dias com hora extra: %d"), overDays);
    ImGui::PopStyleColor();
    ImGui::Spacing();
}

void ReviewView::DrawDays(float height) {
    const float u = ImGui::GetFontSize();
    const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY;
    if (!ImGui::BeginTable("##dias", 5, flags, ImVec2(0.0f, height))) return;

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn(Tr("Dia"),        ImGuiTableColumnFlags_WidthFixed, u * 9.0f);
    ImGui::TableSetupColumn(Tr("Previsto"),   ImGuiTableColumnFlags_WidthFixed, u * 16.0f);
    ImGui::TableSetupColumn(Tr("Registrado"), ImGuiTableColumnFlags_WidthFixed, u * 6.0f);
    ImGui::TableSetupColumn(Tr("Extra"),      ImGuiTableColumnFlags_WidthFixed, u * 5.0f);
    ImGui::TableSetupColumn(Tr("Avisos"),     ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableHeadersRow();

    for (const DayInfo& d : days_) {
        ImGui::PushID(d.day);
        ImGui::TableNextRow();

        ImGui::TableSetColumnIndex(0);
        char label[48];
        std::snprintf(label, sizeof label, "%s %02d/%02d%s", WeekShort(d.weekday), d.day, month_,
                      d.today ? Tr(" (hoje)") : "");
        if (ImGui::Selectable(label, selected_ == d.day, ImGuiSelectableFlags_SpanAllColumns)) {
            selected_ = d.day;
        }

        ImGui::TableSetColumnIndex(1);
        if (d.dayOff)                               ImGui::TextDisabled("%s", Tr("Folga"));
        else if (!d.effective.enabled || d.effective.intervals.empty()) ImGui::TextDisabled("-");
        else                                        ImGui::TextUnformatted(IntervalsText(d.effective.intervals).c_str());

        ImGui::TableSetColumnIndex(2);
        if (d.review.workedMinutes > 0) ImGui::TextUnformatted(FormatDuration(d.review.workedMinutes).c_str());
        else                            ImGui::TextDisabled("-");

        ImGui::TableSetColumnIndex(3);
        if (d.review.overtimeMinutes > 0) {
            ImGui::PushStyleColor(ImGuiCol_Text, ColorInfo());
            ImGui::TextUnformatted(FormatDuration(d.review.overtimeMinutes).c_str());
            ImGui::PopStyleColor();
        } else {
            ImGui::TextDisabled("-");
        }

        ImGui::TableSetColumnIndex(4);
        ImVec4 color;
        const std::string text = SummaryText(d.review, d.future, d.effective.enabled && !d.effective.intervals.empty(),
                                             !d.rows.empty(), color);
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::TextUnformatted(text.c_str());
        ImGui::PopStyleColor();

        ImGui::PopID();
    }
    ImGui::EndTable();
}

void ReviewView::DrawDetail() {
    if (selected_ < 1 || selected_ > static_cast<int>(days_.size())) return;
    const DayInfo& d = days_[static_cast<std::size_t>(selected_ - 1)];

    ImGui::BeginChild("##detalhe", ImVec2(0.0f, 0.0f));

    char title[96];
    std::snprintf(title, sizeof title, "%s, %02d/%02d/%04d%s%s%s", WeekLong(d.weekday), d.day, month_,
                  year_, d.today ? Tr("  -  hoje") : "", d.future ? Tr("  -  dia futuro") : "",
                  d.dayOff ? Tr("  -  folga") : "");
    ImGui::SeparatorText(title);

    // Horário e folga
    ImGui::AlignTextToFramePadding();
    if (d.dayOff)                                   ImGui::TextUnformatted(Tr("Folga marcada: não cobra inputs neste dia."));
    else if (d.effective.enabled && !d.effective.intervals.empty())
        ImGui::Text(Tr("Horário definido: %s"), IntervalsText(d.effective.intervals).c_str());
    else                                            ImGui::TextUnformatted(Tr("Sem expediente neste dia da semana (veja Configurações)."));
    ImGui::SameLine();
    if (ImGui::Button(Tr("Adicionar tempo"))) BeginAdd(d, -1, -1);
    ImGui::SameLine();
    if (ImGui::Button(d.dayOff ? Tr("Remover folga") : Tr("Marcar folga"))) {
        if (db_.SetDayOff(cfg_.pessoaId, d.iso, !d.dayOff)) {
            message_   = d.dayOff ? Tr("Folga removida.") : Tr("Folga marcada.");
            messageOk_ = true;
        } else {
            message_   = Tr("Falha ao gravar: ") + db_.Error();
            messageOk_ = false;
        }
        needReload_ = true;
    }
    if (!message_.empty()) {
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Text, messageOk_ ? ColorOk() : ColorErr());
        ImGui::TextUnformatted(message_.c_str());
        ImGui::PopStyleColor();
    }

    // Avisos
    ImGui::Spacing();
    if (d.review.warnings.empty()) {
        ImGui::TextDisabled("%s", d.future ? Tr("Dia futuro: nada a revisar.") : Tr("Nenhum aviso neste dia."));
    } else {
        int n = 0;
        for (const Warning& w : d.review.warnings) {
            ImGui::PushID(n++);
            ImGui::PushStyleColor(ImGuiCol_Text, WarnColor(w.kind));
            ImGui::Text("- %s", w.text.c_str());
            ImGui::PopStyleColor();
            if (w.kind == WarnKind::Gap || w.kind == WarnKind::MissingSchedule || w.kind == WarnKind::NoInputs) {
                int a = w.start, b = w.end;
                if (w.kind == WarnKind::NoInputs && !d.effective.intervals.empty()) {
                    a = d.effective.intervals.front().start;   // dia vazio: sugere o primeiro intervalo
                    b = d.effective.intervals.front().end;
                }
                ImGui::SameLine();
                if (ImGui::SmallButton(Tr("Adicionar tempo aqui"))) BeginAdd(d, a, b);
            }
            ImGui::PopID();
        }
    }

    // Linha do tempo (tarefas em cima, interrupções embaixo)
    ImGui::SeparatorText(Tr("Linha do tempo"));
    DrawTimeline(d);

    // Inputs do dia
    ImGui::Spacing();
    ImGui::Text(Tr("Inputs do dia: %d   Registrado: %s   Previsto: %s"), static_cast<int>(d.rows.size()),
                FormatDuration(d.review.workedMinutes).c_str(),
                FormatDuration(d.review.scheduledMinutes).c_str());

    const float u = ImGui::GetFontSize();
    if (!d.rows.empty() &&
        ImGui::BeginTable("##inputsdia", 8, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn(Tr("Início"),      ImGuiTableColumnFlags_WidthFixed, u * 4.0f);
        ImGui::TableSetupColumn(Tr("Fim"),         ImGuiTableColumnFlags_WidthFixed, u * 4.0f);
        ImGui::TableSetupColumn(Tr("Duração"),     ImGuiTableColumnFlags_WidthFixed, u * 4.5f);
        ImGui::TableSetupColumn(Tr("Tarefa"),      ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn(Tr("Tipo"),        ImGuiTableColumnFlags_WidthFixed, u * 6.5f);
        ImGui::TableSetupColumn(Tr("Solicitante"), ImGuiTableColumnFlags_WidthFixed, u * 7.0f);
        ImGui::TableSetupColumn(Tr("Observação"),  ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn(Tr("Ação"),        ImGuiTableColumnFlags_WidthFixed, u * 8.5f);
        ImGui::TableHeadersRow();

        for (int idx : d.rows) {
            const HoraRow& r = rows_[static_cast<std::size_t>(idx)];
            ImGui::PushID(r.indice);
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(r.e.inicio.c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(r.e.fim.c_str());
            ImGui::TableSetColumnIndex(2);
            ImGui::TextUnformatted(FormatDuration(DurationMinutes(r.e.inicio, r.e.fim)).c_str());
            ImGui::TableSetColumnIndex(3);
            const std::string task = TaskCode(r.e.tarefa) + "  " +
                                     (r.tarefaTitulo.empty() ? std::string(Tr("(sem cadastro)")) : r.tarefaTitulo);
            ImGui::TextUnformatted(task.c_str());
            ImGui::TableSetColumnIndex(4);
            ImGui::TextUnformatted(Tr(r.e.tipo.c_str()));
            ImGui::TableSetColumnIndex(5);
            ImGui::TextUnformatted(r.e.solicitante.c_str());
            ImGui::TableSetColumnIndex(6);
            ImGui::TextUnformatted(FlattenLines(r.e.observacao).c_str());
            ImGui::TableSetColumnIndex(7);
            if (ImGui::SmallButton(Tr("Editar"))) BeginEdit(r);
            ImGui::SameLine();
            if (ImGui::SmallButton(Tr("Excluir"))) BeginDelete(r.indice);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    ImGui::EndChild();
}

void ReviewView::DrawTimeline(const DayInfo& d) {
    struct Item {
        int  row;        // índice em rows_
        int  start, end;
        bool interruption;
        int  colorIdx;
        int  lane;
    };

    const float u = ImGui::GetFontSize();

    // Itens do dia e cor automática por tarefa (ordem de aparição).
    std::vector<Item> items;
    std::vector<int>  taskOrder;   // tarefas na ordem em que aparecem
    for (int idx : d.rows) {
        const HoraEntry& h = rows_[static_cast<std::size_t>(idx)].e;
        Item it;
        it.row          = idx;
        it.start        = HMToMinutes(h.inicio);
        it.end          = HMToMinutes(h.fim);
        it.interruption = h.tipo == kTipos[1];
        it.lane         = 0;
        if (it.start < 0 || it.end <= it.start) continue;
        auto pos = std::find(taskOrder.begin(), taskOrder.end(), h.tarefa);
        if (pos == taskOrder.end()) {
            taskOrder.push_back(h.tarefa);
            pos = taskOrder.end() - 1;
        }
        it.colorIdx = static_cast<int>(pos - taskOrder.begin());
        items.push_back(it);
    }

    // Raias (sem sobreposição visual) em cada metade.
    int lanes[2] = { 1, 1 };
    for (int half = 0; half < 2; ++half) {
        std::vector<std::size_t> which;
        std::vector<Interval>    spans;
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (items[i].interruption == (half == 1)) {
                which.push_back(i);
                spans.push_back(Interval{ items[i].start, items[i].end });
            }
        }
        int count = 0;
        const std::vector<int> lane = AssignLanes(spans, count);
        for (std::size_t k = 0; k < which.size(); ++k) items[which[k]].lane = lane[k];
        lanes[half] = std::max(1, count);
    }

    // Faixa de horas exibida.
    int tmin = 6 * 60, tmax = 20 * 60;
    for (const Item& it : items) {
        tmin = std::min(tmin, it.start / 60 * 60);
        tmax = std::max(tmax, (it.end + 59) / 60 * 60);
    }
    for (const Interval& iv : d.effective.enabled ? d.effective.intervals : std::vector<Interval>()) {
        tmin = std::min(tmin, iv.start / 60 * 60);
        tmax = std::max(tmax, (iv.end + 59) / 60 * 60);
    }
    tmin = std::max(0, tmin);
    tmax = std::min(24 * 60, tmax);
    if (tmax - tmin < 240) tmax = std::min(24 * 60, tmin + 240);

    const float rowH   = u * 1.5f;
    const float labelW = u * 6.5f;
    const float topH   = lanes[0] * rowH + 6.0f;
    const float botH   = lanes[1] * rowH + 6.0f;
    const float axisH  = u * 1.4f;
    const float availW = ImGui::GetContentRegionAvail().x;
    const float W      = std::max(u * 10.0f, availW - labelW - 8.0f);
    const float totalH = topH + axisH + botH;

    ImDrawList*  dl     = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##linhadotempo", ImVec2(availW, totalH));
    const bool hovered = ImGui::IsItemHovered();
    const bool clicked = ImGui::IsItemClicked();

    const float x0 = origin.x + labelW;
    const float axisY = origin.y + topH;
    auto xOf = [&](int minute) { return x0 + static_cast<float>(minute - tmin) * W / static_cast<float>(tmax - tmin); };

    // Fundo, faixas do horário definido e eixo.
    const ImU32 laneBg = ImGui::GetColorU32(ImGuiCol_FrameBg);
    dl->AddRectFilled(ImVec2(x0, origin.y), ImVec2(x0 + W, origin.y + topH), laneBg, 3.0f);
    dl->AddRectFilled(ImVec2(x0, axisY + axisH), ImVec2(x0 + W, origin.y + totalH), laneBg, 3.0f);
    const ImVec4 hc = ImGui::GetStyleColorVec4(ImGuiCol_Header);
    const ImU32 band = ImGui::GetColorU32(ImVec4(hc.x, hc.y, hc.z, 0.45f));
    if (d.effective.enabled) {
        for (const Interval& iv : d.effective.intervals) {
            dl->AddRectFilled(ImVec2(xOf(std::max(iv.start, tmin)), origin.y), ImVec2(xOf(std::min(iv.end, tmax)), origin.y + totalH), band);
        }
    }
    const ImU32 dimCol  = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    const int   hourStep = (W / ((tmax - tmin) / 60.0f) >= u * 3.2f) ? 60 : 120;
    for (int m = (tmin + 59) / 60 * 60; m <= tmax; m += hourStep) {
        dl->AddLine(ImVec2(xOf(m), axisY), ImVec2(xOf(m), axisY + axisH), dimCol);
        char lab[8];
        std::snprintf(lab, sizeof lab, "%02d:00", m / 60);
        dl->AddText(ImVec2(xOf(m) + 3.0f, axisY + 2.0f), dimCol, lab);
    }
    dl->AddText(ImVec2(origin.x + 2.0f, origin.y + 3.0f), dimCol, Tr("Tarefas"));
    dl->AddText(ImVec2(origin.x + 2.0f, axisY + axisH + 3.0f), dimCol, Tr("Interrupções"));

    // Avisos sobre o eixo.
    for (const Warning& w : d.review.warnings) {
        if (w.start < 0 || w.end <= w.start) continue;
        const int a = std::max(w.start, tmin), b = std::min(w.end, tmax);
        if (b <= a) continue;
        ImVec4 c = WarnColor(w.kind);
        dl->AddRectFilled(ImVec2(xOf(a), axisY + 1.0f), ImVec2(xOf(b), axisY + axisH - 1.0f),
                          ImGui::GetColorU32(ImVec4(c.x, c.y, c.z, 0.55f)));
    }

    // Inputs: tarefas acima do eixo, interrupções abaixo; cor = tarefa.
    const int scheme = SchemeIndexById(cfg_.colorScheme);
    const ImVec2 mouse = ImGui::GetMousePos();
    int hoverRow = -1;
    for (const Item& it : items) {
        const float ax = xOf(std::max(it.start, tmin));
        const float bx = std::max(xOf(std::min(it.end, tmax)), ax + 2.0f);
        const float top = it.interruption ? axisY + axisH + 3.0f + it.lane * rowH : origin.y + 3.0f + it.lane * rowH;
        const unsigned rgb = SchemeColor(scheme, it.colorIdx);
        dl->AddRectFilled(ImVec2(ax, top), ImVec2(bx, top + rowH - 2.0f), RgbToU32(rgb), 3.0f);
        dl->AddRect(ImVec2(ax, top), ImVec2(bx, top + rowH - 2.0f), IM_COL32(0, 0, 0, 90), 3.0f);

        const HoraRow& r = rows_[static_cast<std::size_t>(it.row)];
        const std::string label = TaskCode(r.e.tarefa);
        const float lum = (0.299f * ((rgb >> 16) & 0xFF) + 0.587f * ((rgb >> 8) & 0xFF) + 0.114f * (rgb & 0xFF)) / 255.0f;
        if (ImGui::CalcTextSize(label.c_str()).x + 6.0f <= bx - ax) {
            dl->PushClipRect(ImVec2(ax, top), ImVec2(bx, top + rowH), true);
            dl->AddText(ImVec2(ax + 3.0f, top + 1.0f), lum > 0.6f ? IM_COL32(20, 20, 20, 255) : IM_COL32(255, 255, 255, 255), label.c_str());
            dl->PopClipRect();
        }
        if (mouse.x >= ax && mouse.x <= bx && mouse.y >= top && mouse.y <= top + rowH - 2.0f) hoverRow = it.row;
    }

    // Hoje: marca da hora atual.
    if (d.today) {
        const std::string now = NowDateTimeLocal();
        const int nm = now.size() == 19 ? HMToMinutes(now.substr(11, 5)) : -1;
        if (nm >= tmin && nm <= tmax) dl->AddLine(ImVec2(xOf(nm), origin.y), ImVec2(xOf(nm), origin.y + totalH), IM_COL32(255, 80, 80, 220), 1.5f);
    }

    // Dica ao passar o mouse; clique abre a edição.
    if (hovered && hoverRow >= 0) {
        const HoraRow& r = rows_[static_cast<std::size_t>(hoverRow)];
        std::string tip = TaskCode(r.e.tarefa) + "  " + (r.tarefaTitulo.empty() ? std::string(Tr("(sem cadastro)")) : r.tarefaTitulo) +
                          "\n" + Tr(r.e.tipo.c_str()) + "  -  " + r.e.solicitante + "\n" + r.e.inicio + " - " + r.e.fim + "  (" +
                          FormatDuration(DurationMinutes(r.e.inicio, r.e.fim)) + ")";
        if (!r.e.observacao.empty()) tip += "\n" + r.e.observacao;
        tip += Tr("\n(clique para editar)");
        ImGui::SetTooltip("%s", tip.c_str());
        if (clicked) BeginEdit(r);
    } else if (hovered) {
        for (const Warning& w : d.review.warnings) {
            if (w.start < 0 || w.end <= w.start) continue;
            if (mouse.y >= axisY && mouse.y <= axisY + axisH && mouse.x >= xOf(std::max(w.start, tmin)) && mouse.x <= xOf(std::min(w.end, tmax))) {
                ImGui::SetTooltip("%s", w.text.c_str());
                break;
            }
        }
    }

}

void ReviewView::BeginDelete(int indice) {
    deleteIndice_ = indice;
    openDelete_   = true;
}

void ReviewView::DrawDeletePopup() {
    const float u = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    bool open = true;
    if (!ImGui::BeginPopupModal(Tr("Excluir registro"), &open,
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        return;
    }
    ImGui::TextUnformatted((std::string(Tr("Input #")) + std::to_string(deleteIndice_)).c_str());
    ImGui::TextWrapped("%s", Tr("Esta ação apaga o registro e não pode ser desfeita."));
    ImGui::Spacing();
    if (ImGui::Button(Tr("Excluir"), ImVec2(u * 7.0f, 0.0f))) {
        if (db_.DeleteHour(deleteIndice_)) {
            message_   = Tr("Input #") + std::to_string(deleteIndice_) + Tr(" excluído.");
            messageOk_ = true;
        } else {
            message_   = Tr("Falha ao excluir: ") + db_.Error();
            messageOk_ = false;
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button(Tr("Cancelar"), ImVec2(u * 7.0f, 0.0f))) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
