#include "ui.hpp"
#include "imgui.h"
#include <vector>
#include <mutex>

extern std::vector<PlayerData> g_entityCache;
extern std::mutex g_entityMutex;

void RenderFishingAssistUI(FishingAssist& assist, bool* p_open) {
    Config& cfg = assist.config();

    ImGui::SetNextWindowSize(ImVec2(420, 560), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("FishingAssist", p_open, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }

    ImGui::TextColored(cfg.enabled ? ImVec4(0.30f, 1.00f, 0.40f, 1.00f)
                                   : ImVec4(1.00f, 0.40f, 0.40f, 1.00f),
                       cfg.enabled ? "ON" : "OFF");
    ImGui::SameLine();
    ImGui::TextDisabled("(Insert toggles window)");
    ImGui::Separator();

    ImGui::Checkbox("Enabled", &cfg.enabled);
    ImGui::Checkbox("Beep on players", &cfg.alertPlayers);
    ImGui::Checkbox("Only players (filter)", &cfg.onlyPlayers);

    ImGui::Separator();
    ImGui::Text("Gravity cache:");

    std::vector<PlayerData> list;
    {
        std::lock_guard<std::mutex> lk(g_entityMutex);
        list = g_entityCache;
    }

    int playerCount = 0, otherCount = 0;
    for (const auto& p : list) {
        if (p.isPlayer) playerCount++; else otherCount++;
    }
    ImGui::Text("Total: %d  |  Players: %d  |  Other: %d",
                (int)list.size(), playerCount, otherCount);

    if (ImGui::BeginChild("##entlist", ImVec2(0, 320), true)) {
        if (list.empty()) {
            ImGui::TextDisabled("(vazio - Gravity ta carregado?)");
        } else {
            for (size_t i = 0; i < list.size(); i++) {
                const auto& p = list[i];
                if (cfg.onlyPlayers && !p.isPlayer) continue;
                ImVec4 col = p.isPlayer ? ImVec4(0.30f, 1.00f, 0.40f, 1.00f)
                                        : ImVec4(0.60f, 0.60f, 0.60f, 1.00f);
                ImGui::TextColored(col, "%s  X:%.1f  Y:%.1f  Z:%.1f",
                    p.isPlayer ? "PLAYER" : "other ",
                    p.pos.x, p.pos.y, p.pos.z);
            }
        }
    }
    ImGui::EndChild();

    ImGui::End();
}
