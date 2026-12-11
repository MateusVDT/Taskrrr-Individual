#include "Reports.h"
#include "Lang.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Validation.h"

namespace {

constexpr double kPi = 3.14159265358979323846;

std::string TipoText(const ChartSpec& s) {
    if (s.report == ReportKind::Interrupcoes) return Tr("Interrupções");
    if (s.tipo < 0 || s.tipo >= kTipoCount) return Tr("Todos os tipos");
    return Tr(kTipos[s.tipo]);
}

} // namespace

const char* ReportName(ReportKind r) {
    switch (r) {
    case ReportKind::Atividades:   return Tr("Atividades realizadas");
    case ReportKind::Interrupcoes: return Tr("Interrupções por tarefa");
    case ReportKind::Solicitantes: return Tr("Solicitantes que ocuparam as horas");
    }
    return "";
}

const char* ChartName(ChartKind c) {
    switch (c) {
    case ChartKind::Pizza:  return Tr("Pizza");
    case ChartKind::Rosca:  return Tr("Rosca");
    case ChartKind::Waffle: return Tr("Waffle");
    case ChartKind::Barras: return Tr("Barras");
    }
    return "";
}

bool ResolveByTime(const ChartSpec& spec) {
    if (spec.metric == Metric::Tempo) return true;
    if (spec.metric == Metric::Quantidade) return false;
    return spec.report != ReportKind::Interrupcoes;
}

ReportQuery MakeQuery(const ChartSpec& spec, int pessoa) {
    ReportQuery q;
    q.pessoa = pessoa;
    q.de     = spec.de;
    q.ate    = spec.ate;
    switch (spec.report) {
    case ReportKind::Atividades:
        q.groupBy = GroupBy::Tarefa;
        q.tipo    = spec.tipo;
        break;
    case ReportKind::Interrupcoes:
        q.tipo = 1;   // Interrupção
        if (spec.tarefa > 0) {
            q.groupBy = GroupBy::Solicitante;
            q.tarefa  = spec.tarefa;
        } else {
            q.groupBy = GroupBy::Tarefa;
        }
        break;
    case ReportKind::Solicitantes:
        q.groupBy = GroupBy::Solicitante;
        q.tipo    = spec.tipo;
        break;
    }
    return q;
}

ChartData BuildChartData(const ChartSpec& spec, const std::vector<ReportItem>& items,
                         const std::string& taskLabel, int maxSlices) {
    ChartData d;
    d.byTime    = ResolveByTime(spec);
    d.countUnit = spec.report == ReportKind::Interrupcoes ? Tr("interrupções") : Tr("inputs");

    const ReportQuery q = MakeQuery(spec, 0);
    std::vector<Slice> all;
    for (const ReportItem& it : items) {
        Slice s;
        if (q.groupBy == GroupBy::Tarefa) {
            s.label = TaskCode(it.taskId) + "  " + (it.titulo.empty() ? std::string(Tr("(sem cadastro)")) : it.titulo);
        } else {
            s.label = it.solicitante.empty() ? std::string(Tr("(sem solicitante)")) : it.solicitante;
        }
        s.minutes = it.minutes;
        s.count   = it.count;
        s.value   = d.byTime ? static_cast<double>(it.minutes) / 60.0 : static_cast<double>(it.count);
        if (s.value > 0) all.push_back(s);
    }

    std::sort(all.begin(), all.end(), [](const Slice& a, const Slice& b) {
        if (a.value != b.value) return a.value > b.value;
        return a.label < b.label;
    });

    if (maxSlices < 2) maxSlices = 2;
    if (static_cast<int>(all.size()) > maxSlices) {
        Slice others;
        others.others = true;
        const std::size_t keep = static_cast<std::size_t>(maxSlices - 1);
        for (std::size_t i = keep; i < all.size(); ++i) {
            others.value   += all[i].value;
            others.minutes += all[i].minutes;
            others.count   += all[i].count;
        }
        others.label = Tr("Outros (") + std::to_string(all.size() - keep) + ")";
        all.resize(keep);
        all.push_back(others);
    }
    d.slices = all;

    for (const Slice& s : d.slices) {
        d.total        += s.value;
        d.totalMinutes += s.minutes;
        d.totalCount   += s.count;
    }

    switch (spec.report) {
    case ReportKind::Atividades:   d.title = Tr("Atividades realizadas"); break;
    case ReportKind::Solicitantes: d.title = Tr("Solicitantes que ocuparam as horas"); break;
    case ReportKind::Interrupcoes:
        d.title = spec.tarefa > 0 ? Tr("Interrupções na tarefa ") + taskLabel + Tr(" (por solicitante)")
                                  : Tr("Interrupções por tarefa");
        break;
    }
    d.subtitle = Tr("Período: ") + IsoToBR(spec.de) + Tr(" a ") + IsoToBR(spec.ate) + "   |   " + TipoText(spec) +
                 "   |   " + (d.byTime ? Tr("Medido em tempo") : Tr("Medido em quantidade"));
    return d;
}

std::string SliceValueText(const ChartData& d, const Slice& s) {
    return d.byTime ? FormatDuration(static_cast<int>(s.minutes)) : std::to_string(s.count);
}

std::string PercentText(double fraction) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.1f%%", fraction * 100.0);
    std::string s = buf;
    std::replace(s.begin(), s.end(), '.', ',');
    return s;
}

std::string TotalText(const ChartData& d) {
    if (d.byTime) {
        return Tr("Total: ") + FormatDuration(static_cast<int>(d.totalMinutes)) + "   |   " +
               std::to_string(d.totalCount) + " " + d.countUnit;
    }
    return Tr("Total: ") + std::to_string(d.totalCount) + " " + d.countUnit + "   |   " +
           FormatDuration(static_cast<int>(d.totalMinutes));
}

std::vector<int> WaffleCells(const std::vector<double>& values, int cells) {
    std::vector<int> out(values.size(), 0);
    double total = 0;
    for (double v : values) {
        if (v > 0) total += v;
    }
    if (total <= 0 || cells <= 0 || values.empty()) return out;

    std::vector<double> frac(values.size(), 0.0);
    int used = 0;
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (values[i] <= 0) continue;
        const double exact = values[i] / total * cells;
        out[i]  = static_cast<int>(std::floor(exact));
        frac[i] = exact - out[i];
        used   += out[i];
    }

    // Maior resto: distribui as células que sobraram.
    std::vector<std::size_t> order(values.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(),
                     [&](std::size_t a, std::size_t b) { return frac[a] > frac[b]; });
    for (std::size_t k = 0; used < cells && k < order.size(); ++k) {
        if (values[order[k]] <= 0) continue;
        ++out[order[k]];
        ++used;
    }

    // Todo valor positivo aparece com ao menos 1 célula (tira da maior fatia).
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (values[i] > 0 && out[i] == 0) {
            const auto biggest = std::max_element(out.begin(), out.end());
            if (biggest != out.end() && *biggest > 1) {
                --*biggest;
                out[i] = 1;
            }
        }
    }
    return out;
}

std::vector<SliceArc> SliceArcs(const std::vector<Slice>& slices) {
    std::vector<SliceArc> arcs;
    double total = 0;
    for (const Slice& s : slices) total += s.value;
    double a = -kPi / 2.0;
    for (const Slice& s : slices) {
        SliceArc arc;
        arc.a0 = a;
        a += total > 0 ? s.value / total * 2.0 * kPi : 0.0;
        arc.a1 = a;
        arcs.push_back(arc);
    }
    return arcs;
}

ChartData BuildSavedChartData(const std::string& title, const std::string& subtitle, bool byTime,
                              std::vector<Slice> slices, int maxSlices) {
    ChartData d;
    d.title     = title;
    d.subtitle  = subtitle;
    d.countUnit = Tr("inputs");
    d.byTime    = byTime;

    std::vector<Slice> all;
    for (Slice& s : slices) {
        s.value = byTime ? static_cast<double>(s.minutes) / 60.0 : static_cast<double>(s.count);
        if (s.value > 0) all.push_back(s);
    }
    std::sort(all.begin(), all.end(), [](const Slice& a, const Slice& b) {
        if (a.value != b.value) return a.value > b.value;
        return a.label < b.label;
    });

    if (maxSlices < 2) maxSlices = 2;
    if (static_cast<int>(all.size()) > maxSlices) {
        Slice others;
        others.others = true;
        const std::size_t keep = static_cast<std::size_t>(maxSlices - 1);
        for (std::size_t i = keep; i < all.size(); ++i) {
            others.value   += all[i].value;
            others.minutes += all[i].minutes;
            others.count   += all[i].count;
        }
        others.label = Tr("Outros (") + std::to_string(all.size() - keep) + ")";
        all.resize(keep);
        all.push_back(others);
    }
    d.slices = all;
    for (const Slice& s : d.slices) {
        d.total        += s.value;
        d.totalMinutes += s.minutes;
        d.totalCount   += s.count;
    }
    return d;
}
