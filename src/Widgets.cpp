#include "Widgets.h"
#include "Lang.h"

#include "ColorSchemes.h"
#include "Validation.h"

#include <map>

namespace {

std::string TaskLabel(const TaskRow& t) {
    return TaskCode(t.id) + "  " + t.titulo;
}

} // namespace

namespace {

// Tema claro = fundo das janelas com luminância alta.
bool IsLightTheme() {
    const ImVec4& bg = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
    return (0.299f * bg.x + 0.587f * bg.y + 0.114f * bg.z) > 0.55f;
}

ImVec4 Adapt(const ImVec4& c) {
    if (!IsLightTheme()) return c;
    return ImVec4(c.x * 0.55f, c.y * 0.55f, c.z * 0.55f, c.w);
}

} // namespace

ImVec4 ColorOk()   { return Adapt(ImVec4(0.45f, 0.90f, 0.45f, 1.0f)); }
ImVec4 ColorErr()  { return Adapt(ImVec4(1.00f, 0.45f, 0.45f, 1.0f)); }
ImVec4 ColorWarn() { return Adapt(ImVec4(1.00f, 0.72f, 0.30f, 1.0f)); }
ImVec4 ColorInfo() { return Adapt(ImVec4(0.45f, 0.75f, 1.00f, 1.0f)); }

ImVec4 PriorityColor(int index) {
    static const ImVec4 kColors[kPrioridadeCount] = {
        ImVec4(1.00f, 0.30f, 0.30f, 1.0f),   // 0 Imediata   vermelho
        ImVec4(1.00f, 0.50f, 0.20f, 1.0f),   // 1 Urgente    laranja
        ImVec4(1.00f, 0.76f, 0.25f, 1.0f),   // 2 Alta       âmbar
        ImVec4(0.60f, 0.85f, 0.50f, 1.0f),   // 3 Normal     verde
        ImVec4(0.40f, 0.75f, 0.95f, 1.0f),   // 4 Baixa      azul claro
        ImVec4(0.55f, 0.65f, 0.88f, 1.0f),   // 5 Baixíssima azul acinzentado
        ImVec4(0.50f, 0.80f, 0.75f, 1.0f),   // 6 Rotina     turquesa
        ImVec4(0.62f, 0.62f, 0.68f, 1.0f),   // 7 Postergada cinza
        ImVec4(0.35f, 0.60f, 0.40f, 1.0f),   // 8 Concluída  verde apagado
        ImVec4(0.58f, 0.42f, 0.42f, 1.0f)    // 9 Cancelada  vinho apagado
    };
    if (index < 0 || index >= kPrioridadeCount) index = kPrioridadeNormal;
    return Adapt(kColors[index]);
}

ImU32 RgbToU32(unsigned rgb, int alpha) {
    return IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, alpha);
}

void DrawSwatches(int scheme, float squareSize) {
    ImDrawList*  dl  = ImGui::GetWindowDrawList();
    const ImVec2 p   = ImGui::GetCursorScreenPos();
    const float  gap = 2.0f;
    for (int k = 0; k < kSchemeColors; ++k) {
        const float x = p.x + k * (squareSize + gap);
        dl->AddRectFilled(ImVec2(x, p.y), ImVec2(x + squareSize, p.y + squareSize),
                          RgbToU32(SchemeColor(scheme, k)), 2.0f);
    }
    ImGui::Dummy(ImVec2(kSchemeColors * (squareSize + gap), squareSize));
}

bool ColorSchemeCombo(const char* id, int& scheme, float width) {
    if (width != 0.0f) ImGui::SetNextItemWidth(width);
    bool changed = false;
    if (ImGui::BeginCombo(id, Tr(SchemeAt(scheme).name))) {
        const float u = ImGui::GetFontSize();
        for (int i = 0; i < SchemeCount(); ++i) {
            ImGui::PushID(i);
            if (ImGui::Selectable("##esquema", i == scheme)) {
                scheme  = i;
                changed = true;
            }
            ImGui::SameLine();
            ImGui::TextUnformatted(Tr(SchemeAt(i).name));
            ImGui::SameLine(u * 15.0f);
            DrawSwatches(i, u * 0.9f);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    return changed;
}

bool PriorityCombo(const char* id, const std::string& current, int& picked, float width) {
    if (width != 0.0f) ImGui::SetNextItemWidth(width);
    bool changed = false;
    ImGui::PushStyleColor(ImGuiCol_Text, PriorityColor(PriorityIndex(current)));
    const bool open = ImGui::BeginCombo(id, Tr(current.c_str()));
    ImGui::PopStyleColor();
    if (open) {
        for (int i = 0; i < kPrioridadeCount; ++i) {
            ImGui::PushStyleColor(ImGuiCol_Text, PriorityColor(i));
            const bool clicked = ImGui::Selectable(Tr(kPrioridades[i]), current == kPrioridades[i]);
            ImGui::PopStyleColor();
            if (clicked) {
                picked  = i;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

int FilterDateChars(ImGuiInputTextCallbackData* data) {
    const unsigned int c = data->EventChar;
    return ((c >= '0' && c <= '9') || c == '/') ? 0 : 1;
}

int FilterTimeChars(ImGuiInputTextCallbackData* data) {
    const unsigned int c = data->EventChar;
    return ((c >= '0' && c <= '9') || c == ':' || c == ',' || c == '.') ? 0 : 1;
}

void TooltipIfHovered(const std::string& text) {
    if (text.empty() || !ImGui::IsItemHovered()) return;
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

bool LabelCombo(const char* id, const std::string& current, const char* const* items, int count,
                int& picked, float width) {
    if (width != 0.0f) ImGui::SetNextItemWidth(width);
    bool changed = false;
    if (ImGui::BeginCombo(id, Tr(current.c_str()))) {
        for (int i = 0; i < count; ++i) {
            if (ImGui::Selectable(Tr(items[i]), current == items[i])) {
                picked  = i;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

bool TaskPicker::Draw(const char* id, int& taskId, const std::vector<TaskRow>& list,
                      const char* noneLabel, float width) {
    std::string preview;
    ImVec4 previewColor = ImGui::GetStyleColorVec4(ImGuiCol_Text);
    if (taskId <= 0) {
        preview = noneLabel ? noneLabel : Tr("Selecione uma tarefa...");
    } else {
        const TaskRow* found = nullptr;
        for (const TaskRow& t : list) {
            if (t.id == taskId) { found = &t; break; }
        }
        preview = found ? TaskLabel(*found) : TaskCode(taskId) + Tr(" (indisponível)");
        if (found) previewColor = PriorityColor(PriorityIndex(found->prioridade));
    }

    if (width != 0.0f) ImGui::SetNextItemWidth(width);
    bool changed = false;
    ImGui::PushStyleColor(ImGuiCol_Text, previewColor);
    const bool comboOpen = ImGui::BeginCombo(id, preview.c_str());
    ImGui::PopStyleColor();
    if (comboOpen) {
        if (ImGui::IsWindowAppearing()) {
            search_[0] = '\0';
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::InputTextWithHint("##busca", Tr("Buscar tarefa..."), search_, sizeof search_);
        ImGui::Separator();

        if (noneLabel && ImGui::Selectable(noneLabel, taskId <= 0)) {
            taskId  = 0;
            changed = true;
        }

        const std::string needle = search_;
        int shown = 0;
        for (const TaskRow& t : list) {
            const std::string label = TaskLabel(t) + "   [" + Tr(t.prioridade.c_str()) + "]";
            if (!ContainsNoCase(label, needle)) continue;
            ++shown;
            ImGui::PushID(t.id);
            ImGui::PushStyleColor(ImGuiCol_Text, PriorityColor(PriorityIndex(t.prioridade)));
            const bool clicked = ImGui::Selectable(label.c_str(), t.id == taskId);
            ImGui::PopStyleColor();
            if (clicked) {
                taskId  = t.id;
                changed = true;
            }
            ImGui::PopID();
        }
        if (shown == 0) ImGui::TextDisabled("%s", Tr("Nenhuma tarefa encontrada."));
        ImGui::EndCombo();
    }
    return changed;
}

bool SuggestInput(const char* id, char* buf, size_t cap, const std::vector<std::string>& options,
                  float width) {
    // Lista aberta por campo: fica visível enquanto o campo está ativo ou o mouse está sobre ela.
    // Usa uma área filha logo abaixo do campo (não um popup), para funcionar dentro de modais.
    static std::map<std::string, bool> openLists;
    bool& open = openLists[id];

    ImGui::SetNextItemWidth(width);
    bool changed = ImGui::InputText(id, buf, cap);
    const bool   active   = ImGui::IsItemActive();
    const ImVec2 itemSize = ImGui::GetItemRectSize();
    if (active) open = true;

    // Só o trecho após a última vírgula é sugerido; "a, !b" -> sugere para "b".
    const std::string full(buf);
    const std::string::size_type comma = full.find_last_of(',');
    const std::string head = comma == std::string::npos ? std::string() : full.substr(0, comma + 1);
    const std::string frag = comma == std::string::npos ? full : full.substr(comma + 1);

    std::string::size_type p = frag.find_first_not_of(" \t");
    bool negated = false;
    if (p != std::string::npos && frag[p] == '!') {
        negated = true;
        p = frag.find_first_not_of(" \t", p + 1);
    }
    std::string typed = p == std::string::npos ? std::string() : frag.substr(p);
    while (!typed.empty() && (typed.back() == ' ' || typed.back() == '\t')) typed.pop_back();

    std::vector<const std::string*> matches;
    if (!typed.empty()) {
        for (const std::string& o : options) {
            if (ContainsNoCase(o, typed)) {
                matches.push_back(&o);
                if (matches.size() >= 12) break;
            }
        }
    }
    if (matches.empty()) {
        if (!active) open = false;
        return changed;
    }

    if (open) {
        const std::size_t rows = matches.size() < 6 ? matches.size() : 6;
        const float       h    = ImGui::GetTextLineHeightWithSpacing() * static_cast<float>(rows) +
                           ImGui::GetStyle().WindowPadding.y * 2.0f;
        const std::string childId = std::string("##sugestoes") + id;
        bool picked  = false;
        bool hovered = false;
        if (ImGui::BeginChild(childId.c_str(), ImVec2(itemSize.x, h), ImGuiChildFlags_Borders)) {
            for (const std::string* o : matches) {
                if (ImGui::Selectable(o->c_str())) {
                    const std::string next = head + (head.empty() ? std::string() : std::string(" ")) +
                                             (negated ? "!" : "") + *o;
                    CopyToBuf(buf, cap, next);
                    changed = true;
                    picked  = true;
                    break;
                }
            }
            hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
        }
        ImGui::EndChild();
        if (picked) open = false;
        else if (!active && !hovered) open = false;
    }
    return changed;
}
