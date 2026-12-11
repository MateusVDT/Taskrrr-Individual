#pragma once
#include <cstdio>
#include <string>
#include <vector>

struct sqlite3;

inline constexpr int kTipoCount = 2;
inline constexpr const char* kTipos[kTipoCount] = { "Trabalho", "Interrupção" };

// Status de trabalho. "Concluída" e "Cancelada" agora são prioridades (8 e 9).
inline constexpr int kStatusCount = 2;
inline constexpr const char* kStatus[kStatusCount] = { "Pendente", "Em andamento" };

// Prioridades: índice menor = mais prioritária. 8 e 9 encerram a tarefa.
inline constexpr int kPrioridadeCount     = 10;
inline constexpr int kPrioridadeNormal    = 3;
inline constexpr int kPrioridadeConcluida = 8;
inline constexpr const char* kPrioridades[kPrioridadeCount] = {
    "0 - Imediata", "1 - Urgente",    "2 - Alta",       "3 - Normal",    "4 - Baixa",
    "5 - Baixíssima", "6 - Rotina",   "7 - Postergada", "8 - Concluída", "9 - Cancelada"
};

// Motivos oferecidos ao interromper um apontamento em andamento.
inline constexpr int kMotivoCount = 6;
inline constexpr const char* kMotivos[kMotivoCount] = {
    "Reunião", "Solicitação de outro time", "Ligação / mensagem", "Problema urgente", "Pausa",
    "Outro"
};

inline int IndexOfLabel(const char* const* items, int count, const std::string& value) {
    for (int i = 0; i < count; ++i) {
        if (value == items[i]) return i;
    }
    return -1;
}

// Índice da prioridade; valores desconhecidos contam como "Normal".
inline int PriorityIndex(const std::string& prioridade) {
    const int i = IndexOfLabel(kPrioridades, kPrioridadeCount, prioridade);
    return i < 0 ? kPrioridadeNormal : i;
}

// Concluída ou Cancelada.
inline bool IsClosed(const std::string& prioridade) {
    return PriorityIndex(prioridade) >= kPrioridadeConcluida;
}

// O ID da tarefa no banco é interno; na tela aparece o código legível "#A" + 5 dígitos
// hexadecimais (ex.: ID 1 -> "#A00001", ID 255 -> "#A000FF").
inline std::string TaskCode(int id) {
    char buf[24];
    std::snprintf(buf, sizeof buf, "#A%05X", static_cast<unsigned>(id));
    return buf;
}

struct TaskRow {
    int         id = 0;
    std::string titulo;
    std::string status;
    std::string prioridade;
};

inline bool TaskLess(const TaskRow& a, const TaskRow& b) {
    const int pa = PriorityIndex(a.prioridade);
    const int pb = PriorityIndex(b.prioridade);
    return pa != pb ? pa < pb : a.id < b.id;
}

struct HoraEntry {
    int         pessoa = 0;
    int         tarefa = 0;
    std::string tipo;
    std::string solicitante;
    std::string data;        // AAAA-MM-DD
    std::string inicio;      // HH:MM
    std::string fim;         // HH:MM
    std::string observacao;
};

struct HoraRow {
    int         indice = 0;
    HoraEntry   e;
    std::string tarefaTitulo;   // vazio se a tarefa não está cadastrada
};

struct TimerRow {
    int         id = 0;
    int         pessoa = 0;
    int         tarefa = 0;
    std::string tipo;
    std::string solicitante;
    std::string observacao;
    std::string iniciadoEm;   // AAAA-MM-DD HH:MM:SS (hora local)
};

// Relatórios: agrega as horas de uma pessoa por tarefa ou por solicitante.
enum class GroupBy { Tarefa, Solicitante };

struct ReportQuery {
    int         pessoa  = 0;
    std::string de;                   // AAAA-MM-DD (inclusive)
    std::string ate;                  // AAAA-MM-DD (inclusive)
    int         tipo    = -1;         // -1 = todos, senão índice de kTipos
    int         tarefa  = 0;          // > 0 = só essa tarefa
    GroupBy     groupBy = GroupBy::Tarefa;
};

struct ReportItem {
    int         taskId = 0;           // quando agrupado por tarefa
    std::string titulo;               // título da tarefa ("" se não cadastrada)
    std::string solicitante;          // quando agrupado por solicitante
    long long   minutes = 0;
    int         count   = 0;          // quantidade de inputs
};

struct HoraFilter {
    int         pessoa = 0;     // 0 = todas
    int         tarefa = 0;     // 0 = todas
    int         tipo   = -1;    // -1 = todos, senão índice de kTipos
    std::string solicitante;    // contém
    std::string dataDe;         // AAAA-MM-DD (inclusive) ou vazio
    std::string dataAte;        // AAAA-MM-DD (inclusive) ou vazio
    std::string texto;          // contém, na observação
};

// Uma série de um gráfico salvo: um conjunto de filtros da aba Horas.
// filtro.pessoa é preenchido na hora da consulta.
struct DatasetSeries {
    std::string rotulo;
    HoraFilter  filtro;
};

// Gráfico salvo (aba Relatórios). modelo = índice de ChartKind; medida 0 = tempo, 1 = quantidade;
// agrupar 0 = uma fatia por série, 1 = por tarefa, 2 = por solicitante (usa a primeira série).
struct SavedChart {
    int                        id      = 0;
    int                        pessoa  = 0;
    std::string                nome;
    int                        modelo  = 0;
    int                        medida  = 0;
    int                        agrupar = 0;
    std::vector<DatasetSeries> series;
};

class Database {
public:
    Database() = default;
    ~Database();
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    bool Open(const std::string& utf8Path);
    void Close();
    bool IsOpen() const { return db_ != nullptr; }
    const std::string& Error() const { return error_; }

    // Incrementa a cada escrita bem-sucedida; usado para invalidar caches.
    unsigned Version() const { return version_; }

    bool Insert(const HoraEntry& entry, long long& newId);
    bool UpdateHour(int indice, const HoraEntry& entry);
    bool DeleteHour(int indice);
    bool QueryHours(const HoraFilter& filter, std::vector<HoraRow>& out);

    // Cronômetros em andamento (persistem no banco até serem encerrados).
    bool StartTimer(const TimerRow& timer, int& newId);
    bool ListTimers(std::vector<TimerRow>& out);
    bool UpdateTimerNote(int id, const std::string& note);
    // Cria o registro em "horas" (fim informado) e remove o cronômetro, em uma transação.
    bool StopTimer(int id, const std::string& fim, const std::string& note, long long& newIndice);
    bool DiscardTimer(int id);
    // Encerra o cronômetro 'id' (gravando o registro só se 'record') e inicia 'next',
    // tudo em uma transação (usado para interromper e retomar).
    bool SwitchTimer(int id, bool record, const std::string& fim, const std::string& note,
                     const TimerRow& next, int& newTimerId, long long& newIndice);
    // Solicitante do último registro de Trabalho da pessoa nessa tarefa.
    bool LastWorkRequester(int pessoa, int tarefa, std::string& out);

    // Folgas: dias que a pessoa marcou como sem expediente (feriado, férias...).
    // Não alteram Version(): só a aba de revisão as usa.
    bool ListDaysOff(int pessoa, const std::string& de, const std::string& ate,
                     std::vector<std::string>& out);
    bool SetDayOff(int pessoa, const std::string& data, bool off);

    bool ReportAggregate(const ReportQuery& query, std::vector<ReportItem>& out);

    // Agregação das horas com os filtros da aba Horas. groupBy: 0 = total, 1 = tarefa, 2 = solicitante.
    bool AggregateFiltered(const HoraFilter& filter, int groupBy, std::vector<ReportItem>& out);
    // Solicitantes já usados pela pessoa (mais usados primeiro). Cacheado até a próxima escrita.
    const std::vector<std::string>& Solicitantes(int pessoa);
    bool ListSolicitantes(int pessoa, std::vector<std::string>& out);
    // Gráficos salvos. SaveChart grava cabeçalho e séries numa transação e preenche chart.id.
    bool SaveChart(SavedChart& chart);
    bool ListCharts(int pessoa, std::vector<SavedChart>& out);
    bool DeleteChart(int id);

    bool InsertTask(const TaskRow& task, int& newId);
    bool UpdateTask(const TaskRow& task);
    bool ListTasks(std::vector<TaskRow>& out);

private:
    bool Exec(const char* sql);
    bool StartInTx(const TimerRow& timer, int& newId);
    bool StopInTx(int id, bool record, const std::string& fim, const std::string& note,
                  long long& newIndice);
    bool EndTx(bool ok);   // COMMIT se ok; senão ROLLBACK preservando a mensagem de erro
    bool LoadSeries(int chartId, int pessoa, std::vector<DatasetSeries>& out);

    sqlite3*    db_      = nullptr;
    std::string error_;
    unsigned    version_ = 0;

    std::vector<std::string> solCache_;
    int                      solCachePessoa_  = 0;
    unsigned                 solCacheVersion_ = 0;
    bool                     solCacheOk_      = false;
};
