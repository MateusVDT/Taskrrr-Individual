#pragma once
#include <cstdio>
#include <string>
#include <vector>

#include "imgui.h"

#include "Database.h"

// Cores de status; escurecidas automaticamente em temas claros para manter o contraste.
ImVec4 ColorOk();
ImVec4 ColorErr();
ImVec4 ColorWarn();
ImVec4 ColorInfo();

// Cor da prioridade (índice 0-9; fora da faixa = Normal).
ImVec4 PriorityColor(int index);

// 0xRRGGBB -> cor do ImGui.
ImU32 RgbToU32(unsigned rgb, int alpha = 255);

// Faixa com as 12 cores de um esquema.
void DrawSwatches(int scheme, float squareSize);

// Combo de esquemas de cores (cada item mostra a faixa de cores). 'scheme' = índice.
bool ColorSchemeCombo(const char* id, int& scheme, float width);

// Combo das prioridades (itens e texto atual coloridos). 'picked' recebe o índice escolhido.
bool PriorityCombo(const char* id, const std::string& current, int& picked, float width);

inline void CopyToBuf(char* dst, size_t cap, const std::string& src) {
    std::snprintf(dst, cap, "%s", src.c_str());
}

// Filtros de caracteres para InputText (ImGuiInputTextFlags_CallbackCharFilter).
int FilterDateChars(ImGuiInputTextCallbackData* data);   // 0-9 e /
int FilterTimeChars(ImGuiInputTextCallbackData* data);   // 0-9 : , .

// Tooltip com quebra de linha, exibido se o último item estiver sob o mouse.
void TooltipIfHovered(const std::string& text);

// Combo simples sobre uma lista de rótulos; 'current' é exibido mesmo se não
// estiver na lista. Devolve true e preenche 'picked' quando o usuário escolhe.
bool LabelCombo(const char* id, const std::string& current, const char* const* items, int count,
                int& picked, float width);

// Campo de texto com sugestões. Enquanto digita, lista os valores de 'options' que contêm o
// trecho após a última vírgula (um '!' inicial é preservado). Devolve true se o texto mudou.
bool SuggestInput(const char* id, char* buf, size_t cap, const std::vector<std::string>& options,
                  float width);

// Combo pesquisável de tarefas. noneLabel != nullptr adiciona a opção "nenhuma"
// (ID 0). Só permite escolher itens de 'list'.
class TaskPicker {
public:
    bool Draw(const char* id, int& taskId, const std::vector<TaskRow>& list,
              const char* noneLabel, float width);

private:
    char search_[64] = {};
};
