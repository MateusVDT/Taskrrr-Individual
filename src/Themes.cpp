#include "Themes.h"

#include "imgui.h"

namespace {

enum Kind { kDark, kLight, kClassic, kPalette };

struct ThemeDef {
    ThemeInfo info;
    Kind      kind;
    // Só para kPalette (0xRRGGBB):
    unsigned  bg;         // fundo das janelas
    unsigned  surface;    // fundo dos campos
    unsigned  text;
    unsigned  accent;     // botões, abas e cabeçalhos
    unsigned  accent2;    // marcas, seleção e realces
    float     rounding;
};

// O primeiro item é o padrão do programa (visual original).
const ThemeDef kThemes[] = {
    { { "padrao",     "Padrão (atual)"   }, kDark,    0, 0, 0, 0, 0, 4.0f },
    { { "claro",      "Claro"            }, kLight,   0, 0, 0, 0, 0, 4.0f },
    { { "classico",   "Clássico"         }, kClassic, 0, 0, 0, 0, 0, 4.0f },
    { { "catppuccin", "Catppuccin Mocha" }, kPalette, 0x1E1E2E, 0x313244, 0xCDD6F4, 0x7C6FAF, 0xA6E3A1, 6.0f },
    { { "nord",       "Nord"             }, kPalette, 0x2E3440, 0x3B4252, 0xECEFF4, 0x5E81AC, 0x88C0D0, 6.0f },
    { { "nuklear",    "Cinza Nuklear"    }, kPalette, 0x2E2E2E, 0x262626, 0xB0B0B0, 0x6B6B6B, 0xD0D0D0, 2.0f },
    { { "floresta",   "Verde Floresta"   }, kPalette, 0x0F170F, 0x1E2E1E, 0xD9E6D9, 0x3F8F3F, 0x73C773, 4.0f },
    { { "ametista",   "Ametista"         }, kPalette, 0x1A1522, 0x2A2236, 0xECE6F5, 0x8E4FC8, 0xC59BFF, 4.0f },
    { { "neon",       "Roxo Neon"        }, kPalette, 0x080810, 0x12122A, 0xFFFFFF, 0x5A2FE0, 0x1FE0E0, 4.0f },
    { { "onedark",    "One Dark"         }, kPalette, 0x282C34, 0x21252B, 0xABB2BF, 0x3E6FB0, 0x61AFEF, 3.0f },
    { { "bordo",      "Bordô"            }, kPalette, 0x160707, 0x351C1C, 0xE8E8E8, 0xB32B2B, 0xFF7A7A, 4.0f },
    { { "violeta",    "Violeta"          }, kPalette, 0x111111, 0x2B2B2B, 0xFFFFFF, 0x9A42FA, 0xB77CFF, 4.0f },
    { { "ardosia",    "Ardósia"          }, kPalette, 0x1C262B, 0x2F3B44, 0xF2F5FA, 0x3F7FE0, 0x6FA8FF, 6.0f },
    { { "noturno",    "Azul Noturno"     }, kPalette, 0x242429, 0x32373D, 0xEBEDF0, 0x3F6A99, 0x7FA8D4, 4.0f },
    { { "ciano",      "Cinza e Ciano"    }, kPalette, 0x14171C, 0x1D2229, 0xFFFFFF, 0x0A8FB8, 0x00C0FF, 4.0f },
    { { "aurora",     "Aurora"           }, kPalette, 0x1F1416, 0x3A2325, 0xFFE9D6, 0xE07B39, 0xFFB066, 6.0f },
    { { "solarized",        "Solarized"                     }, kPalette, 0xFDF6E3, 0xEEE8D5, 0x657B83, 0x268BD2, 0x2AA198, 4.0f },
    { { "solarized-dark",   "Solarized Dark"                }, kPalette, 0x002B36, 0x073642, 0x839496, 0x268BD2, 0x2AA198, 4.0f },
    { { "solarized-alto",   "Solarized Alto Contraste"      }, kPalette, 0xFFFDF5, 0xE8E0C8, 0x073642, 0x1A5FA0, 0x00695C, 4.0f },
    { { "solarized-dark-alto", "Solarized Dark Alto Contraste" }, kPalette, 0x00212B, 0x03323F, 0xFDF6E3, 0x4FA8E8, 0x2EE0C8, 4.0f },
};

constexpr int kThemeTotal = static_cast<int>(sizeof kThemes / sizeof kThemes[0]);

ImVec4 Rgb(unsigned hex, float alpha = 1.0f) {
    return ImVec4(static_cast<float>((hex >> 16) & 0xFF) / 255.0f,
                  static_cast<float>((hex >> 8) & 0xFF) / 255.0f,
                  static_cast<float>(hex & 0xFF) / 255.0f, alpha);
}

// Mistura linear: t = 0 -> a, t = 1 -> b.
ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t) {
    return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t,
                  a.w + (b.w - a.w) * t);
}

ImVec4 Alpha(ImVec4 c, float a) {
    c.w = a;
    return c;
}

// Deriva todas as cores usadas pelo programa a partir de 5 cores-base.
void ApplyPalette(ImGuiStyle& s, const ThemeDef& t) {
    ImVec4* c = s.Colors;

    const ImVec4 bg      = Rgb(t.bg);
    const ImVec4 surface = Rgb(t.surface);
    const ImVec4 text    = Rgb(t.text);
    const ImVec4 accent  = Rgb(t.accent);
    const ImVec4 accent2 = Rgb(t.accent2);
    const ImVec4 clear   = Alpha(bg, 0.0f);

    c[ImGuiCol_Text]         = text;
    c[ImGuiCol_TextDisabled] = Mix(text, bg, 0.55f);
    c[ImGuiCol_WindowBg]     = bg;
    c[ImGuiCol_ChildBg]      = clear;
    c[ImGuiCol_PopupBg]      = Mix(bg, surface, 0.55f);
    c[ImGuiCol_Border]       = Mix(bg, text, 0.20f);
    c[ImGuiCol_BorderShadow] = clear;

    c[ImGuiCol_FrameBg]        = surface;
    c[ImGuiCol_FrameBgHovered] = Mix(surface, accent, 0.30f);
    c[ImGuiCol_FrameBgActive]  = Mix(surface, accent, 0.50f);

    c[ImGuiCol_TitleBg]          = Mix(bg, surface, 0.50f);
    c[ImGuiCol_TitleBgActive]    = Mix(bg, accent, 0.35f);
    c[ImGuiCol_TitleBgCollapsed] = Mix(bg, surface, 0.30f);
    c[ImGuiCol_MenuBarBg]        = Mix(bg, surface, 0.50f);

    c[ImGuiCol_ScrollbarBg]          = Alpha(Mix(bg, surface, 0.50f), 0.60f);
    c[ImGuiCol_ScrollbarGrab]        = Mix(surface, text, 0.25f);
    c[ImGuiCol_ScrollbarGrabHovered] = Mix(surface, text, 0.40f);
    c[ImGuiCol_ScrollbarGrabActive]  = Mix(surface, text, 0.55f);

    c[ImGuiCol_CheckMark]        = accent2;
    c[ImGuiCol_SliderGrab]       = accent;
    c[ImGuiCol_SliderGrabActive] = accent2;

    c[ImGuiCol_Button]        = Mix(surface, accent, 0.55f);
    c[ImGuiCol_ButtonHovered] = Mix(surface, accent, 0.85f);
    c[ImGuiCol_ButtonActive]  = accent;

    c[ImGuiCol_Header]        = Mix(bg, accent, 0.40f);
    c[ImGuiCol_HeaderHovered] = Mix(bg, accent, 0.65f);
    c[ImGuiCol_HeaderActive]  = Mix(bg, accent, 0.90f);

    c[ImGuiCol_Separator]        = Mix(bg, text, 0.20f);
    c[ImGuiCol_SeparatorHovered] = Mix(bg, accent, 0.80f);
    c[ImGuiCol_SeparatorActive]  = accent2;

    c[ImGuiCol_ResizeGrip]        = Alpha(accent, 0.30f);
    c[ImGuiCol_ResizeGripHovered] = Alpha(accent, 0.65f);
    c[ImGuiCol_ResizeGripActive]  = Alpha(accent, 0.95f);

    c[ImGuiCol_Tab]                       = Mix(bg, accent, 0.30f);
    c[ImGuiCol_TabHovered]                = Mix(bg, accent, 0.75f);
    c[ImGuiCol_TabSelected]               = Mix(bg, accent, 0.60f);
    c[ImGuiCol_TabSelectedOverline]       = accent2;
    c[ImGuiCol_TabDimmed]                 = Mix(bg, accent, 0.18f);
    c[ImGuiCol_TabDimmedSelected]         = Mix(bg, accent, 0.40f);
    c[ImGuiCol_TabDimmedSelectedOverline] = Alpha(accent2, 0.50f);

    c[ImGuiCol_TableHeaderBg]     = Mix(bg, accent, 0.25f);
    c[ImGuiCol_TableBorderStrong] = Mix(bg, text, 0.25f);
    c[ImGuiCol_TableBorderLight]  = Mix(bg, text, 0.12f);
    c[ImGuiCol_TableRowBg]        = clear;
    c[ImGuiCol_TableRowBgAlt]     = Alpha(text, 0.05f);

    c[ImGuiCol_TextSelectedBg] = Alpha(accent2, 0.35f);
    c[ImGuiCol_NavCursor]      = accent2;
}

} // namespace

int ThemeCount() { return kThemeTotal; }

const ThemeInfo& ThemeAt(int index) {
    if (index < 0 || index >= kThemeTotal) index = 0;
    return kThemes[index].info;
}

int ThemeIndexById(const std::string& id) {
    for (int i = 0; i < kThemeTotal; ++i) {
        if (id == kThemes[i].info.id) return i;
    }
    return 0;
}

void ApplyTheme(const std::string& id) {
    const ThemeDef& t = kThemes[ThemeIndexById(id)];
    ImGuiStyle&     s = ImGui::GetStyle();

    switch (t.kind) {
    case kLight:   ImGui::StyleColorsLight();   break;
    case kClassic: ImGui::StyleColorsClassic(); break;
    case kDark:
    case kPalette: ImGui::StyleColorsDark();    break;
    }
    if (t.kind == kPalette) ApplyPalette(s, t);

    // Layout comum a todos os temas (o mesmo do visual original).
    s.WindowRounding = 0.0f;
    s.FrameRounding  = t.rounding;
    s.FramePadding   = ImVec2(8.0f, 5.0f);
    s.ItemSpacing    = ImVec2(8.0f, 10.0f);

    // Demais arredondamentos: padrão do ImGui nos temas nativos, os do tema nos demais.
    const ImGuiStyle def;
    const bool custom = (t.kind == kPalette);
    s.PopupRounding     = custom ? t.rounding : def.PopupRounding;
    s.GrabRounding      = custom ? t.rounding : def.GrabRounding;
    s.TabRounding       = custom ? t.rounding : def.TabRounding;
    s.ScrollbarRounding = custom ? t.rounding + 4.0f : def.ScrollbarRounding;
}
