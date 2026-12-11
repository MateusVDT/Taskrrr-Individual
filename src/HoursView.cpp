#include "HoursView.h"
#include "Lang.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

#include "imgui.h"

#include "Reports.h"
#include "Review.h"
#include "TaskCache.h"
#include "Validation.h"

namespace {

bool InvalidDate(const char* s) {
    std::string iso;
    return s[0] != '\0' && !ParseDateBR(s, iso);
}

std::string DateIso(int y, int m, int d) {
    char b[16];
    std::snprintf(b, sizeof b, "%04d-%02d-%02d", y, m, d);
    return b;
}

std::string DaysAgoIso(int n) {
    const std::time_t t  = std::time(nullptr) - static_cast<std::time_t>(n) * 86400;
    const std::tm*    lt = std::localtime(&t);
    return lt ? DateIso(lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday) : std::string();
}

// Resumo legível de um conjunto de filtros (usado na lista de séries).
std::string FilterSummary(const HoraFilter& f) {
    std::string s;
    auto add = [&s](const std::string& part) {
        if (!s.empty()) s += "  |  ";
        s += part;
    };
    if (f.tarefa > 0) add(TaskCode(f.tarefa));
    if (f.tipo >= 0 && f.tipo < kTipoCount) add(Tr(kTipos[f.tipo]));
    if (!f.solicitante.empty()) add(std::string(Tr("Solicitante")) + ": " + f.solicitante);
    if (!f.texto.empty()) add(std::string(Tr("Observação")) + ": " + f.texto);
    if (!f.dataDe.empty() || !f.dataAte.empty()) {
        add(IsoToBR(f.dataDe) + " " + Tr("até") + " " + IsoToBR(f.dataAte));
    }
    return s.empty() ? std::string(Tr("Todas as horas")) : s;
}

} // namespace

HoursView::HoursView(Database& db, TaskCache& tasks, int pessoaId)
    : db_(db), tasks_(tasks), pessoaId_(pessoaId) {}

void HoursView::ClearFilters() {
    dataDe_[0] = dataAte_[0] = solicitante_[0] = texto_[0] = '\0';
    tarefa_ = 0;
    tipo_   = 0;
    dirty_  = true;
}

HoraFilter HoursView::CurrentFilter() const {
    HoraFilter  f;
    std::string iso;
    if (ParseDateBR(dataDe_, iso))  f.dataDe  = iso;
    if (ParseDateBR(dataAte_, iso)) f.dataAte = iso;
    f.pessoa      = pessoaId_;
    f.tarefa      = tarefa_ > 0 ? tarefa_ : 0;
    f.tipo        = tipo_ - 1;
    f.solicitante = TrimCopy(solicitante_);
    f.texto       = TrimCopy(texto_);
    return f;
}

void HoursView::SetPeriod(const std::string& isoFrom, const std::string& isoTo) {
    CopyToBuf(dataDe_, sizeof dataDe_, IsoToBR(isoFrom));
    CopyToBuf(dataAte_, sizeof dataAte_, IsoToBR(isoTo));
    dirty_ = true;
}

void HoursView::Reload() {
    const HoraFilter f = CurrentFilter();

    if (db_.QueryHours(f, rows_)) error_.clear();
    else                          error_ = db_.Error();

    totalMinutes_ = 0;
    for (const HoraRow& r : rows_) totalMinutes_ += DurationMinutes(r.e.inicio, r.e.fim);

    loadedVersion_ = db_.Version();
    loaded_        = true;
    dirty_         = false;
    resort_        = true;
}

namespace {

template <typename T>
int Cmp(const T& a, const T& b) {
    return (a > b) - (a < b);
}

} // namespace

// Colunas: 0 Índice, 1 Data, 2 Início, 3 Fim, 4 Duração, 5 Tarefa, 6 Tipo,
// 7 Solicitante, 8 Observação, 9 Ação (sem ordenação). Estável: empates mantêm a ordem anterior.
void HoursView::SortRows(const ImGuiTableSortSpecs* specs) {
    if (!specs || specs->SpecsCount <= 0) return;
    std::stable_sort(rows_.begin(), rows_.end(), [specs](const HoraRow& a, const HoraRow& b) {
        for (int n = 0; n < specs->SpecsCount; ++n) {
            const ImGuiTableColumnSortSpecs& sp = specs->Specs[n];
            int d = 0;
            switch (sp.ColumnIndex) {
            case 0:  d = Cmp(a.indice, b.indice); break;
            case 1:  d = a.e.data.compare(b.e.data); break;
            case 2:  d = a.e.inicio.compare(b.e.inicio); break;
            case 3:  d = a.e.fim.compare(b.e.fim); break;
            case 4:  d = Cmp(DurationMinutes(a.e.inicio, a.e.fim), DurationMinutes(b.e.inicio, b.e.fim)); break;
            case 5:  d = Cmp(a.e.tarefa, b.e.tarefa); break;
            case 6:  d = CompareNoCase(a.e.tipo, b.e.tipo); break;
            case 7:  d = CompareNoCase(a.e.solicitante, b.e.solicitante); break;
            case 8:  d = CompareNoCase(a.e.observacao, b.e.observacao); break;
            default: break;
            }
            if (d != 0) return sp.SortDirection == ImGuiSortDirection_Ascending ? d < 0 : d > 0;
        }
        return false;
    });
}

std::vector<TaskRow> HoursView::BuildSelectable(int currentTask) {
    return tasks_.SelectableWith(currentTask);
}

void HoursView::Draw() {
    if (dirty_ || !loaded_ || loadedVersion_ != db_.Version()) Reload();

    DrawFilters();
    DrawBuilder();
    ImGui::Spacing();
    DrawTable();
    DrawFooter();

    if (openEdit_) {
        editErr_.clear();
        ImGui::OpenPopup(Tr("Editar registro"));
        openEdit_ = false;
    }
    DrawEditPopup();
    if (openDelete_) {
        ImGui::OpenPopup(Tr("Excluir registro"));
        openDelete_ = false;
    }
    DrawDeletePopup();
}

void HoursView::DrawFilters() {
    ImGui::SeparatorText(Tr("Filtros"));
    DrawPeriodShortcuts();
    if (!ImGui::BeginTable("##filtros", 4)) return;

    ImGui::TableSetupColumn("##l1", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("##c1", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("##l2", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("##c2", ImGuiTableColumnFlags_WidthStretch);

    auto label = [](int col, const char* text) {
        ImGui::TableSetColumnIndex(col);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(text);
    };
    auto dateInput = [this](const char* id, char* buf, size_t cap) {
        const bool bad = InvalidDate(buf);
        if (bad) ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.45f, 0.12f, 0.12f, 1.0f));
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputTextWithHint(id, Tr("DD/MM/AAAA"), buf, cap,
                                     ImGuiInputTextFlags_CallbackCharFilter, FilterDateChars)) {
            dirty_ = true;
        }
        if (bad) ImGui::PopStyleColor();
    };

    // Linha 1: período
    ImGui::TableNextRow();
    label(0, Tr("Data de"));
    ImGui::TableSetColumnIndex(1);
    dateInput("##fde", dataDe_, sizeof dataDe_);
    label(2, Tr("Data até"));
    ImGui::TableSetColumnIndex(3);
    dateInput("##fate", dataAte_, sizeof dataAte_);

    // Linha 2: tipo
    ImGui::TableNextRow();
    label(0, Tr("Tipo"));
    ImGui::TableSetColumnIndex(1);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##ftipo", tipo_ == 0 ? Tr("Todos") : Tr(kTipos[tipo_ - 1]))) {
        if (ImGui::Selectable(Tr("Todos"), tipo_ == 0)) { tipo_ = 0; dirty_ = true; }
        for (int i = 0; i < kTipoCount; ++i) {
            if (ImGui::Selectable(Tr(kTipos[i]), tipo_ == i + 1)) { tipo_ = i + 1; dirty_ = true; }
        }
        ImGui::EndCombo();
    }

    // Linha 3: tarefa / solicitante
    ImGui::TableNextRow();
    label(0, Tr("Tarefa"));
    ImGui::TableSetColumnIndex(1);
    if (filterPicker_.Draw("##ftarefa", tarefa_, tasks_.All(), Tr("Todas as tarefas"), -FLT_MIN)) {
        dirty_ = true;
    }
    label(2, Tr("Solicitante"));
    ImGui::TableSetColumnIndex(3);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (SuggestInput("##fsolic", solicitante_, sizeof solicitante_, db_.Solicitantes(pessoaId_), -FLT_MIN)) {
        dirty_ = true;
    }

    // Linha 4: texto / limpar
    ImGui::TableNextRow();
    label(0, Tr("Observação"));
    ImGui::TableSetColumnIndex(1);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##ftexto", Tr("termos por vírgula; !termo exclui"), texto_, sizeof texto_)) dirty_ = true;
    ImGui::TableSetColumnIndex(3);
    if (ImGui::Button(Tr("Limpar filtros"))) ClearFilters();

    ImGui::EndTable();
}

void HoursView::DrawTable() {
    const float u      = ImGui::GetFontSize();
    const float footer = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    ImVec2 size(0.0f, ImGui::GetContentRegionAvail().y - footer);
    if (size.y < u * 6.0f) size.y = u * 6.0f;

    const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY |
                                  ImGuiTableFlags_Resizable | ImGuiTableFlags_Sortable |
                                  ImGuiTableFlags_SortMulti;
    int editRow = -1;

    if (ImGui::BeginTable("##horas", 10, flags, size)) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn(Tr("Índice"),      ImGuiTableColumnFlags_WidthFixed, u * 3.5f);
        ImGui::TableSetupColumn(Tr("Data"), ImGuiTableColumnFlags_WidthFixed |
                                        ImGuiTableColumnFlags_DefaultSort |
                                        ImGuiTableColumnFlags_PreferSortDescending, u * 5.5f);
        ImGui::TableSetupColumn(Tr("Início"),      ImGuiTableColumnFlags_WidthFixed, u * 3.5f);
        ImGui::TableSetupColumn(Tr("Fim"),         ImGuiTableColumnFlags_WidthFixed, u * 3.5f);
        ImGui::TableSetupColumn(Tr("Duração"),     ImGuiTableColumnFlags_WidthFixed, u * 4.0f);
        ImGui::TableSetupColumn(Tr("Tarefa"),      ImGuiTableColumnFlags_WidthFixed, u * 16.0f);
        ImGui::TableSetupColumn(Tr("Tipo"),        ImGuiTableColumnFlags_WidthFixed, u * 6.5f);
        ImGui::TableSetupColumn(Tr("Solicitante"), ImGuiTableColumnFlags_WidthFixed, u * 7.0f);
        ImGui::TableSetupColumn(Tr("Observação"),  ImGuiTableColumnFlags_WidthFixed, u * 20.0f);
        ImGui::TableSetupColumn(Tr("Ação"), ImGuiTableColumnFlags_WidthFixed |
                                        ImGuiTableColumnFlags_NoSort, u * 8.5f);
        ImGui::TableHeadersRow();

        if (ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs()) {
            if (specs->SpecsDirty || resort_) {
                SortRows(specs);
                specs->SpecsDirty = false;
                resort_           = false;
            }
        }

        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(rows_.size()));
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const HoraRow& r = rows_[static_cast<size_t>(i)];
                ImGui::PushID(r.indice);
                ImGui::TableNextRow();

                ImGui::TableSetColumnIndex(0);
                ImGui::Text("%d", r.indice);
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(IsoToBR(r.e.data).c_str());
                ImGui::TableSetColumnIndex(2);
                ImGui::TextUnformatted(r.e.inicio.c_str());
                ImGui::TableSetColumnIndex(3);
                ImGui::TextUnformatted(r.e.fim.c_str());
                ImGui::TableSetColumnIndex(4);
                ImGui::TextUnformatted(FormatDuration(DurationMinutes(r.e.inicio, r.e.fim)).c_str());
                ImGui::TableSetColumnIndex(5);
                const std::string taskText =
                    r.tarefaTitulo.empty()
                        ? TaskCode(r.e.tarefa) + Tr(" (sem cadastro)")
                        : TaskCode(r.e.tarefa) + "  " + r.tarefaTitulo;
                ImGui::TextUnformatted(taskText.c_str());
                TooltipIfHovered(taskText);

                ImGui::TableSetColumnIndex(6);
                ImGui::TextUnformatted(Tr(r.e.tipo.c_str()));
                ImGui::TableSetColumnIndex(7);
                ImGui::TextUnformatted(r.e.solicitante.c_str());

                ImGui::TableSetColumnIndex(8);
                ImGui::TextUnformatted(FlattenLines(r.e.observacao).c_str());
                TooltipIfHovered(r.e.observacao);

                ImGui::TableSetColumnIndex(9);
                if (ImGui::SmallButton(Tr("Editar"))) editRow = i;
                ImGui::SameLine();
                if (ImGui::SmallButton(Tr("Excluir"))) {
                    deleteIndice_ = r.indice;
                    openDelete_   = true;
                }

                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }

    if (editRow >= 0 && editRow < static_cast<int>(rows_.size())) {
        const HoraRow& r = rows_[static_cast<size_t>(editRow)];
        edit_.Load(r);
        editIndice_     = r.indice;
        editSelectable_ = BuildSelectable(r.e.tarefa);
        openEdit_       = true;
    }
}

void HoursView::DrawFooter() {
    if (!error_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ColorErr());
        ImGui::TextWrapped(Tr("Erro ao consultar: %s"), error_.c_str());
        ImGui::PopStyleColor();
        return;
    }
    ImGui::Text(Tr("%d registro(s)   Total: %s"), static_cast<int>(rows_.size()),
                FormatDuration(totalMinutes_).c_str());
    if (!message_.empty()) {
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Text, messageOk_ ? ColorOk() : ColorErr());
        ImGui::TextUnformatted(message_.c_str());
        ImGui::PopStyleColor();
    }
}

void HoursView::DrawEditPopup() {
    const float u = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(u * 34.0f, 0.0f));

    bool open = true;
    if (!ImGui::BeginPopupModal(Tr("Editar registro"), &open,
                                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        return;
    }

    edit_.Draw(editSelectable_, false, db_);

    if (!editErr_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ColorErr());
        ImGui::TextWrapped("%s", editErr_.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::Spacing();

    if (ImGui::Button(Tr("Salvar"), ImVec2(u * 7.0f, 0.0f))) {
        HoraEntry   e;
        std::string err;
        if (!edit_.Validate(editSelectable_, e, err, true)) {
            editErr_ = err;
        } else if (!db_.UpdateHour(editIndice_, e)) {
            editErr_ = Tr("Falha ao gravar: ") + db_.Error();
        } else {
            message_   = Tr("Registro #") + std::to_string(editIndice_) + Tr(" atualizado.");
            messageOk_ = true;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(Tr("Cancelar"), ImVec2(u * 7.0f, 0.0f))) ImGui::CloseCurrentPopup();

    ImGui::EndPopup();
}

void HoursView::DrawPeriodShortcuts() {
    const std::string now = NowDateTimeLocal();
    if (now.size() != 19) return;
    const int y = std::atoi(now.substr(0, 4).c_str());
    const int m = std::atoi(now.substr(5, 2).c_str());
    const std::string today = now.substr(0, 10);

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(Tr("Atalhos"));
    ImGui::SameLine();
    if (ImGui::SmallButton(Tr("Este mês"))) SetPeriod(DateIso(y, m, 1), today);
    ImGui::SameLine();
    if (ImGui::SmallButton(Tr("Mês anterior"))) {
        int py = y, pm = m - 1;
        if (pm < 1) { pm = 12; --py; }
        SetPeriod(DateIso(py, pm, 1), DateIso(py, pm, DaysInMonth(py, pm)));
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(Tr("Últimos 7 dias"))) SetPeriod(DaysAgoIso(6), today);
    ImGui::SameLine();
    if (ImGui::SmallButton(Tr("Este ano"))) SetPeriod(DateIso(y, 1, 1), today);
    ImGui::SameLine();
    if (ImGui::SmallButton(Tr("Ano passado"))) SetPeriod(DateIso(y - 1, 1, 1), DateIso(y - 1, 12, 31));
}

void HoursView::DrawBuilder() {
    const float u = ImGui::GetFontSize();
    if (!ImGui::CollapsingHeader(Tr("Montar gráfico para Relatórios"))) return;

    const char* models[kChartCount];
    for (int i = 0; i < kChartCount; ++i) models[i] = ChartName(static_cast<ChartKind>(i));
    const char* const medidas[2]   = { Tr("Tempo"), Tr("Quantidade") };
    const char* const agrupares[3] = { Tr("Séries (comparar)"), Tr("Tarefa"), Tr("Solicitante") };

    if (ImGui::BeginTable("##montar", 2)) {
        ImGui::TableSetupColumn("##ml", ImGuiTableColumnFlags_WidthFixed, u * 12.0f);
        ImGui::TableSetupColumn("##mc", ImGuiTableColumnFlags_WidthStretch);

        auto row = [](const char* label) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::TableSetColumnIndex(1);
        };

        row(Tr("Nome do gráfico"));
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputText("##gnome", chartName_, sizeof chartName_);

        row(Tr("Modelo"));
        ImGui::SetNextItemWidth(u * 14.0f);
        ImGui::Combo("##gmodelo", &chartModelo_, models, kChartCount);

        row(Tr("Medir por"));
        ImGui::SetNextItemWidth(u * 14.0f);
        ImGui::Combo("##gmedida", &chartMedida_, medidas, 2);

        row(Tr("Agrupar por"));
        ImGui::SetNextItemWidth(u * 14.0f);
        if (ImGui::Combo("##gagrupar", &chartAgrupar_, agrupares, 3) && chartAgrupar_ != 0 &&
            draftSeries_.size() > 1) {
            draftSeries_.resize(1);
        }
        ImGui::EndTable();
    }

    ImGui::Spacing();
    ImGui::TextUnformatted(Tr("Séries do gráfico"));
    ImGui::SetNextItemWidth(u * 16.0f);
    ImGui::InputTextWithHint("##snome", Tr("Nome da série"), seriesName_, sizeof seriesName_);
    ImGui::SameLine();
    if (ImGui::Button(Tr("Adicionar série com os filtros atuais"))) AddDraftSeries();

    if (draftSeries_.empty()) ImGui::TextDisabled("%s", Tr("Nenhuma série adicionada."));
    int removeIdx = -1;
    for (std::size_t i = 0; i < draftSeries_.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        ImGui::BulletText("%s: %s", draftSeries_[i].rotulo.c_str(),
                          FilterSummary(draftSeries_[i].filtro).c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton(Tr("Remover"))) removeIdx = static_cast<int>(i);
        ImGui::PopID();
    }
    if (removeIdx >= 0) draftSeries_.erase(draftSeries_.begin() + removeIdx);

    ImGui::Spacing();
    if (ImGui::Button(Tr("Enviar para Relatórios"), ImVec2(u * 14.0f, 0.0f))) SaveDraftChart();
}

void HoursView::AddDraftSeries() {
    const std::string label = TrimCopy(seriesName_);
    if (label.empty()) {
        message_   = Tr("Informe o nome da série.");
        messageOk_ = false;
        return;
    }
    if (InvalidDate(dataDe_) || InvalidDate(dataAte_)) {
        message_   = Tr("Corrija a data antes de adicionar a série.");
        messageOk_ = false;
        return;
    }
    if (chartAgrupar_ != 0 && !draftSeries_.empty()) {
        message_   = Tr("Agrupar por tarefa ou solicitante usa uma única série.");
        messageOk_ = false;
        return;
    }
    DatasetSeries s;
    s.rotulo = label;
    s.filtro = CurrentFilter();
    draftSeries_.push_back(s);
    seriesName_[0] = '\0';
    message_.clear();
}

void HoursView::SaveDraftChart() {
    const std::string name = TrimCopy(chartName_);
    if (name.empty()) {
        message_   = Tr("Informe o nome do gráfico.");
        messageOk_ = false;
        return;
    }
    if (draftSeries_.empty()) {
        message_   = Tr("Adicione ao menos uma série.");
        messageOk_ = false;
        return;
    }
    SavedChart c;
    c.pessoa  = pessoaId_;
    c.nome    = name;
    c.modelo  = chartModelo_;
    c.medida  = chartMedida_;
    c.agrupar = chartAgrupar_;
    c.series  = draftSeries_;
    if (!db_.SaveChart(c)) {
        message_   = Tr("Falha ao salvar o gráfico: ") + db_.Error();
        messageOk_ = false;
        return;
    }
    draftSeries_.clear();
    chartName_[0] = '\0';
    message_      = Tr("Gráfico enviado para Relatórios.");
    messageOk_    = true;
}

void HoursView::DrawDeletePopup() {
    const float u = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    bool open = true;
    if (!ImGui::BeginPopupModal(Tr("Excluir registro"), &open,
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        return;
    }
    ImGui::TextUnformatted((std::string(Tr("Registro #")) + std::to_string(deleteIndice_)).c_str());
    ImGui::TextWrapped("%s", Tr("Esta ação apaga o registro e não pode ser desfeita."));
    ImGui::Spacing();
    if (ImGui::Button(Tr("Excluir"), ImVec2(u * 7.0f, 0.0f))) {
        if (db_.DeleteHour(deleteIndice_)) {
            message_   = Tr("Registro #") + std::to_string(deleteIndice_) + Tr(" excluído.");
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
