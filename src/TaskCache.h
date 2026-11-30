#pragma once
#include <string>
#include <vector>

#include "Database.h"

// Cache das tarefas, recarregado automaticamente quando o banco muda.
// As referências devolvidas valem até a próxima chamada que possa recarregar
// após uma escrita; não as guarde entre quadros.
class TaskCache {
public:
    explicit TaskCache(Database& db) : db_(db) {}

    const std::vector<TaskRow>& All();    // todas, por prioridade (0 primeiro) e ID
    const std::vector<TaskRow>& Open();   // sem Concluídas/Canceladas, mesma ordem
    // Tarefas abertas mais 'currentTask' (mesmo concluída), na ordem de prioridade.
    std::vector<TaskRow> SelectableWith(int currentTask);
    const TaskRow* Find(int id);           // nullptr se não existir
    const std::string& Error() const { return error_; }

private:
    void Sync();

    Database&            db_;
    bool                 loaded_  = false;
    unsigned             version_ = 0;
    std::vector<TaskRow> all_;
    std::vector<TaskRow> open_;
    std::string          error_;
};
