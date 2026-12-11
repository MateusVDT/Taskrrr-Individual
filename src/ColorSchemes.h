#pragma once
#include <string>

// Esquemas de cores dos gráficos: 12 cores cada (0xRRGGBB), usadas em ordem e repetidas se
// houver mais categorias que cores.
struct SchemeInfo {
    const char* id;     // ASCII estável, gravado no INI
    const char* name;   // nome exibido
};

inline constexpr int      kSchemeColors = 12;
inline constexpr unsigned kOthersColor  = 0x9E9E9E;   // fatia "Outros"

int               SchemeCount();
const SchemeInfo& SchemeAt(int index);
int               SchemeIndexById(const std::string& id);   // 0 se desconhecido
unsigned          SchemeColor(int scheme, int index);        // index circular
