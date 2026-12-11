#include "ReportPdf.h"
#include "Lang.h"

#include <algorithm>
#include <cmath>

#include "ColorSchemes.h"
#include "PdfWriter.h"
#include "Validation.h"

namespace {

constexpr double kPi      = 3.14159265358979323846;
constexpr double kMargin  = 36.0;
constexpr double kCardH   = 330.0;
constexpr double kCardGap = 10.0;
constexpr double kTop     = 84.0;
constexpr unsigned kGrey  = 0x666666;
constexpr unsigned kLine  = 0xCCCCCC;

std::string FormatDurationOrCount(const ChartData& d) {
    return d.byTime ? FormatDuration(static_cast<int>(d.totalMinutes)) : std::to_string(d.totalCount);
}

unsigned SliceColor(const ChartInstance& c, std::size_t i) {
    return c.data.slices[i].others ? kOthersColor : SchemeColor(c.spec.scheme, static_cast<int>(i));
}

std::vector<PdfWriter::Pt> Circle(double cx, double cy, double r) {
    std::vector<PdfWriter::Pt> pts;
    for (int i = 0; i < 90; ++i) {
        const double a = 2.0 * kPi * i / 90.0;
        pts.push_back(PdfWriter::Pt(cx + r * std::cos(a), cy + r * std::sin(a)));
    }
    return pts;
}

void DrawPie(PdfWriter& pdf, const ChartInstance& c, double cx, double cy, double r, bool donut) {
    const ChartData& d = c.data;
    if (d.slices.size() == 1) {
        pdf.FillPolygon(Circle(cx, cy, r), SliceColor(c, 0), 0xFFFFFF, 0.8);
    } else {
        const std::vector<SliceArc> arcs = SliceArcs(d.slices);
        for (std::size_t i = 0; i < d.slices.size(); ++i) {
            std::vector<PdfWriter::Pt> pts;
            pts.push_back(PdfWriter::Pt(cx, cy));
            const double sweep = arcs[i].a1 - arcs[i].a0;
            const int steps = std::max(2, static_cast<int>(std::ceil(sweep / (kPi / 90.0))));   // ~2 graus
            for (int k = 0; k <= steps; ++k) {
                const double a = arcs[i].a0 + sweep * k / steps;
                pts.push_back(PdfWriter::Pt(cx + r * std::cos(a), cy + r * std::sin(a)));
            }
            pdf.FillPolygon(pts, SliceColor(c, i), 0xFFFFFF, 0.8);
        }
    }
    if (donut) {
        pdf.FillPolygon(Circle(cx, cy, r * 0.55), 0xFFFFFF);
        pdf.TextCentered(cx, cy + 4, 11, FormatDurationOrCount(d), 0x333333, true);
    }
}

void DrawWaffle(PdfWriter& pdf, const ChartInstance& c, double x, double y) {
    const ChartData& d = c.data;
    std::vector<double> values;
    for (const Slice& s : d.slices) values.push_back(s.value);
    const std::vector<int> cells = WaffleCells(values, 100);

    const double cell = 19.0, gap = 2.0;
    std::size_t slice = 0;
    int left = cells.empty() ? 0 : cells[0];
    for (int i = 0; i < 100; ++i) {
        while (slice < cells.size() && left == 0) { ++slice; left = slice < cells.size() ? cells[slice] : 0; }
        const unsigned color = slice < cells.size() ? SliceColor(c, slice) : 0xEEEEEE;
        if (slice < cells.size()) --left;
        const double cx = x + (i % 10) * (cell + gap);
        const double cy = y + (i / 10) * (cell + gap);
        pdf.FillRect(cx, cy, cell, cell, color);
    }
    pdf.Text(x, y + 10 * (cell + gap) + 8, 7.5, Tr("Cada quadrado = 1% do total"), kGrey);
}

void DrawLegend(PdfWriter& pdf, const ChartInstance& c, double x, double y, double width) {
    const ChartData& d = c.data;
    for (std::size_t i = 0; i < d.slices.size(); ++i) {
        const Slice& s = d.slices[i];
        const double ry = y + i * 17.0;
        pdf.FillRect(x, ry - 8, 9, 9, SliceColor(c, i));
        const std::string value = SliceValueText(d, s) + "  (" + PercentText(d.total > 0 ? s.value / d.total : 0) + ")";
        const double valueW = pdf.TextWidth(value, 8.5);
        pdf.Text(x + 14, ry, 8.5, pdf.FitText(s.label, 8.5, width - 14 - valueW - 8), 0x222222);
        pdf.TextRight(x + width, ry, 8.5, value, 0x222222);
    }
}

void DrawBars(PdfWriter& pdf, const ChartInstance& c, double x, double y, double width) {
    const ChartData& d = c.data;
    double maxV = 0;
    for (const Slice& s : d.slices) maxV = std::max(maxV, s.value);
    const double labelW = 190.0, valueW = 100.0;
    const double barX   = x + labelW + 6.0;
    const double barW   = width - labelW - valueW - 12.0;
    for (std::size_t i = 0; i < d.slices.size(); ++i) {
        const Slice& s = d.slices[i];
        const double ry = y + i * 18.0;
        pdf.Text(x, ry + 8, 8.5, pdf.FitText(s.label, 8.5, labelW), 0x222222);
        const double len = maxV > 0 ? s.value / maxV * barW : 0;
        pdf.FillRect(barX, ry, std::max(len, 1.0), 12, SliceColor(c, i));
        pdf.Text(barX + len + 5, ry + 9, 8.5,
                 SliceValueText(d, s) + "  (" + PercentText(d.total > 0 ? s.value / d.total : 0) + ")", 0x222222);
    }
}

void DrawCard(PdfWriter& pdf, const ChartInstance& c, double top) {
    const double x = kMargin;
    const double w = pdf.Width() - 2 * kMargin;
    const ChartData& d = c.data;

    pdf.StrokeRect(x, top, w, kCardH, kLine, 0.8);
    pdf.Text(x + 12, top + 22, 12, pdf.FitText(d.title, 12, w - 24, true), 0x111111, true);
    pdf.Text(x + 12, top + 36, 8, pdf.FitText(d.subtitle, 8, w - 24), kGrey);
    pdf.Line(x + 12, top + 42, x + w - 12, top + 42, kLine, 0.5);

    if (d.slices.empty()) {
        pdf.TextCentered(x + w / 2, top + kCardH / 2, 11, Tr("Sem dados no período"), kGrey);
    } else {
        switch (c.spec.chart) {
        case ChartKind::Pizza:
        case ChartKind::Rosca:
            DrawPie(pdf, c, x + 12 + 108, top + 54 + 108, 104, c.spec.chart == ChartKind::Rosca);
            DrawLegend(pdf, c, x + 250, top + 66, w - 250 - 12);
            break;
        case ChartKind::Waffle:
            DrawWaffle(pdf, c, x + 12, top + 56);
            DrawLegend(pdf, c, x + 250, top + 66, w - 250 - 12);
            break;
        case ChartKind::Barras:
            DrawBars(pdf, c, x + 12, top + 58, w - 24);
            break;
        }
    }
    pdf.Text(x + 12, top + kCardH - 12, 9, d.slices.empty() ? std::string() : TotalText(d), 0x333333, true);
}

} // namespace

std::string BuildReportPdf(const std::vector<ChartInstance>& charts, const std::string& headerLine) {
    PdfWriter pdf;
    const int perPage = 2;
    const int pages   = std::max(1, static_cast<int>((charts.size() + perPage - 1) / perPage));

    for (int p = 0; p < pages; ++p) {
        pdf.NewPage();
        pdf.Text(kMargin, 52, 16, Tr("Relatório de horas"), 0x111111, true);
        pdf.Text(kMargin, 68, 9, pdf.FitText(headerLine, 9, pdf.Width() - 2 * kMargin), kGrey);
        pdf.Line(kMargin, 74, pdf.Width() - kMargin, 74, kLine, 0.8);

        for (int k = 0; k < perPage; ++k) {
            const std::size_t idx = static_cast<std::size_t>(p * perPage + k);
            if (idx >= charts.size()) break;
            DrawCard(pdf, charts[idx], kTop + k * (kCardH + kCardGap));
        }
        pdf.TextCentered(pdf.Width() / 2, pdf.Height() - 22, 8,
                         Tr("Página ") + std::to_string(p + 1) + Tr(" de ") + std::to_string(pages), kGrey);
    }
    return pdf.Finish();
}
