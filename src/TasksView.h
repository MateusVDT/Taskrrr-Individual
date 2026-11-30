#pragma once
#include <string>

#include "Database.h"

class TaskCache;

// Aba "Tarefas" do Gerenciador: cadastrar, listar e editar tarefas.
class TasksView {
public:
    TasksView(Database& db, TaskCache& tasks, bool hideClosedDefault);
    void Draw();

private:
    void AddTask();
    void DrawEditPopup();
    void SetMessage(bool ok, const std::string& msg);

    Database&  db_;
    TaskCache& tasks_;

    // Nova tarefa
    char titulo_[200]  = {};
    int  status_       = 0;
    int  prioridade_   = 3;   // 3 - Normal

    // Lista
    char busca_[64]    = {};
    bool hideClosed_   = true;   // oculta Concluídas e Canceladas

    std::string message_;
    bool        messageOk_ = false;

    // Edição
    int         editId_          = 0;
    char        editTitulo_[200] = {};
    int         editStatus_      = 0;
    int         editPrioridade_  = 0;
    bool        openEdit_        = false;
    std::string editErr_;
};
