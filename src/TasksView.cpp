#include "TasksView.h"
#include "Lang.h"

#include <algorithm>
#include <cfloat>
#include <optional>
#include <vector>

#include "imgui.h"

#include "TaskCache.h"
#include "Validation.h"
#include "Widgets.h"

TasksView::TasksView(Database& db, TaskCache& tasks, bool hideClosedDefault)
    : db_(db), tasks_(tasks), hideClosed_(hideClosedDefault) {}

void TasksView::SetMessage(bool ok, const std::string& msg) {
    messageOk_ = ok;
    message_   = msg;
}

void TasksView::AddTask() {
    TaskRow t;
    t.titulo = TrimCopy(titulo_);
    if (t.titulo.empty()) {
        SetMessage(false, Tr("Informe o título da tarefa."));
        return;
    }
    t.status     = kStatus[status_];
    t.prioridade = kPrioridades[prioridade_];

    int newId = 0;
    if (!db_.InsertTask(t, newId)) {
        SetMessage(false, Tr("Falha ao gravar: ") + db_.Error());
        return;
    }
    titulo_[0] = '\0';
    SetMessage(true, Tr("Tarefa ") + TaskCode(newId) + Tr(" adicionada."));
}

void TasksView::Draw() {
    const float u = ImGui::GetFontSize();
    const std::vector<TaskRow>& all = tasks_.All();

    // ---- Nova tarefa
    ImGui::SeparatorText(Tr("Nova tarefa"));
    bool addRequested = false;
    if (ImGui::BeginTable("##nova", 2)) {
        ImGui::TableSetupColumn("##r", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("##c", ImGuiTableColumnFlags_WidthStretch);

        auto row = [](const char* label) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::TableSetColumnIndex(1);
        };

        row(Tr("Título"));
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputTextWithHint("##titulo", Tr("Descreva a tarefa"), titulo_, sizeof titulo_,
                                     ImGuiInputTextFlags_EnterReturnsTrue)) {
            addRequested = true;
        }

        row(Tr("Status"));
        ImGui::SetNextItemWidth(u * 12.0f);
        ImGui::Combo("##status", &status_, TrList(kStatus, kStatusCount), kStatusCount);

        row(Tr("Prioridade"));
        {
            int picked = 0;
            if (PriorityCombo("##prioridade", kPrioridades[prioridade_], picked, u * 12.0f)) {
                prioridade_ = picked;
            }
        }

        ImGui::EndTable();
    }
    ImGui::BeginDisabled(!db_.IsOpen());
    if (ImGui::Button(Tr("Adicionar tarefa"), ImVec2(u * 9.5f, 0.0f))) addRequested = true;
    ImGui::EndDisabled();
    if (addRequested && db_.IsOpen()) AddTask();

    if (!message_.empty()) {
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Text, messageOk_ ? ColorOk() : ColorErr());
        ImGui::TextUnformatted(message_.c_str());
        ImGui::PopStyleColor();
    }
    if (!tasks_.Error().empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ColorErr());
        ImGui::TextWrapped(Tr("Erro ao carregar tarefas: %s"), tasks_.Error().c_str());
        ImGui::PopStyleColor();
    }

    // ---- Lista
    ImGui::SeparatorText(Tr("Tarefas"));
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(Tr("Buscar"));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(u * 16.0f);
    ImGui::InputTextWithHint("##busca", Tr("ID ou título"), busca_, sizeof busca_);
    ImGui::SameLine();
    ImGui::Checkbox(Tr("Ocultar concluídas e canceladas"), &hideClosed_);

    const std::string needle = TrimCopy(busca_);
    std::vector<const TaskRow*> view;
    for (const TaskRow& t : all) {
        if (hideClosed_ && IsClosed(t.prioridade)) continue;
        if (!ContainsNoCase(TaskCode(t.id) + " " + t.titulo, needle)) continue;
        view.push_back(&t);
    }
    // 'all' já vem ordenada por prioridade (0 primeiro) e ID pelo TaskCache.

    const float footer = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    ImVec2 size(0.0f, ImGui::GetContentRegionAvail().y - footer);
    if (size.y < u * 6.0f) size.y = u * 6.0f;

    std::optional<TaskRow> pending;   // alteração gravada após o laço
    int editRequest = 0;

    const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable |
                                  ImGuiTableFlags_Sortable | ImGuiTableFlags_SortMulti;
    if (ImGui::BeginTable("##tarefas", 5, flags, size)) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn(Tr("ID"),         ImGuiTableColumnFlags_WidthFixed,   u * 5.0f);
        ImGui::TableSetupColumn(Tr("Título"),     ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn(Tr("Status"),     ImGuiTableColumnFlags_WidthFixed,   u * 10.0f);
        ImGui::TableSetupColumn(Tr("Prioridade"), ImGuiTableColumnFlags_WidthFixed |
                                              ImGuiTableColumnFlags_DefaultSort, u * 10.5f);
        ImGui::TableSetupColumn(Tr("Ação"),       ImGuiTableColumnFlags_WidthFixed |
                                              ImGuiTableColumnFlags_NoSort,       u * 4.0f);
        ImGui::TableHeadersRow();

        // Ordenação pelos títulos das colunas (a cada quadro; a lista é pequena).
        if (const ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs()) {
            if (specs->SpecsCount > 0) {
                std::stable_sort(view.begin(), view.end(), [specs](const TaskRow* a, const TaskRow* b) {
                    for (int n = 0; n < specs->SpecsCount; ++n) {
                        const ImGuiTableColumnSortSpecs& sp = specs->Specs[n];
                        int d = 0;
                        switch (sp.ColumnIndex) {
                        case 0: d = (a->id > b->id) - (a->id < b->id); break;
                        case 1: d = CompareNoCase(a->titulo, b->titulo); break;
                        case 2: {
                            const int sa = IndexOfLabel(kStatus, kStatusCount, a->status);
                            const int sb = IndexOfLabel(kStatus, kStatusCount, b->status);
                            d = (sa > sb) - (sa < sb);
                            break;
                        }
                        case 3: {
                            const int pa = PriorityIndex(a->prioridade);
                            const int pb = PriorityIndex(b->prioridade);
                            d = (pa > pb) - (pa < pb);
                            break;
                        }
                        default: break;
                        }
                        if (d != 0) return sp.SortDirection == ImGuiSortDirection_Ascending ? d < 0 : d > 0;
                    }
                    return false;
                });
            }
        }

        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(view.size()));
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const TaskRow& t = *view[static_cast<size_t>(i)];
                ImGui::PushID(t.id);
                ImGui::TableNextRow();

                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(TaskCode(t.id).c_str());

                ImGui::TableSetColumnIndex(1);
                if (IsClosed(t.prioridade)) ImGui::TextDisabled("%s", t.titulo.c_str());
                else                  ImGui::TextUnformatted(t.titulo.c_str());
                TooltipIfHovered(t.titulo);

                int picked = 0;
                ImGui::TableSetColumnIndex(2);
                if (LabelCombo("##st", t.status, kStatus, kStatusCount, picked, -FLT_MIN)) {
                    TaskRow upd = t;
                    upd.status  = kStatus[picked];
                    pending     = upd;
                }
                ImGui::TableSetColumnIndex(3);
                if (PriorityCombo("##pr", t.prioridade, picked, -FLT_MIN)) {
                    TaskRow upd    = t;
                    upd.prioridade = kPrioridades[picked];
                    pending        = upd;
                }
                ImGui::TableSetColumnIndex(4);
                if (ImGui::SmallButton(Tr("Editar"))) editRequest = t.id;

                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }

    ImGui::Text(Tr("%d de %d tarefa(s) exibida(s)"), static_cast<int>(view.size()),
                static_cast<int>(all.size()));

    if (pending) {
        if (db_.UpdateTask(*pending)) {
            SetMessage(true, Tr("Tarefa ") + TaskCode(pending->id) + Tr(" atualizada."));
        } else {
            SetMessage(false, Tr("Falha ao gravar: ") + db_.Error());
        }
    }
    if (editRequest > 0) {
        for (const TaskRow& t : all) {
            if (t.id != editRequest) continue;
            editId_ = t.id;
            CopyToBuf(editTitulo_, sizeof editTitulo_, t.titulo);
            editStatus_     = std::max(0, IndexOfLabel(kStatus, kStatusCount, t.status));
            editPrioridade_ = PriorityIndex(t.prioridade);
            editErr_.clear();
            openEdit_ = true;
            break;
        }
    }

    if (openEdit_) {
        ImGui::OpenPopup(Tr("Editar tarefa"));
        openEdit_ = false;
    }
    DrawEditPopup();
}

void TasksView::DrawEditPopup() {
    const float u = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(u * 30.0f, 0.0f));

    bool open = true;
    if (!ImGui::BeginPopupModal(Tr("Editar tarefa"), &open,
                                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        return;
    }

    if (ImGui::BeginTable("##edtarefa", 2)) {
        ImGui::TableSetupColumn("##r", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("##c", ImGuiTableColumnFlags_WidthStretch);

        auto row = [](const char* label) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::TableSetColumnIndex(1);
        };

        row(Tr("Título"));
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputText("##edtitulo", editTitulo_, sizeof editTitulo_);
        row(Tr("Status"));
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::Combo("##edstatus", &editStatus_, TrList(kStatus, kStatusCount), kStatusCount);
        row(Tr("Prioridade"));
        {
            int picked = 0;
            if (PriorityCombo("##edprioridade", kPrioridades[editPrioridade_], picked, -FLT_MIN)) {
                editPrioridade_ = picked;
            }
        }
        ImGui::EndTable();
    }

    if (!editErr_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ColorErr());
        ImGui::TextWrapped("%s", editErr_.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::Spacing();

    if (ImGui::Button(Tr("Salvar"), ImVec2(u * 7.0f, 0.0f))) {
        TaskRow t;
        t.id         = editId_;
        t.titulo     = TrimCopy(editTitulo_);
        t.status     = kStatus[editStatus_];
        t.prioridade = kPrioridades[editPrioridade_];
        if (t.titulo.empty()) {
            editErr_ = Tr("Informe o título da tarefa.");
        } else if (!db_.UpdateTask(t)) {
            editErr_ = Tr("Falha ao gravar: ") + db_.Error();
        } else {
            SetMessage(true, Tr("Tarefa ") + TaskCode(t.id) + Tr(" atualizada."));
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(Tr("Cancelar"), ImVec2(u * 7.0f, 0.0f))) ImGui::CloseCurrentPopup();

    ImGui::EndPopup();
}
