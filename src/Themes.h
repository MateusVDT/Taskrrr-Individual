#pragma once
#include <string>

struct ThemeInfo {
    const char* id;     // ASCII estável, gravado no INI
    const char* name;   // nome exibido
};

int               ThemeCount();
const ThemeInfo&  ThemeAt(int index);
int               ThemeIndexById(const std::string& id);   // 0 ("Padrão") se desconhecido

// Aplica o tema (cores e arredondamentos) ao contexto ImGui atual.
// O tema "padrao" é o visual original do programa.
void ApplyTheme(const std::string& id);
