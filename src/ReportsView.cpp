#include "ReportsView.h"
#include "Lang.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>

#include "imgui.h"

#include "ColorSchemes.h"
#include "Config.h"
#include "FileDialog.h"
#include "ReportPdf.h"
#include "Review.h"
#include "TaskCache.h"
#include "Validation.h"

namespace {

constexpr double      kPi        = 3.14159265358979323846;
constexpr std::size_t kMaxCharts = 24;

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

// Corta o texto (em caracteres UTF-8 inteiros) para caber em maxW pixels.
std::string ClipText(const std::string& s, float maxW) {
    if (ImGui::CalcTextSize(s.c_str()).x <= maxW) return s;
    std::string t = s;
    while (!t.empty() && ImGui::CalcTextSize((t + "...").c_str()).x > maxW) {
        std::size_t cut = t.size() - 1;
        while (cut > 0 && (static_cast<unsigned char>(t[cut]) & 0xC0) == 0x80) --cut;
        t.erase(cut);
    }
    return t + "...";
}

// Setor circular preenchido; fatias grandes são divididas em partes convexas (<= 90 graus)
// com leve sobreposição para não deixar fresta.
void FillSector(ImDrawList* dl, const ImVec2& c, float r, double a0, double a1, ImU32 col) {
    const double chunk = kPi / 2.0;
    double       a     = a0;
    while (a < a1 - 1e-9) {
        const double b     = std::min(a + chunk, a1);
        const double bEnd  = (b < a1 - 1e-9) ? b + 0.02 : b;
        const int    steps = std::max(2, static_cast<int>(std::ceil((bEnd - a) / 0.05)));
        std::vector<ImVec2> pts;
        pts.push_back(c);
        for (int k = 0; k <= steps; ++k) {
            const double t = a + (bEnd - a) * k / steps;
            pts.push_back(ImVec2(c.x + r * static_cast<float>(std::cos(t)), c.y + r * static_cast<float>(std::sin(t))));
        }
        dl->AddConvexPolyFilled(pts.data(), static_cast<int>(pts.size()), col);
        a = b;
    }
}

int TipoFor(ReportKind r, int sel) {
    switch (sel) {
    case 1:  return 0;    // Trabalho
    case 2:  return 1;    // Interrupção
    case 3:  return -1;   // Todos
    default: return r == ReportKind::Solicitantes ? -1 : 0;
    }
}

unsigned SliceRgb(const ChartInstance& c, std::size_t i) {
    return c.data.slices[i].others ? kOthersColor : SchemeColor(c.spec.scheme, static_cast<int>(i));
}

} // namespace

ReportsView::ReportsView(Database& db, TaskCache& tasks, AppConfig& cfg)
    : db_(db), tasks_(tasks), cfg_(cfg) {
    scheme_ = SchemeIndexById(cfg.colorScheme);
    const std::string now = NowDateTimeLocal();
    if (now.size() == 19) SetPeriod(now.substr(0, 8) + "01", now.substr(0, 10));
}

void ReportsView::SetPeriod(const std::string& isoFrom, const std::string& isoTo) {
    CopyToBuf(from_, sizeof from_, IsoToBR(isoFrom));
    CopyToBuf(to_, sizeof to_, IsoToBR(isoTo));
}

void ReportsView::Generate() {
    std::string de, ate;
    if (!ParseDateBR(from_, de) || !ParseDateBR(to_, ate)) {
        message_ = Tr("Período inválido. Use DD/MM/AAAA.");
        messageOk_ = false;
        return;
    }
    if (de > ate) {
        message_ = Tr("A data inicial deve ser anterior ou igual à final.");
        messageOk_ = false;
        return;
    }

    int reports = 0, kinds = 0;
    for (bool b : reportSel_) reports += b ? 1 : 0;
    for (bool b : chartSel_) kinds += b ? 1 : 0;
    if (reports == 0 || kinds == 0) {
        message_ = Tr("Marque ao menos um relatório e um modelo de gráfico.");
        messageOk_ = false;
        return;
    }
    if (charts_.size() + static_cast<std::size_t>(reports * kinds) > kMaxCharts) {
        message_ = Tr("Limite de ") + std::to_string(kMaxCharts) + Tr(" gráficos. Remova alguns ou use Limpar gráficos.");
        messageOk_ = false;
        return;
    }

    int created = 0;
    for (int r = 0; r < kReportCount; ++r) {
        if (!reportSel_[r]) continue;
        ChartSpec base;
        base.report = static_cast<ReportKind>(r);
        base.de     = de;
        base.ate    = ate;
        base.tipo   = TipoFor(base.report, tipoSel_);
        base.metric = static_cast<Metric>(metricSel_);
        base.tarefa = base.report == ReportKind::Interrupcoes ? tarefa_ : 0;
        base.scheme = scheme_;

        std::vector<ReportItem> items;
        if (!db_.ReportAggregate(MakeQuery(base, cfg_.pessoaId), items)) {
            message_ = Tr("Falha ao consultar: ") + db_.Error();
            messageOk_ = false;
            return;
        }
        const TaskRow* task = base.tarefa > 0 ? tasks_.Find(base.tarefa) : nullptr;
        const std::string taskLabel = base.tarefa > 0 ? TaskCode(base.tarefa) + (task ? "  " + task->titulo : std::string()) : std::string();
        const ChartData data = BuildChartData(base, items, taskLabel);

        for (int k = 0; k < kChartCount; ++k) {
            if (!chartSel_[k]) continue;
            ChartInstance ci;
            ci.spec       = base;
            ci.spec.chart = static_cast<ChartKind>(k);
            ci.data       = data;
            charts_.push_back(ci);
            ++created;
        }
    }
    message_ = std::to_string(created) + Tr(" gráfico(s) gerado(s).");
    messageOk_ = true;
}

void ReportsView::RefreshAll() {
    for (ChartInstance& c : charts_) {
        if (c.savedId > 0) {
            const SavedChart* s = FindSaved(c.savedId);
            if (s && !ComputeSaved(*s, c.data)) return;
            continue;
        }
        std::vector<ReportItem> items;
        if (!db_.ReportAggregate(MakeQuery(c.spec, cfg_.pessoaId), items)) {
            message_ = Tr("Falha ao consultar: ") + db_.Error();
            messageOk_ = false;
            return;
        }
        const TaskRow* task = c.spec.tarefa > 0 ? tasks_.Find(c.spec.tarefa) : nullptr;
        const std::string taskLabel = c.spec.tarefa > 0 ? TaskCode(c.spec.tarefa) + (task ? "  " + task->titulo : std::string()) : std::string();
        c.data = BuildChartData(c.spec, items, taskLabel);
    }
    message_ = Tr("Dados atualizados.");
    messageOk_ = true;
}

void ReportsView::ExportPdf() {
    if (charts_.empty()) return;
    const std::string now = NowDateTimeLocal();
    const std::string day = now.size() == 19 ? now.substr(0, 10) : std::string(Tr("relatorio"));

    const std::wstring path = PickSavePdfPath(L"Relatorio_" + Utf8ToWide(day) + L".pdf");
    if (path.empty()) return;   // cancelado

    const std::string header = std::string(Tr("Gerado em ")) + IsoToBR(day) +
                               (now.size() == 19 ? " " + now.substr(11, 5) : std::string());
    if (WriteBinaryFile(path, BuildReportPdf(charts_, header))) {
        lastPdf_   = path;
        message_   = Tr("PDF salvo em ") + WideToUtf8(path);
        messageOk_ = true;
    } else {
        message_   = Tr("Não foi possível gravar o arquivo (verifique se ele está aberto em outro programa).");
        messageOk_ = false;
    }
}

void ReportsView::Draw() {
    if (!savedLoaded_ || savedVersion_ != db_.Version()) LoadSaved();
    DrawControls();
    DrawSaved();
    DrawCharts();
}

void ReportsView::DrawControls() {
    const char* const kTipoItems[4]   = { Tr("Padrão do relatório"), Tr("Trabalho"), Tr("Interrupção"), Tr("Todos") };
    const char* const kMetricItems[3] = { Tr("Padrão do relatório"), Tr("Tempo"), Tr("Quantidade") };
    const float u = ImGui::GetFontSize();

    ImGui::SeparatorText(Tr("Novos gráficos"));
    if (ImGui::BeginTable("##controles", 2)) {
        ImGui::TableSetupColumn("##r", ImGuiTableColumnFlags_WidthFixed, u * 12.0f);
        ImGui::TableSetupColumn("##c", ImGuiTableColumnFlags_WidthStretch);

        auto row = [](const char* label) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::TableSetColumnIndex(1);
        };

        row(Tr("Período"));
        ImGui::SetNextItemWidth(u * 8.0f);
        ImGui::InputTextWithHint("##de", Tr("DD/MM/AAAA"), from_, sizeof from_, ImGuiInputTextFlags_CallbackCharFilter, FilterDateChars);
        ImGui::SameLine();
        ImGui::TextUnformatted(Tr("até"));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(u * 8.0f);
        ImGui::InputTextWithHint("##ate", Tr("DD/MM/AAAA"), to_, sizeof to_, ImGuiInputTextFlags_CallbackCharFilter, FilterDateChars);

        const std::string now = NowDateTimeLocal();
        if (now.size() == 19) {
            const int y = std::atoi(now.substr(0, 4).c_str());
            const int m = std::atoi(now.substr(5, 2).c_str());
            const std::string today = now.substr(0, 10);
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
            if (ImGui::SmallButton(Tr("Últimos 30 dias"))) SetPeriod(DaysAgoIso(29), today);
            ImGui::SameLine();
            if (ImGui::SmallButton(Tr("Este ano"))) SetPeriod(DateIso(y, 1, 1), today);
        }

        row(Tr("Relatórios"));
        for (int i = 0; i < kReportCount; ++i) {
            if (i > 0) ImGui::SameLine(0.0f, u);
            ImGui::Checkbox(ReportName(static_cast<ReportKind>(i)), &reportSel_[i]);
        }

        row(Tr("Modelos de gráfico"));
        for (int i = 0; i < kChartCount; ++i) {
            if (i > 0) ImGui::SameLine(0.0f, u);
            ImGui::Checkbox(ChartName(static_cast<ChartKind>(i)), &chartSel_[i]);
        }

        row(Tr("Tipo de input"));
        ImGui::SetNextItemWidth(u * 12.0f);
        ImGui::Combo("##tipo", &tipoSel_, kTipoItems, 4);
        ImGui::SameLine(0.0f, u);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(Tr("Medir por"));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(u * 12.0f);
        ImGui::Combo("##metrica", &metricSel_, kMetricItems, 3);

        row(Tr("Tarefa (interrupções)"));
        picker_.Draw("##tarefa", tarefa_, tasks_.All(), Tr("Todas (agrupar por tarefa)"), u * 26.0f);

        row(Tr("Esquema de cores"));
        ColorSchemeCombo("##cores", scheme_, u * 16.0f);

        ImGui::EndTable();
    }

    ImGui::BeginDisabled(!db_.IsOpen());
    if (ImGui::Button(Tr("Gerar gráficos"), ImVec2(u * 9.0f, 0.0f))) Generate();
    ImGui::EndDisabled();

    ImGui::BeginDisabled(charts_.empty());
    ImGui::SameLine();
    if (ImGui::Button(Tr("Atualizar dados"), ImVec2(u * 9.0f, 0.0f))) RefreshAll();
    ImGui::SameLine();
    if (ImGui::Button(Tr("Limpar gráficos"), ImVec2(u * 9.0f, 0.0f))) {
        charts_.clear();
        message_.clear();
    }
    ImGui::SameLine();
    if (ImGui::Button(Tr("Exportar PDF..."), ImVec2(u * 9.5f, 0.0f))) ExportPdf();
    ImGui::EndDisabled();

    if (!lastPdf_.empty()) {
        ImGui::SameLine();
        if (ImGui::Button(Tr("Abrir último PDF"), ImVec2(u * 9.5f, 0.0f))) OpenWithShell(lastPdf_);
    }

    if (!message_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, messageOk_ ? ColorOk() : ColorErr());
        ImGui::TextWrapped("%s", message_.c_str());
        ImGui::PopStyleColor();
    }
}

void ReportsView::DrawCharts() {
    const float u = ImGui::GetFontSize();
    ImGui::SeparatorText((Tr("Gráficos (") + std::to_string(charts_.size()) + ")").c_str());
    if (charts_.empty()) {
        ImGui::TextDisabled("%s", Tr("Escolha o período, os relatórios e os modelos acima e clique em Gerar gráficos."));
        return;
    }

    ImGui::BeginChild("##cards", ImVec2(0.0f, 0.0f));
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float availW  = ImGui::GetContentRegionAvail().x;
    const float minW    = u * 28.0f;
    const int   cols    = std::max(1, static_cast<int>((availW + spacing) / (minW + spacing)));
    const float cardW   = (availW - spacing * (cols - 1)) / static_cast<float>(cols);
    const float cardH   = u * 27.0f;

    int removeIdx = -1;
    for (std::size_t i = 0; i < charts_.size(); ++i) {
        if (i % static_cast<std::size_t>(cols) != 0) ImGui::SameLine();
        ImGui::PushID(static_cast<int>(i));
        ImGui::BeginChild("##card", ImVec2(cardW, cardH));
        if (DrawCard(charts_[i], cardW)) removeIdx = static_cast<int>(i);
        ImGui::EndChild();
        ImGui::PopID();
    }
    ImGui::EndChild();

    if (removeIdx >= 0) charts_.erase(charts_.begin() + removeIdx);
}

bool ReportsView::DrawCard(ChartInstance& c, float width) {
    const float u  = ImGui::GetFontSize();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ChartData& d = c.data;

    {   // borda do cartão
        const ImVec2 wp = ImGui::GetWindowPos();
        const ImVec2 ws = ImGui::GetWindowSize();
        dl->AddRect(wp, ImVec2(wp.x + ws.x, wp.y + ws.y), ImGui::GetColorU32(ImGuiCol_Border), 4.0f);
    }

    ImGui::TextUnformatted(ClipText(d.title + "  [" + ChartName(c.spec.chart) + "]", width - u * 1.5f).c_str());
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", d.subtitle.c_str());
    ImGui::PopStyleColor();

    bool remove = false;
    int  scheme = c.spec.scheme;
    if (ColorSchemeCombo("##cor", scheme, u * 14.0f)) c.spec.scheme = scheme;
    ImGui::SameLine();
    if (ImGui::SmallButton(Tr("Remover"))) remove = true;
    ImGui::Spacing();

    if (d.slices.empty()) {
        ImGui::TextDisabled("%s", Tr("Sem dados no período."));
        return remove;
    }

    const ImVec2 p       = ImGui::GetCursorScreenPos();
    const ImVec2 mouse   = ImGui::GetMousePos();
    const float  rowH    = u * 1.35f;
    const ImU32  textCol = ImGui::GetColorU32(ImGuiCol_Text);
    int          hover   = -1;
    float        contentH = 0.0f;

    auto valueText = [&](const Slice& s) {
        return SliceValueText(d, s) + "  (" + PercentText(d.total > 0 ? s.value / d.total : 0.0) + ")";
    };

    if (c.spec.chart == ChartKind::Barras) {
        const float labelW = width * 0.36f;
        const float valueW = u * 8.0f;
        const float barX   = p.x + labelW + 4.0f;
        const float barW   = std::max(u * 3.0f, width - labelW - valueW - u * 1.5f);
        double maxV = 0;
        for (const Slice& s : d.slices) maxV = std::max(maxV, s.value);

        ImGui::InvisibleButton("##hit", ImVec2(width - u, rowH * static_cast<float>(d.slices.size())));
        const bool over = ImGui::IsItemHovered();
        for (std::size_t i = 0; i < d.slices.size(); ++i) {
            const Slice& s = d.slices[i];
            const float  y = p.y + rowH * static_cast<float>(i);
            dl->AddText(ImVec2(p.x, y), textCol, ClipText(s.label, labelW).c_str());
            const float len = maxV > 0 ? static_cast<float>(s.value / maxV) * barW : 0.0f;
            dl->AddRectFilled(ImVec2(barX, y + 2.0f), ImVec2(barX + std::max(len, 2.0f), y + rowH - 3.0f),
                              RgbToU32(SliceRgb(c, i)), 2.0f);
            dl->AddText(ImVec2(barX + len + 6.0f, y), textCol, valueText(s).c_str());
            if (over && mouse.y >= y && mouse.y < y + rowH) hover = static_cast<int>(i);
        }
        contentH = rowH * static_cast<float>(d.slices.size());
    } else {
        const float S = std::min(u * 10.5f, width * 0.42f);
        const ImVec2 center(p.x + S / 2.0f, p.y + S / 2.0f);
        const float  R = S / 2.0f - 2.0f;
        ImGui::InvisibleButton("##hit", ImVec2(S, S));
        const bool over = ImGui::IsItemHovered();

        if (c.spec.chart == ChartKind::Waffle) {
            std::vector<double> values;
            for (const Slice& s : d.slices) values.push_back(s.value);
            const std::vector<int> cells = WaffleCells(values, 100);
            std::vector<int> owner;   // fatia de cada uma das 100 células
            for (std::size_t i = 0; i < cells.size(); ++i) owner.insert(owner.end(), static_cast<std::size_t>(cells[i]), static_cast<int>(i));
            owner.resize(100, -1);

            const float stride = S / 10.0f;
            for (int k = 0; k < 100; ++k) {
                const float x = p.x + (k % 10) * stride;
                const float y = p.y + (k / 10) * stride;
                const ImU32 col = owner[static_cast<std::size_t>(k)] >= 0
                                      ? RgbToU32(SliceRgb(c, static_cast<std::size_t>(owner[static_cast<std::size_t>(k)])))
                                      : ImGui::GetColorU32(ImGuiCol_FrameBg);
                dl->AddRectFilled(ImVec2(x + 1.0f, y + 1.0f), ImVec2(x + stride - 1.0f, y + stride - 1.0f), col, 2.0f);
            }
            if (over) {
                const int cx = static_cast<int>((mouse.x - p.x) / stride);
                const int cy = static_cast<int>((mouse.y - p.y) / stride);
                if (cx >= 0 && cx < 10 && cy >= 0 && cy < 10) hover = owner[static_cast<std::size_t>(cy * 10 + cx)];
            }
        } else {
            const std::vector<SliceArc> arcs = SliceArcs(d.slices);
            if (d.slices.size() == 1) {
                dl->AddCircleFilled(center, R, RgbToU32(SliceRgb(c, 0)), 64);
            } else {
                for (std::size_t i = 0; i < d.slices.size(); ++i) {
                    FillSector(dl, center, R, arcs[i].a0, arcs[i].a1, RgbToU32(SliceRgb(c, i)));
                }
                const ImU32 sep = ImGui::GetColorU32(ImGuiCol_WindowBg);
                for (const SliceArc& a : arcs) {
                    dl->AddLine(center, ImVec2(center.x + R * static_cast<float>(std::cos(a.a0)), center.y + R * static_cast<float>(std::sin(a.a0))), sep, 1.5f);
                }
            }
            const bool donut = c.spec.chart == ChartKind::Rosca;
            if (donut) {
                dl->AddCircleFilled(center, R * 0.55f, ImGui::GetColorU32(ImGuiCol_WindowBg), 48);
                const std::string total = d.byTime ? FormatDuration(static_cast<int>(d.totalMinutes)) : std::to_string(d.totalCount);
                const ImVec2 ts = ImGui::CalcTextSize(total.c_str());
                dl->AddText(ImVec2(center.x - ts.x / 2.0f, center.y - ts.y / 2.0f), textCol, total.c_str());
            }
            if (over) {
                const double dx = mouse.x - center.x, dy = mouse.y - center.y;
                const double dist = std::sqrt(dx * dx + dy * dy);
                if (dist <= R && (!donut || dist >= R * 0.55)) {
                    double a = std::atan2(dy, dx);
                    while (a < -kPi / 2.0) a += 2.0 * kPi;
                    for (std::size_t i = 0; i < arcs.size(); ++i) {
                        if (a >= arcs[i].a0 && a < arcs[i].a1) { hover = static_cast<int>(i); break; }
                    }
                }
            }
        }

        // Legenda à direita
        const float lx      = p.x + S + u;
        const float legendW = std::max(u * 6.0f, width - S - u * 2.5f);
        for (std::size_t i = 0; i < d.slices.size(); ++i) {
            const float y = p.y + rowH * static_cast<float>(i);
            dl->AddRectFilled(ImVec2(lx, y + 3.0f), ImVec2(lx + u * 0.8f, y + 3.0f + u * 0.8f), RgbToU32(SliceRgb(c, i)), 2.0f);
            const std::string value = valueText(d.slices[i]);
            const float vw = ImGui::CalcTextSize(value.c_str()).x;
            dl->AddText(ImVec2(lx + u * 1.2f, y), textCol, ClipText(d.slices[i].label, legendW - u * 1.2f - vw - u * 0.5f).c_str());
            dl->AddText(ImVec2(lx + legendW - vw, y), textCol, value.c_str());
        }
        contentH = std::max(S, rowH * static_cast<float>(d.slices.size()));
    }

    if (hover >= 0 && hover < static_cast<int>(d.slices.size())) {
        const Slice& s = d.slices[static_cast<std::size_t>(hover)];
        ImGui::SetTooltip("%s\n%s", s.label.c_str(), valueText(s).c_str());
    }

    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + contentH + u * 0.5f));
    ImGui::TextUnformatted(TotalText(d).c_str());
    return remove;
}

void ReportsView::LoadSaved() {
    if (!db_.ListCharts(cfg_.pessoaId, saved_)) {
        saved_.clear();
        message_   = Tr("Falha ao consultar: ") + db_.Error();
        messageOk_ = false;
    }
    savedLoaded_  = true;
    savedVersion_ = db_.Version();
}

const SavedChart* ReportsView::FindSaved(int id) const {
    for (const SavedChart& s : saved_) {
        if (s.id == id) return &s;
    }
    return nullptr;
}

bool ReportsView::ComputeSaved(const SavedChart& s, ChartData& out) {
    const bool byTime = s.medida == 0;
    std::vector<Slice> slices;
    std::string        group;

    if (s.agrupar == 0) {
        group = Tr("Séries comparadas");
        for (const DatasetSeries& se : s.series) {
            std::vector<ReportItem> items;
            if (!db_.AggregateFiltered(se.filtro, 0, items)) {
                message_   = Tr("Falha ao consultar: ") + db_.Error();
                messageOk_ = false;
                return false;
            }
            if (items.empty()) continue;
            Slice sl;
            sl.label   = se.rotulo;
            sl.minutes = items[0].minutes;
            sl.count   = items[0].count;
            slices.push_back(sl);
        }
    } else if (!s.series.empty()) {
        const int groupBy = s.agrupar == 1 ? 1 : 2;
        std::vector<ReportItem> items;
        if (!db_.AggregateFiltered(s.series[0].filtro, groupBy, items)) {
            message_   = Tr("Falha ao consultar: ") + db_.Error();
            messageOk_ = false;
            return false;
        }
        for (const ReportItem& it : items) {
            Slice sl;
            if (groupBy == 1) {
                sl.label = TaskCode(it.taskId) + (it.titulo.empty() ? std::string() : "  " + it.titulo);
            } else {
                sl.label = it.solicitante.empty() ? std::string(Tr("(sem solicitante)")) : it.solicitante;
            }
            sl.minutes = it.minutes;
            sl.count   = it.count;
            slices.push_back(sl);
        }
        group = groupBy == 1 ? Tr("Agrupado por tarefa") : Tr("Agrupado por solicitante");
    }

    out = BuildSavedChartData(s.nome, group + "   |   " + (byTime ? Tr("Medido em tempo") : Tr("Medido em quantidade")),
                              byTime, slices);
    return true;
}

void ReportsView::AddSaved(int id) {
    const SavedChart* s = FindSaved(id);
    if (!s) return;
    if (charts_.size() >= kMaxCharts) {
        message_   = Tr("Limite de ") + std::to_string(kMaxCharts) +
                     Tr(" gráficos. Remova alguns ou use Limpar gráficos.");
        messageOk_ = false;
        return;
    }
    ChartInstance ci;
    ci.spec.chart  = static_cast<ChartKind>(s->modelo);
    ci.spec.scheme = scheme_;
    ci.savedId     = id;
    if (!ComputeSaved(*s, ci.data)) return;
    charts_.push_back(ci);
    message_   = Tr("Gráfico adicionado aos gráficos.");
    messageOk_ = true;
}

void ReportsView::DrawSaved() {
    const float u = ImGui::GetFontSize();
    ImGui::SeparatorText(Tr("Gráficos salvos"));
    if (saved_.empty()) {
        ImGui::TextDisabled("%s", Tr("Nenhum gráfico salvo. Monte um na aba Horas."));
        return;
    }
    if (ImGui::BeginTable("##salvos", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn(Tr("Nome"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn(Tr("Modelo"), ImGuiTableColumnFlags_WidthFixed, u * 8.0f);
        ImGui::TableSetupColumn(Tr("Séries"), ImGuiTableColumnFlags_WidthFixed, u * 5.0f);
        ImGui::TableSetupColumn("##acoes", ImGuiTableColumnFlags_WidthFixed, u * 22.0f);
        ImGui::TableHeadersRow();

        int addId = 0;
        int delId = 0;
        for (const SavedChart& s : saved_) {
            ImGui::PushID(s.id);
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(s.nome.c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(ChartName(static_cast<ChartKind>(s.modelo)));
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%d", static_cast<int>(s.series.size()));
            ImGui::TableSetColumnIndex(3);
            if (ImGui::SmallButton(Tr("Adicionar aos gráficos"))) addId = s.id;
            ImGui::SameLine();
            if (ImGui::SmallButton(Tr("Excluir"))) delId = s.id;
            ImGui::PopID();
        }
        ImGui::EndTable();

        if (addId > 0) AddSaved(addId);
        if (delId > 0) {
            if (db_.DeleteChart(delId)) {
                message_   = Tr("Gráfico salvo excluído.");
                messageOk_ = true;
            } else {
                message_   = Tr("Falha ao excluir o gráfico: ") + db_.Error();
                messageOk_ = false;
            }
            LoadSaved();
        }
    }
}
