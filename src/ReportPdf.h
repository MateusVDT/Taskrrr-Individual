#pragma once
#include <string>
#include <vector>

#include "Reports.h"

// Monta o PDF com todos os gráficos (2 por página A4). 'headerLine' aparece no topo.
std::string BuildReportPdf(const std::vector<ChartInstance>& charts, const std::string& headerLine);
