#include "ui.hpp"
#include "imgui.h"
#include <string>

void RenderFishingAssistUI(FishingAssist& assist, bool* p_open) {
    Config& cfg = assist.config();

    ImGui::SetNextWindowSize(ImVec2(360, 460), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("FishingAssist", p_open, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }

    ImGui::TextColored(cfg.enabled ? ImVec4(0.30f, 1.00f, 0.40f, 1.00f)
                                   : ImVec4(1.00f, 0.40f, 0.40f, 1.00f),
                       cfg.enabled ? "ON" : "OFF");
    ImGui::SameLine();
    ImGui::TextDisabled("(Toggle: Insert)");
    ImGui::Separator();

    if (!assist.alertText().empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "%s", assist.alertText().c_str());
        ImGui::Separator();
    }

    ImGui::Checkbox("Enabled", &cfg.enabled);
    ImGui::SliderFloat("FOV", &cfg.fov, 0.0f, 180.0f, "%.1f deg");
    ImGui::SliderFloat("Range", &cfg.range, 4.0f, 64.0f, "%.1f m");
    ImGui::SliderInt("Predict ticks", &cfg.predictTicks, 0, 6);
    ImGui::SliderFloat("Expand XZ", &cfg.expandXZ, 0.0f, 3.0f, "%.2f");
    ImGui::SliderFloat("Expand Y", &cfg.expandY, 0.0f, 3.0f, "%.2f");

    ImGui::Separator();
    ImGui::Checkbox("Only players", &cfg.onlyPlayers);
    ImGui::Checkbox("Ignore team", &cfg.ignoreTeam);
    ImGui::Checkbox("LOS check", &cfg.losCheck);
    ImGui::Checkbox("Alert players", &cfg.alertPlayers);
    ImGui::SliderFloat("Alert range", &cfg.alertRange, 8.0f, 128.0f, "%.1f m");

    ImGui::Separator();
    static const char* modes[] = { "hitbox", "aim", "both" };
    int current = 2;
    if (cfg.mode == "hitbox") current = 0;
    else if (cfg.mode == "aim") current = 1;

    if (ImGui::Combo("Mode", &current, modes, IM_ARRAYSIZE(modes))) {
        cfg.mode = modes[current];
    }

    ImGui::Separator();
    if (ImGui::Button("Salvar", ImVec2(100, 0))) {
        assist.handleCommand(".fa fov " + std::to_string(cfg.fov));
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset", ImVec2(100, 0))) {
        cfg.fov = 60.0f;
        cfg.range = 32.0f;
        cfg.alertRange = 64.0f;
        cfg.predictTicks = 2;
        cfg.expandXZ = 0.8f;
        cfg.expandY = 1.0f;
        cfg.onlyPlayers = true;
        cfg.ignoreTeam = true;
        cfg.losCheck = false;
        cfg.alertPlayers = true;
        cfg.mode = "both";
    }
    ImGui::SameLine();
    if (ImGui::Button("Reload .ini", ImVec2(100, 0))) {
        assist.reloadConfig("FishingAssist.ini");
    }

    ImGui::End();
}
