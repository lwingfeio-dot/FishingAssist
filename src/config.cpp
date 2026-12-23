#include "config.hpp"
#include <fstream>
#include <string>

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    size_t b = s.find_last_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    return s.substr(a, b - a + 1);
}

bool loadConfig(const std::string& path, Config& out) {
    std::ifstream f(path);
    if (!f.is_open()) return false;

    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        auto pos = line.find('=');
        if (pos == std::string::npos) continue;

        std::string key = trim(line.substr(0, pos));
        std::string val = trim(line.substr(pos + 1));

        if (key == "enabled") out.enabled = (val == "1" || val == "true");
        else if (key == "toggle_key") out.toggleKey = std::stoi(val, nullptr, 0);
        else if (key == "only_players") out.onlyPlayers = (val == "1" || val == "true");
        else if (key == "ignore_team") out.ignoreTeam = (val == "1" || val == "true");
        else if (key == "los_check") out.losCheck = (val == "1" || val == "true");
        else if (key == "alert_players") out.alertPlayers = (val == "1" || val == "true");
        else if (key == "expand_xz") out.expandXZ = std::stof(val);
        else if (key == "expand_y") out.expandY = std::stof(val);
        else if (key == "fov") out.fov = std::stof(val);
        else if (key == "range") out.range = std::stof(val);
        else if (key == "alert_range") out.alertRange = std::stof(val);
        else if (key == "predict_ticks") out.predictTicks = std::stoi(val);
        else if (key == "mode") out.mode = val;
    }
    return true;
}

void saveConfig(const std::string& path, const Config& cfg) {
    std::ofstream f(path);
    if (!f.is_open()) return;
    f << "enabled=" << (cfg.enabled ? 1 : 0) << "\n";
    f << "toggle_key=" << cfg.toggleKey << "\n";
    f << "only_players=" << (cfg.onlyPlayers ? 1 : 0) << "\n";
    f << "ignore_team=" << (cfg.ignoreTeam ? 1 : 0) << "\n";
    f << "los_check=" << (cfg.losCheck ? 1 : 0) << "\n";
    f << "alert_players=" << (cfg.alertPlayers ? 1 : 0) << "\n";
    f << "expand_xz=" << cfg.expandXZ << "\n";
    f << "expand_y=" << cfg.expandY << "\n";
    f << "fov=" << cfg.fov << "\n";
    f << "range=" << cfg.range << "\n";
    f << "alert_range=" << cfg.alertRange << "\n";
    f << "predict_ticks=" << cfg.predictTicks << "\n";
    f << "mode=" << cfg.mode << "\n";
}
