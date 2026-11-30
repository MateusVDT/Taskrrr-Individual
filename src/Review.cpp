#include "Review.h"
#include "Lang.h"

#include <algorithm>
#include <tuple>

#include "Validation.h"

namespace {

std::string Dur(int minutes) {
    return minutes < 60 ? std::to_string(minutes) + Tr(" min") : FormatDuration(minutes);
}

std::string Range(int a, int b) { return MinutesToHM(a) + "-" + MinutesToHM(b); }

// União de intervalos (funde sobrepostos e encostados).
std::vector<Interval> Merge(std::vector<Interval> v) {
    std::sort(v.begin(), v.end(), [](const Interval& a, const Interval& b) {
        return std::tie(a.start, a.end) < std::tie(b.start, b.end);
    });
    std::vector<Interval> out;
    for (const Interval& i : v) {
        if (!out.empty() && i.start <= out.back().end) {
            out.back().end = std::max(out.back().end, i.end);
        } else {
            out.push_back(i);
        }
    }
    return out;
}

// a menos b (ambos ordenados e sem sobreposição interna).
std::vector<Interval> Subtract(const std::vector<Interval>& a, const std::vector<Interval>& b) {
    std::vector<Interval> out;
    for (const Interval& x : a) {
        int cur = x.start;
        for (const Interval& y : b) {
            if (y.end <= cur) continue;
            if (y.start >= x.end) break;
            if (y.start > cur) out.push_back(Interval{ cur, y.start });
            cur = std::max(cur, y.end);
            if (cur >= x.end) break;
        }
        if (cur < x.end) out.push_back(Interval{ cur, x.end });
    }
    return out;
}

int Sum(const std::vector<Interval>& v) {
    int total = 0;
    for (const Interval& i : v) total += i.end - i.start;
    return total;
}

bool SameEntry(const Entry& a, const Entry& b) {
    return a.start == b.start && a.end == b.end && a.tarefa == b.tarefa && a.tipo == b.tipo;
}

} // namespace

DaySchedule DefaultDaySchedule(bool enabled) {
    DaySchedule d;
    d.enabled = enabled;
    d.intervals.push_back(Interval{ 7 * 60, 11 * 60 + 45 });
    d.intervals.push_back(Interval{ 13 * 60, 17 * 60 });
    return d;
}

WeekSchedule DefaultWeekSchedule() {
    WeekSchedule w;
    for (int i = 0; i < 7; ++i) w.day[i] = DefaultDaySchedule(i < 5);
    return w;
}

void NormalizeIntervals(std::vector<Interval>& v) {
    v.erase(std::remove_if(v.begin(), v.end(),
                           [](const Interval& i) {
                               return i.start < 0 || i.end > 23 * 60 + 59 || i.start >= i.end;
                           }),
            v.end());
    v = Merge(v);
}

std::string FormatDaySchedule(const DaySchedule& d) {
    std::vector<Interval> v = d.intervals;
    NormalizeIntervals(v);
    std::string s = d.enabled ? "1" : "0";
    for (const Interval& i : v) s += "|" + Range(i.start, i.end);
    return s;
}

bool ParseDaySchedule(const std::string& text, DaySchedule& out) {
    std::vector<std::string> parts;
    std::size_t pos = 0;
    while (true) {
        const std::size_t bar = text.find('|', pos);
        parts.push_back(TrimCopy(text.substr(pos, bar == std::string::npos ? bar : bar - pos).c_str()));
        if (bar == std::string::npos) break;
        pos = bar + 1;
    }
    if (parts.empty() || (parts[0] != "0" && parts[0] != "1")) return false;

    DaySchedule d;
    d.enabled = parts[0] == "1";
    for (std::size_t k = 1; k < parts.size(); ++k) {
        const std::string& p = parts[k];
        if (p.empty()) continue;
        const std::size_t dash = p.find('-');
        if (dash == std::string::npos) return false;
        const int a = HMToMinutes(TrimCopy(p.substr(0, dash).c_str()));
        const int b = HMToMinutes(TrimCopy(p.substr(dash + 1).c_str()));
        if (a < 0 || b < 0 || a >= b) return false;
        d.intervals.push_back(Interval{ a, b });
    }
    NormalizeIntervals(d.intervals);
    out = d;
    return true;
}

std::string IntervalsText(const std::vector<Interval>& v) {
    std::string s;
    for (const Interval& i : v) {
        if (!s.empty()) s += ", ";
        s += Range(i.start, i.end);
    }
    return s;
}

int WeekdayIndex(int year, int month, int day) {
    static const int t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    if (month < 3) --year;
    const int sundayZero = (year + year / 4 - year / 100 + year / 400 + t[month - 1] + day) % 7;
    return (sundayZero + 6) % 7;
}

int DaysInMonth(int year, int month) {
    static const int d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return d[month - 1] + ((month == 2 && leap) ? 1 : 0);
}

DayReview AnalyzeDay(const DaySchedule& schedule, std::vector<Entry> entries, int gapMinutes,
                     int capMinute) {
    DayReview r;

    std::vector<Interval> sch;
    if (schedule.enabled) {
        sch = schedule.intervals;
        NormalizeIntervals(sch);
    }
    r.scheduledMinutes = Sum(sch);

    entries.erase(std::remove_if(entries.begin(), entries.end(),
                                 [](const Entry& e) { return e.end <= e.start; }),
                  entries.end());
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        return std::tie(a.start, a.end, a.tarefa, a.tipo) < std::tie(b.start, b.end, b.tarefa, b.tipo);
    });

    // Duplicados exatos (mesma tarefa, tipo, início e fim).
    std::vector<Entry> uniq;
    for (std::size_t i = 0; i < entries.size();) {
        std::size_t j = i + 1;
        while (j < entries.size() && SameEntry(entries[j], entries[i])) ++j;
        if (j - i > 1) {
            Warning w;
            w.kind    = WarnKind::Duplicate;
            w.start   = entries[i].start;
            w.end     = entries[i].end;
            w.minutes = w.end - w.start;
            w.text    = Tr("Input duplicado (") + std::to_string(j - i) + Tr("x): ") + Range(w.start, w.end);
            r.warnings.push_back(w);
        }
        uniq.push_back(entries[i]);
        i = j;
    }

    // Sobreposições entre inputs distintos.
    int maxEnd = -1;
    for (const Entry& e : uniq) {
        if (maxEnd > e.start) {
            Warning w;
            w.kind    = WarnKind::Overlap;
            w.start   = e.start;
            w.end     = std::min(e.end, maxEnd);
            w.minutes = w.end - w.start;
            w.text    = Tr("Inputs sobrepostos: ") + Range(w.start, w.end) + " (" + Dur(w.minutes) + ")";
            r.warnings.push_back(w);
        }
        maxEnd = std::max(maxEnd, e.end);
    }

    // Tempo coberto por inputs.
    std::vector<Interval> cover;
    for (const Entry& e : uniq) cover.push_back(Interval{ e.start, e.end });
    cover = Merge(cover);
    r.workedMinutes = Sum(cover);

    // Horas extras: inputs fora do horário definido (ou em dia sem expediente).
    const std::vector<Interval> outside = Subtract(cover, sch);
    r.overtimeMinutes = Sum(outside);
    if (r.overtimeMinutes > gapMinutes) {
        Warning w;
        w.kind    = WarnKind::Overtime;
        w.start   = outside.front().start;
        w.end     = outside.back().end;
        w.minutes = r.overtimeMinutes;
        std::string list;
        for (std::size_t i = 0; i < outside.size() && i < 3; ++i) {
            if (!list.empty()) list += ", ";
            list += Range(outside[i].start, outside[i].end);
        }
        if (outside.size() > 3) list += ", ...";
        w.text = Tr("Hora extra: ") + Dur(w.minutes) + " (" + list + ")";
        if (sch.empty()) w.text += Tr(" - dia sem expediente");
        r.warnings.push_back(w);
    }

    // Horário definido já cobrável (hoje só até o minuto atual; dias futuros nada).
    std::vector<Interval> due;
    for (Interval i : sch) {
        if (capMinute >= 0 && i.end > capMinute) i.end = capMinute;
        if (i.end > i.start) due.push_back(i);
    }
    r.dueMinutes = Sum(due);

    // Horário definido sem inputs.
    if (!sch.empty()) {
        if (cover.empty()) {
            const int total = Sum(due);
            if (total > gapMinutes) {
                Warning w;
                w.kind    = WarnKind::NoInputs;
                w.start   = due.front().start;
                w.end     = due.back().end;
                w.minutes = total;
                w.text    = Tr("Sem inputs no dia (horário definido: ") + IntervalsText(due) + ")";
                r.warnings.push_back(w);
            }
        } else {
            for (const Interval& s : Subtract(due, cover)) {
                const int len = s.end - s.start;
                if (len <= gapMinutes) continue;
                Warning w;
                w.start   = s.start;
                w.end     = s.end;
                w.minutes = len;
                const bool edge = s.end <= cover.front().start || s.start >= cover.back().end;
                if (edge) {
                    w.kind = WarnKind::MissingSchedule;
                    w.text = Tr("Sem inputs no horário definido: ") + Range(s.start, s.end) + " (" +
                             Dur(len) + ")";
                } else {
                    w.kind = WarnKind::Gap;
                    w.text = Tr("Espaço sem inputs: ") + Range(s.start, s.end) + " (" + Dur(len) + ")";
                }
                r.warnings.push_back(w);
            }
        }
    }

    std::stable_sort(r.warnings.begin(), r.warnings.end(),
                     [](const Warning& a, const Warning& b) { return a.start < b.start; });
    return r;
}

std::vector<int> AssignLanes(const std::vector<Interval>& items, int& laneCount) {
    std::vector<int> lane(items.size(), 0);
    std::vector<std::size_t> order(items.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return items[a].start < items[b].start;
    });

    std::vector<int> laneEnd;   // fim do último item de cada raia
    for (std::size_t idx : order) {
        std::size_t k = 0;
        while (k < laneEnd.size() && laneEnd[k] > items[idx].start) ++k;
        if (k == laneEnd.size()) laneEnd.push_back(0);
        laneEnd[k] = items[idx].end;
        lane[idx]  = static_cast<int>(k);
    }
    laneCount = static_cast<int>(laneEnd.size());
    return lane;
}
