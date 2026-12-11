#include "TrayStatus.h"
#include "Lang.h"

#include "Validation.h"

TrayStatus ComputeTrayStatus(const std::vector<TimerRow>& timers, int pessoa) {
    TrayStatus s;
    for (const TimerRow& t : timers) {
        if (t.pessoa != pessoa) continue;
        s.running = true;
        s.label   = std::string(Tr(t.tipo.c_str())) + " " + TaskCode(t.tarefa);
        if (!ParseDateTimeLocal(t.iniciadoEm, s.start)) s.start = std::time(nullptr);
        break;
    }
    return s;
}

std::string TrayTooltipText(const TrayStatus& status, std::time_t now) {
    if (!status.running) return Tr("Taskrrr Individual");
    long long secs = static_cast<long long>(now) - static_cast<long long>(status.start);
    if (secs < 0) secs = 0;
    long long minutes = secs / 60;
    if (minutes > 1000000000LL) minutes = 1000000000LL;
    return Tr("Taskrrr Individual - ") + status.label + " - " +
           FormatDuration(static_cast<int>(minutes)) + Tr(" contando");
}
