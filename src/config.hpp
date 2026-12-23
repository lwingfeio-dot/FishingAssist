#pragma once
#include <string>

struct Config {
    bool enabled = true;
    int toggleKey = 0x2D; // Insert abre/fecha a UI

    bool onlyPlayers = true;
    bool ignoreTeam = true;
    bool losCheck = false;
    bool alertPlayers = true;

    float expandXZ = 0.8f;
    float expandY = 1.0f;

    float fov = 60.0f;
    float range = 32.0f;
    float alertRange = 64.0f;
    int predictTicks = 2;

    std::string mode = "both";
};

bool loadConfig(const std::string& path, Config& out);
void saveConfig(const std::string& path, const Config& cfg);
