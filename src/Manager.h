#pragma once
#include "HoursView.h"
#include "ReportsView.h"
#include "ReviewView.h"
#include "SettingsView.h"
#include "TasksView.h"

class Database;
class TaskCache;
struct AppConfig;

// Conteúdo da janela "Gerenciador": abas Horas e Tarefas.
class Manager {
public:
    Manager(Database& db, TaskCache& tasks, AppConfig& cfg);
    void Draw();

private:
    HoursView hours_;
    TasksView tasksView_;
    ReviewView reviewView_;
    ReportsView reportsView_;
    SettingsView settingsView_;
};
