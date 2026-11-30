#include "Manager.h"
#include "Lang.h"

#include "imgui.h"

#include "Config.h"

Manager::Manager(Database& db, TaskCache& tasks, AppConfig& cfg)
    : hours_(db, tasks, cfg.pessoaId), tasksView_(db, tasks, cfg.hideClosedDefault), reviewView_(db, tasks, cfg), reportsView_(db, tasks, cfg), settingsView_(cfg) {}

void Manager::Draw() {
    const ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(io.DisplaySize);

    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                   ImGuiWindowFlags_NoSavedSettings;
    if (!ImGui::Begin("##gerenciador", nullptr, flags)) {
        ImGui::End();
        return;
    }

    if (ImGui::BeginTabBar("##abas")) {
        if (ImGui::BeginTabItem(Tr("Horas"))) {
            hours_.Draw();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(Tr("Tarefas"))) {
            tasksView_.Draw();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(Tr("Revisão"))) {
            reviewView_.Draw();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(Tr("Relatórios"))) {
            reportsView_.Draw();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(Tr("Configurações"))) {
            settingsView_.Draw();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::End();
}
