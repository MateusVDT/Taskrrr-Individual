#pragma once
#include <string>
#include <vector>

#include "Database.h"
#include "Widgets.h"

// Campos de um lançamento de horas (usados no registro rápido e na edição).
class HourFields {
public:
    void Reset(int pessoa, const std::string& solicitante);   // novo lançamento
    void ClearEntry();                                        // mantém pessoa/solicitante
    void Load(const HoraRow& row);                            // carrega para edição
    void PrepareNext(const std::string& lastFim);             // início = fim anterior
    void SetDateIso(const std::string& iso);                  // AAAA-MM-DD -> campo DD/MM/AAAA
    void SetTimes(int startMinutes, int endMinutes);          // preenche início e fim
    void SetTask(int id) { tarefa_ = id; }

    int  Pessoa() const { return pessoa_; }

    // 'selectable' = tarefas que podem ser escolhidas.
    // timerMode: só Pessoa, Tarefa, Tipo e Solicitante (data/hora/observação são do cronômetro).
    void Draw(const std::vector<TaskRow>& selectable, bool timerMode, Database& db);
    bool Validate(const std::vector<TaskRow>& selectable, HoraEntry& out, std::string& err,
                  bool requireTimes) const;

private:
    int  pessoa_ = 0;
    int  tarefa_ = 0;
    int  tipo_   = 0;
    char solicitante_[64] = {};
    char data_[16]        = {};
    char inicio_[8]       = {};
    char fim_[8]          = {};
    char obs_[1024]       = {};

    TaskPicker picker_;
};
