#include "HoursView.h"
#include "Lang.h"

#include <algorithm>
#include <cfloat>

#include "imgui.h"

#include "TaskCache.h"
#include "Validation.h"

namespace {

bool InvalidDate(const char* s) {
    std::string iso;
    return s[0] != '\0' && !ParseDateBR(s, iso);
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

void HoursView::Reload() {
    HoraFilter  f;
    std::string iso;
    if (ParseDateBR(dataDe_, iso))  f.dataDe  = iso;
    if (ParseDateBR(dataAte_, iso)) f.dataAte = iso;
    f.pessoa      = pessoaId_;
    f.tarefa      = tarefa_ > 0 ? tarefa_ : 0;
    f.tipo        = tipo_ - 1;
    f.solicitante = TrimCopy(solicitante_);
    f.texto       = TrimCopy(texto_);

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
    ImGui::Spacing();
    DrawTable();
    DrawFooter();

    if (openEdit_) {
        editErr_.clear();
        ImGui::OpenPopup(Tr("Editar registro"));
        openEdit_ = false;
    }
    DrawEditPopup();
}

void HoursView::DrawFilters() {
    ImGui::SeparatorText(Tr("Filtros"));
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
    if (ImGui::InputText("##fsolic", solicitante_, sizeof solicitante_)) dirty_ = true;

    // Linha 4: texto / limpar
    ImGui::TableNextRow();
    label(0, Tr("Observação"));
    ImGui::TableSetColumnIndex(1);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##ftexto", Tr("contém..."), texto_, sizeof texto_)) dirty_ = true;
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
                                        ImGuiTableColumnFlags_NoSort, u * 4.0f);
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

    edit_.Draw(editSelectable_, false);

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
