#include "Database.h"

#include "Lang.h"

#include <utility>

#include "sqlite3.h"

namespace {

struct Stmt {
    sqlite3_stmt* s = nullptr;
    ~Stmt() { if (s) sqlite3_finalize(s); }
};

struct Param {
    bool        isInt = false;
    int         i     = 0;
    std::string s;
};

int BindText(sqlite3_stmt* st, int idx, const std::string& v) {
    return sqlite3_bind_text(st, idx, v.c_str(), static_cast<int>(v.size()), SQLITE_TRANSIENT);
}

int BindEntry(sqlite3_stmt* st, const HoraEntry& e) {
    int rc = sqlite3_bind_int(st, 1, e.pessoa);
    if (rc == SQLITE_OK) rc = sqlite3_bind_int(st, 2, e.tarefa);
    if (rc == SQLITE_OK) rc = BindText(st, 3, e.tipo);
    if (rc == SQLITE_OK) rc = BindText(st, 4, e.solicitante);
    if (rc == SQLITE_OK) rc = BindText(st, 5, e.data);
    if (rc == SQLITE_OK) rc = BindText(st, 6, e.inicio);
    if (rc == SQLITE_OK) rc = BindText(st, 7, e.fim);
    if (rc == SQLITE_OK) rc = BindText(st, 8, e.observacao);
    return rc;
}

std::string ColText(sqlite3_stmt* st, int col) {
    const unsigned char* p = sqlite3_column_text(st, col);
    return p ? std::string(reinterpret_cast<const char*>(p)) : std::string();
}

// "%texto%" com %, _ e \ escapados (usar com ESCAPE '\').
std::string LikePattern(const std::string& s) {
    std::string r = "%";
    for (char c : s) {
        if (c == '%' || c == '_' || c == '\\') r += '\\';
        r += c;
    }
    r += '%';
    return r;
}

std::string BuildSchema() {
    const std::string tipos = std::string("'") + kTipos[0] + "','" + kTipos[1] + "'";

    std::string sql =
        "CREATE TABLE IF NOT EXISTS horas ("
        " indice      INTEGER PRIMARY KEY AUTOINCREMENT,"
        " pessoa      INTEGER NOT NULL CHECK (pessoa > 0),"
        " tarefa      INTEGER NOT NULL CHECK (tarefa > 0),"
        " tipo        TEXT    NOT NULL CHECK (tipo IN (" + tipos + ")),"
        " solicitante TEXT    NOT NULL CHECK (length(solicitante) > 0),"
        " data        TEXT    NOT NULL CHECK (data   GLOB '[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]'),"
        " inicio      TEXT    NOT NULL CHECK (inicio GLOB '[0-2][0-9]:[0-5][0-9]'),"
        " fim         TEXT    NOT NULL CHECK (fim    GLOB '[0-2][0-9]:[0-5][0-9]'),"
        " observacao  TEXT    NOT NULL DEFAULT '',"
        " criado_em   TEXT    NOT NULL DEFAULT (datetime('now','localtime')),"
        " CHECK (fim > inicio)"
        ");"
        "CREATE INDEX IF NOT EXISTS idx_horas_pessoa_data ON horas (pessoa, data);"

        "CREATE TABLE IF NOT EXISTS tarefas ("
        " id         INTEGER PRIMARY KEY AUTOINCREMENT,"
        " titulo     TEXT    NOT NULL CHECK (length(trim(titulo)) > 0),"
        " status     TEXT    NOT NULL CHECK (length(status) > 0),"
        " prioridade TEXT    NOT NULL CHECK (length(prioridade) > 0),"
        " criado_em  TEXT    NOT NULL DEFAULT (datetime('now','localtime'))"
        ");"
        "CREATE INDEX IF NOT EXISTS idx_tarefas_status ON tarefas (status);"

        "CREATE TABLE IF NOT EXISTS cronometros ("
        " id          INTEGER PRIMARY KEY AUTOINCREMENT,"
        " pessoa      INTEGER NOT NULL CHECK (pessoa > 0),"
        " tarefa      INTEGER NOT NULL CHECK (tarefa > 0),"
        " tipo        TEXT    NOT NULL CHECK (tipo IN (" + tipos + ")),"
        " solicitante TEXT    NOT NULL CHECK (length(solicitante) > 0),"
        " observacao  TEXT    NOT NULL DEFAULT '',"
        " iniciado_em TEXT    NOT NULL CHECK (iniciado_em GLOB"
        " '[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9] [0-2][0-9]:[0-5][0-9]:[0-5][0-9]')"
        ");"

        "CREATE TABLE IF NOT EXISTS folgas ("
        " pessoa INTEGER NOT NULL CHECK (pessoa > 0),"
        " data   TEXT    NOT NULL CHECK (data GLOB '[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]'),"
        " PRIMARY KEY (pessoa, data)"
        ");"

        "CREATE TRIGGER IF NOT EXISTS trg_horas_tarefa_ins BEFORE INSERT ON horas "
        "WHEN NOT EXISTS (SELECT 1 FROM tarefas WHERE id = NEW.tarefa) "
        "BEGIN SELECT RAISE(ABORT, 'Tarefa inexistente.'); END;"

        "CREATE TRIGGER IF NOT EXISTS trg_horas_tarefa_upd BEFORE UPDATE OF tarefa ON horas "
        "WHEN NEW.tarefa <> OLD.tarefa AND NOT EXISTS (SELECT 1 FROM tarefas WHERE id = NEW.tarefa) "
        "BEGIN SELECT RAISE(ABORT, 'Tarefa inexistente.'); END;"

        "CREATE TRIGGER IF NOT EXISTS trg_cron_tarefa_ins BEFORE INSERT ON cronometros "
        "WHEN NOT EXISTS (SELECT 1 FROM tarefas WHERE id = NEW.tarefa) "
        "BEGIN SELECT RAISE(ABORT, 'Tarefa inexistente.'); END;"

        "CREATE TRIGGER IF NOT EXISTS trg_cron_unico_ins BEFORE INSERT ON cronometros "
        "WHEN EXISTS (SELECT 1 FROM cronometros WHERE pessoa = NEW.pessoa) "
        "BEGIN SELECT RAISE(ABORT, 'Já existe um cronômetro em andamento para esta pessoa.'); END;";
    return sql;
}

// Minutos de um registro (HH:MM validado pelas restrições da tabela).
const char* const kMinutesExpr =
    "((CAST(substr(h.fim, 1, 2) AS INTEGER) * 60 + CAST(substr(h.fim, 4, 2) AS INTEGER)) -"
    " (CAST(substr(h.inicio, 1, 2) AS INTEGER) * 60 + CAST(substr(h.inicio, 4, 2) AS INTEGER)))";

std::string BuildReportSql(const ReportQuery& q) {
    std::string sql = std::string("SELECT h.tarefa, COALESCE(t.titulo, ''), h.solicitante, SUM(") +
                      kMinutesExpr + "), COUNT(*)"
                      " FROM horas h LEFT JOIN tarefas t ON t.id = h.tarefa"
                      " WHERE h.pessoa = ?1 AND h.data >= ?2 AND h.data <= ?3";
    int n = 3;
    if (q.tipo >= 0 && q.tipo < kTipoCount) sql += " AND h.tipo = ?" + std::to_string(++n);
    if (q.tarefa > 0)                       sql += " AND h.tarefa = ?" + std::to_string(++n);
    sql += q.groupBy == GroupBy::Tarefa ? " GROUP BY h.tarefa;" : " GROUP BY h.solicitante;";
    return sql;
}

// Idempotente: converte prioridades antigas (Baixa/Média/Alta) para a escala 0-9 e tarefas
// com o status antigo "Concluída" para a prioridade "8 - Concluída".
std::string BuildMigrations() {
    std::string sql;
    sql += std::string("UPDATE tarefas SET prioridade = '") + kPrioridades[2] +
           "' WHERE prioridade = 'Alta';";
    sql += std::string("UPDATE tarefas SET prioridade = '") + kPrioridades[3] +
           "' WHERE prioridade = 'Média';";
    sql += std::string("UPDATE tarefas SET prioridade = '") + kPrioridades[4] +
           "' WHERE prioridade = 'Baixa';";
    sql += std::string("UPDATE tarefas SET prioridade = '") + kPrioridades[8] +
           "' WHERE status = 'Concluída' AND prioridade NOT IN ('" + kPrioridades[8] + "','" +
           kPrioridades[9] + "');";
    return sql;
}

} // namespace

Database::~Database() { Close(); }

void Database::Close() {
    if (db_) {
        sqlite3_close_v2(db_);
        db_ = nullptr;
    }
}

bool Database::Exec(const char* sql) {
    char* msg = nullptr;
    const int rc = sqlite3_exec(db_, sql, nullptr, nullptr, &msg);
    if (rc != SQLITE_OK) {
        error_ = Tr(msg ? msg : sqlite3_errstr(rc));
        sqlite3_free(msg);
        return false;
    }
    return true;
}

bool Database::Open(const std::string& utf8Path) {
    Close();
    error_.clear();

    sqlite3* handle = nullptr;
    const int rc = sqlite3_open_v2(
        utf8Path.c_str(), &handle,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr);
    if (rc != SQLITE_OK) {
        error_ = Tr(handle ? sqlite3_errmsg(handle) : sqlite3_errstr(rc));
        if (handle) sqlite3_close_v2(handle);
        return false;
    }

    db_ = handle;
    sqlite3_busy_timeout(db_, 5000);

    if (!Exec("PRAGMA foreign_keys = ON;") || !Exec(BuildSchema().c_str()) ||
        !Exec(BuildMigrations().c_str())) {
        Close();
        return false;
    }
    ++version_;
    return true;
}

bool Database::Insert(const HoraEntry& e, long long& newId) {
    if (!db_) {
        error_ = Tr("Banco de dados não está aberto.");
        return false;
    }

    static const char* const kSql =
        "INSERT INTO horas (pessoa, tarefa, tipo, solicitante, data, inicio, fim, observacao)"
        " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8);";

    Stmt st;
    int rc = sqlite3_prepare_v2(db_, kSql, -1, &st.s, nullptr);
    if (rc == SQLITE_OK) rc = BindEntry(st.s, e);
    if (rc == SQLITE_OK) rc = sqlite3_step(st.s);
    if (rc != SQLITE_OK && rc != SQLITE_DONE) {
        error_ = Tr(sqlite3_errmsg(db_));
        return false;
    }
    if (rc != SQLITE_DONE) {
        error_ = Tr("Falha inesperada ao gravar.");
        return false;
    }

    newId = static_cast<long long>(sqlite3_last_insert_rowid(db_));
    ++version_;
    return true;
}

bool Database::UpdateHour(int indice, const HoraEntry& e) {
    if (!db_) {
        error_ = Tr("Banco de dados não está aberto.");
        return false;
    }

    static const char* const kSql =
        "UPDATE horas SET pessoa = ?1, tarefa = ?2, tipo = ?3, solicitante = ?4,"
        " data = ?5, inicio = ?6, fim = ?7, observacao = ?8 WHERE indice = ?9;";

    Stmt st;
    int rc = sqlite3_prepare_v2(db_, kSql, -1, &st.s, nullptr);
    if (rc == SQLITE_OK) rc = BindEntry(st.s, e);
    if (rc == SQLITE_OK) rc = sqlite3_bind_int(st.s, 9, indice);
    if (rc == SQLITE_OK) rc = sqlite3_step(st.s);
    if (rc != SQLITE_OK && rc != SQLITE_DONE) {
        error_ = Tr(sqlite3_errmsg(db_));
        return false;
    }
    if (rc != SQLITE_DONE || sqlite3_changes(db_) != 1) {
        error_ = Tr("Registro não encontrado.");
        return false;
    }

    ++version_;
    return true;
}

bool Database::QueryHours(const HoraFilter& f, std::vector<HoraRow>& out) {
    out.clear();
    if (!db_) {
        error_ = Tr("Banco de dados não está aberto.");
        return false;
    }

    std::string where;
    std::vector<Param> params;
    auto addCond = [&where](const char* cond) {
        where += where.empty() ? " WHERE " : " AND ";
        where += cond;
    };

    if (f.pessoa > 0) { addCond("h.pessoa = ?"); params.push_back(Param{ true, f.pessoa, std::string() }); }
    if (f.tarefa > 0) { addCond("h.tarefa = ?"); params.push_back(Param{ true, f.tarefa, std::string() }); }
    if (f.tipo >= 0 && f.tipo < kTipoCount) {
        addCond("h.tipo = ?");
        params.push_back(Param{ false, 0, kTipos[f.tipo] });
    }
    if (!f.solicitante.empty()) {
        addCond("h.solicitante LIKE ? ESCAPE '\\'");
        params.push_back(Param{ false, 0, LikePattern(f.solicitante) });
    }
    if (!f.dataDe.empty())  { addCond("h.data >= ?"); params.push_back(Param{ false, 0, f.dataDe }); }
    if (!f.dataAte.empty()) { addCond("h.data <= ?"); params.push_back(Param{ false, 0, f.dataAte }); }
    if (!f.texto.empty()) {
        addCond("h.observacao LIKE ? ESCAPE '\\'");
        params.push_back(Param{ false, 0, LikePattern(f.texto) });
    }

    const std::string sql =
        "SELECT h.indice, h.pessoa, h.tarefa, h.tipo, h.solicitante, h.data, h.inicio, h.fim,"
        " h.observacao, COALESCE(t.titulo, '')"
        " FROM horas h LEFT JOIN tarefas t ON t.id = h.tarefa" +
        where + " ORDER BY h.data DESC, h.inicio DESC, h.indice DESC;";

    Stmt st;
    int rc = sqlite3_prepare_v2(db_, sql.c_str(), -1, &st.s, nullptr);
    for (size_t k = 0; rc == SQLITE_OK && k < params.size(); ++k) {
        const int idx = static_cast<int>(k) + 1;
        rc = params[k].isInt ? sqlite3_bind_int(st.s, idx, params[k].i)
                             : BindText(st.s, idx, params[k].s);
    }
    if (rc != SQLITE_OK) {
        error_ = Tr(sqlite3_errmsg(db_));
        return false;
    }

    while ((rc = sqlite3_step(st.s)) == SQLITE_ROW) {
        HoraRow r;
        r.indice        = sqlite3_column_int(st.s, 0);
        r.e.pessoa      = sqlite3_column_int(st.s, 1);
        r.e.tarefa      = sqlite3_column_int(st.s, 2);
        r.e.tipo        = ColText(st.s, 3);
        r.e.solicitante = ColText(st.s, 4);
        r.e.data        = ColText(st.s, 5);
        r.e.inicio      = ColText(st.s, 6);
        r.e.fim         = ColText(st.s, 7);
        r.e.observacao  = ColText(st.s, 8);
        r.tarefaTitulo  = ColText(st.s, 9);
        out.push_back(std::move(r));
    }
    if (rc != SQLITE_DONE) {
        error_ = Tr(sqlite3_errmsg(db_));
        out.clear();
        return false;
    }
    return true;
}

bool Database::InsertTask(const TaskRow& t, int& newId) {
    if (!db_) {
        error_ = Tr("Banco de dados não está aberto.");
        return false;
    }

    static const char* const kSql =
        "INSERT INTO tarefas (titulo, status, prioridade) VALUES (?1, ?2, ?3);";

    Stmt st;
    int rc = sqlite3_prepare_v2(db_, kSql, -1, &st.s, nullptr);
    if (rc == SQLITE_OK) rc = BindText(st.s, 1, t.titulo);
    if (rc == SQLITE_OK) rc = BindText(st.s, 2, t.status);
    if (rc == SQLITE_OK) rc = BindText(st.s, 3, t.prioridade);
    if (rc == SQLITE_OK) rc = sqlite3_step(st.s);
    if (rc != SQLITE_OK && rc != SQLITE_DONE) {
        error_ = Tr(sqlite3_errmsg(db_));
        return false;
    }
    if (rc != SQLITE_DONE) {
        error_ = Tr("Falha inesperada ao gravar.");
        return false;
    }

    newId = static_cast<int>(sqlite3_last_insert_rowid(db_));
    ++version_;
    return true;
}

bool Database::UpdateTask(const TaskRow& t) {
    if (!db_) {
        error_ = Tr("Banco de dados não está aberto.");
        return false;
    }

    static const char* const kSql =
        "UPDATE tarefas SET titulo = ?1, status = ?2, prioridade = ?3 WHERE id = ?4;";

    Stmt st;
    int rc = sqlite3_prepare_v2(db_, kSql, -1, &st.s, nullptr);
    if (rc == SQLITE_OK) rc = BindText(st.s, 1, t.titulo);
    if (rc == SQLITE_OK) rc = BindText(st.s, 2, t.status);
    if (rc == SQLITE_OK) rc = BindText(st.s, 3, t.prioridade);
    if (rc == SQLITE_OK) rc = sqlite3_bind_int(st.s, 4, t.id);
    if (rc == SQLITE_OK) rc = sqlite3_step(st.s);
    if (rc != SQLITE_OK && rc != SQLITE_DONE) {
        error_ = Tr(sqlite3_errmsg(db_));
        return false;
    }
    if (rc != SQLITE_DONE || sqlite3_changes(db_) != 1) {
        error_ = Tr("Tarefa não encontrada.");
        return false;
    }

    ++version_;
    return true;
}

bool Database::ListTasks(std::vector<TaskRow>& out) {
    out.clear();
    if (!db_) {
        error_ = Tr("Banco de dados não está aberto.");
        return false;
    }

    Stmt st;
    int rc = sqlite3_prepare_v2(
        db_, "SELECT id, titulo, status, prioridade FROM tarefas ORDER BY id;", -1, &st.s, nullptr);
    if (rc != SQLITE_OK) {
        error_ = Tr(sqlite3_errmsg(db_));
        return false;
    }

    while ((rc = sqlite3_step(st.s)) == SQLITE_ROW) {
        TaskRow t;
        t.id         = sqlite3_column_int(st.s, 0);
        t.titulo     = ColText(st.s, 1);
        t.status     = ColText(st.s, 2);
        t.prioridade = ColText(st.s, 3);
        out.push_back(std::move(t));
    }
    if (rc != SQLITE_DONE) {
        error_ = Tr(sqlite3_errmsg(db_));
        out.clear();
        return false;
    }
    return true;
}

bool Database::StartInTx(const TimerRow& t, int& newId) {
    static const char* const kSql =
        "INSERT INTO cronometros (pessoa, tarefa, tipo, solicitante, observacao, iniciado_em)"
        " VALUES (?1, ?2, ?3, ?4, ?5, ?6);";

    Stmt st;
    int rc = sqlite3_prepare_v2(db_, kSql, -1, &st.s, nullptr);
    if (rc == SQLITE_OK) rc = sqlite3_bind_int(st.s, 1, t.pessoa);
    if (rc == SQLITE_OK) rc = sqlite3_bind_int(st.s, 2, t.tarefa);
    if (rc == SQLITE_OK) rc = BindText(st.s, 3, t.tipo);
    if (rc == SQLITE_OK) rc = BindText(st.s, 4, t.solicitante);
    if (rc == SQLITE_OK) rc = BindText(st.s, 5, t.observacao);
    if (rc == SQLITE_OK) rc = BindText(st.s, 6, t.iniciadoEm);
    if (rc == SQLITE_OK) rc = sqlite3_step(st.s);
    if (rc != SQLITE_DONE) {
        error_ = Tr(sqlite3_errmsg(db_));
        return false;
    }
    newId = static_cast<int>(sqlite3_last_insert_rowid(db_));
    return true;
}

bool Database::StopInTx(int id, bool record, const std::string& fim, const std::string& note,
                        long long& newIndice) {
    if (record) {
        static const char* const kInsert =
            "INSERT INTO horas (pessoa, tarefa, tipo, solicitante, data, inicio, fim, observacao)"
            " SELECT pessoa, tarefa, tipo, solicitante, substr(iniciado_em, 1, 10),"
            " substr(iniciado_em, 12, 5), ?1, ?2 FROM cronometros WHERE id = ?3;";

        Stmt st;
        int rc = sqlite3_prepare_v2(db_, kInsert, -1, &st.s, nullptr);
        if (rc == SQLITE_OK) rc = BindText(st.s, 1, fim);
        if (rc == SQLITE_OK) rc = BindText(st.s, 2, note);
        if (rc == SQLITE_OK) rc = sqlite3_bind_int(st.s, 3, id);
        if (rc == SQLITE_OK) rc = sqlite3_step(st.s);
        if (rc != SQLITE_DONE) {
            error_ = Tr(sqlite3_errmsg(db_));
            return false;
        }
        if (sqlite3_changes(db_) != 1) {
            error_ = Tr("Cronômetro não encontrado.");
            return false;
        }
        newIndice = static_cast<long long>(sqlite3_last_insert_rowid(db_));
    }

    Stmt del;
    int rc = sqlite3_prepare_v2(db_, "DELETE FROM cronometros WHERE id = ?1;", -1, &del.s, nullptr);
    if (rc == SQLITE_OK) rc = sqlite3_bind_int(del.s, 1, id);
    if (rc == SQLITE_OK) rc = sqlite3_step(del.s);
    if (rc != SQLITE_DONE) {
        error_ = Tr(sqlite3_errmsg(db_));
        return false;
    }
    if (sqlite3_changes(db_) != 1) {
        error_ = Tr("Cronômetro não encontrado.");
        return false;
    }
    return true;
}

bool Database::EndTx(bool ok) {
    if (ok && Exec("COMMIT;")) {
        ++version_;
        return true;
    }
    const std::string keep = error_;
    sqlite3_exec(db_, "ROLLBACK;", nullptr, nullptr, nullptr);
    error_ = keep;
    return false;
}

bool Database::StartTimer(const TimerRow& t, int& newId) {
    if (!db_) {
        error_ = Tr("Banco de dados não está aberto.");
        return false;
    }
    if (!StartInTx(t, newId)) return false;
    ++version_;
    return true;
}

bool Database::ListTimers(std::vector<TimerRow>& out) {
    out.clear();
    if (!db_) {
        error_ = Tr("Banco de dados não está aberto.");
        return false;
    }

    Stmt st;
    int rc = sqlite3_prepare_v2(
        db_,
        "SELECT id, pessoa, tarefa, tipo, solicitante, observacao, iniciado_em"
        " FROM cronometros ORDER BY iniciado_em, id;",
        -1, &st.s, nullptr);
    if (rc != SQLITE_OK) {
        error_ = Tr(sqlite3_errmsg(db_));
        return false;
    }

    while ((rc = sqlite3_step(st.s)) == SQLITE_ROW) {
        TimerRow t;
        t.id          = sqlite3_column_int(st.s, 0);
        t.pessoa      = sqlite3_column_int(st.s, 1);
        t.tarefa      = sqlite3_column_int(st.s, 2);
        t.tipo        = ColText(st.s, 3);
        t.solicitante = ColText(st.s, 4);
        t.observacao  = ColText(st.s, 5);
        t.iniciadoEm  = ColText(st.s, 6);
        out.push_back(std::move(t));
    }
    if (rc != SQLITE_DONE) {
        error_ = Tr(sqlite3_errmsg(db_));
        out.clear();
        return false;
    }
    return true;
}

bool Database::UpdateTimerNote(int id, const std::string& note) {
    if (!db_) {
        error_ = Tr("Banco de dados não está aberto.");
        return false;
    }

    Stmt st;
    int rc = sqlite3_prepare_v2(db_, "UPDATE cronometros SET observacao = ?1 WHERE id = ?2;", -1,
                                &st.s, nullptr);
    if (rc == SQLITE_OK) rc = BindText(st.s, 1, note);
    if (rc == SQLITE_OK) rc = sqlite3_bind_int(st.s, 2, id);
    if (rc == SQLITE_OK) rc = sqlite3_step(st.s);
    if (rc != SQLITE_DONE) {
        error_ = Tr(sqlite3_errmsg(db_));
        return false;
    }
    if (sqlite3_changes(db_) != 1) {
        error_ = Tr("Cronômetro não encontrado.");
        return false;
    }
    ++version_;
    return true;
}

bool Database::DiscardTimer(int id) {
    if (!db_) {
        error_ = Tr("Banco de dados não está aberto.");
        return false;
    }
    if (!Exec("BEGIN IMMEDIATE;")) return false;
    long long unused = 0;
    return EndTx(StopInTx(id, false, std::string(), std::string(), unused));
}

bool Database::StopTimer(int id, const std::string& fim, const std::string& note,
                         long long& newIndice) {
    if (!db_) {
        error_ = Tr("Banco de dados não está aberto.");
        return false;
    }
    if (!Exec("BEGIN IMMEDIATE;")) return false;
    return EndTx(StopInTx(id, true, fim, note, newIndice));
}

bool Database::SwitchTimer(int id, bool record, const std::string& fim, const std::string& note,
                           const TimerRow& next, int& newTimerId, long long& newIndice) {
    if (!db_) {
        error_ = Tr("Banco de dados não está aberto.");
        return false;
    }
    if (!Exec("BEGIN IMMEDIATE;")) return false;
    return EndTx(StopInTx(id, record, fim, note, newIndice) && StartInTx(next, newTimerId));
}

bool Database::LastWorkRequester(int pessoa, int tarefa, std::string& out) {
    out.clear();
    if (!db_) return false;

    Stmt st;
    int rc = sqlite3_prepare_v2(
        db_,
        "SELECT solicitante FROM horas WHERE pessoa = ?1 AND tarefa = ?2 AND tipo = ?3"
        " ORDER BY indice DESC LIMIT 1;",
        -1, &st.s, nullptr);
    if (rc == SQLITE_OK) rc = sqlite3_bind_int(st.s, 1, pessoa);
    if (rc == SQLITE_OK) rc = sqlite3_bind_int(st.s, 2, tarefa);
    if (rc == SQLITE_OK) rc = BindText(st.s, 3, kTipos[0]);
    if (rc != SQLITE_OK) return false;
    if (sqlite3_step(st.s) != SQLITE_ROW) return false;
    out = ColText(st.s, 0);
    return !out.empty();
}

bool Database::ListDaysOff(int pessoa, const std::string& de, const std::string& ate,
                           std::vector<std::string>& out) {
    out.clear();
    if (!db_) {
        error_ = Tr("Banco de dados não está aberto.");
        return false;
    }

    Stmt st;
    int rc = sqlite3_prepare_v2(
        db_, "SELECT data FROM folgas WHERE pessoa = ?1 AND data >= ?2 AND data <= ?3 ORDER BY data;",
        -1, &st.s, nullptr);
    if (rc == SQLITE_OK) rc = sqlite3_bind_int(st.s, 1, pessoa);
    if (rc == SQLITE_OK) rc = BindText(st.s, 2, de);
    if (rc == SQLITE_OK) rc = BindText(st.s, 3, ate);
    if (rc != SQLITE_OK) {
        error_ = Tr(sqlite3_errmsg(db_));
        return false;
    }

    while ((rc = sqlite3_step(st.s)) == SQLITE_ROW) out.push_back(ColText(st.s, 0));
    if (rc != SQLITE_DONE) {
        error_ = Tr(sqlite3_errmsg(db_));
        out.clear();
        return false;
    }
    return true;
}

bool Database::SetDayOff(int pessoa, const std::string& data, bool off) {
    if (!db_) {
        error_ = Tr("Banco de dados não está aberto.");
        return false;
    }

    Stmt st;
    int rc = sqlite3_prepare_v2(
        db_,
        off ? "INSERT OR IGNORE INTO folgas (pessoa, data) VALUES (?1, ?2);"
            : "DELETE FROM folgas WHERE pessoa = ?1 AND data = ?2;",
        -1, &st.s, nullptr);
    if (rc == SQLITE_OK) rc = sqlite3_bind_int(st.s, 1, pessoa);
    if (rc == SQLITE_OK) rc = BindText(st.s, 2, data);
    if (rc == SQLITE_OK) rc = sqlite3_step(st.s);
    if (rc != SQLITE_DONE) {
        error_ = Tr(sqlite3_errmsg(db_));
        return false;
    }
    return true;
}

bool Database::ReportAggregate(const ReportQuery& q, std::vector<ReportItem>& out) {
    out.clear();
    if (!db_) {
        error_ = Tr("Banco de dados não está aberto.");
        return false;
    }

    const std::string sql = BuildReportSql(q);
    Stmt st;
    int rc = sqlite3_prepare_v2(db_, sql.c_str(), -1, &st.s, nullptr);
    if (rc == SQLITE_OK) rc = sqlite3_bind_int(st.s, 1, q.pessoa);
    if (rc == SQLITE_OK) rc = BindText(st.s, 2, q.de);
    if (rc == SQLITE_OK) rc = BindText(st.s, 3, q.ate);
    int n = 3;
    if (rc == SQLITE_OK && q.tipo >= 0 && q.tipo < kTipoCount) rc = BindText(st.s, ++n, kTipos[q.tipo]);
    if (rc == SQLITE_OK && q.tarefa > 0)                        rc = sqlite3_bind_int(st.s, ++n, q.tarefa);
    if (rc != SQLITE_OK) {
        error_ = Tr(sqlite3_errmsg(db_));
        return false;
    }

    while ((rc = sqlite3_step(st.s)) == SQLITE_ROW) {
        ReportItem it;
        it.taskId      = sqlite3_column_int(st.s, 0);
        it.titulo      = ColText(st.s, 1);
        it.solicitante = ColText(st.s, 2);
        it.minutes     = static_cast<long long>(sqlite3_column_int(st.s, 3));
        it.count       = sqlite3_column_int(st.s, 4);
        out.push_back(std::move(it));
    }
    if (rc != SQLITE_DONE) {
        error_ = Tr(sqlite3_errmsg(db_));
        out.clear();
        return false;
    }
    return true;
}
