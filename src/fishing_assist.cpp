#include "fishing_assist.hpp"
#include <algorithm>
#include <sstream>

FishingAssist::FishingAssist(IGameBridge* bridge) : bridge_(bridge) {
    loadConfig("FishingAssist.ini", cfg_);
}

void FishingAssist::reloadConfig(const std::string& path) {
    loadConfig(path, cfg_);
}

void FishingAssist::onKey(int vk) {
    if (vk == cfg_.toggleKey) {
        cfg_.enabled = !cfg_.enabled;
        save();
    }
}

bool FishingAssist::shouldExpandFor(const PlayerData& p) const {
    if (!p.alive) return false;
    if (cfg_.onlyPlayers && !p.isPlayer) return false;
    if (cfg_.ignoreTeam && p.isTeam) return false;
    float dist = distance3D(bridge_->getLocalPlayerPos(), p.pos);
    if (dist > cfg_.range) return false;
    return true;
}

PlayerData FishingAssist::findBestTarget(const std::vector<PlayerData>& players) {
    PlayerData best{};
    float bestAngle = cfg_.fov;
    bool found = false;

    Vec3 eye = bridge_->getLocalPlayerEyePos();
    Vec3 viewDir = normalize(bridge_->getViewDir());

    for (const auto& p : players) {
        if (!shouldExpandFor(p)) continue;
        float dist = distance3D(eye, p.pos);
        if (dist > cfg_.range) continue;

        Vec3 predicted = p.pos + p.velocity * static_cast<float>(cfg_.predictTicks);
        Vec3 dir = normalize(predicted - eye);
        float angle = angleBetweenDeg(viewDir, dir);

        if (angle > bestAngle) continue;
        if (cfg_.losCheck && !bridge_->hasLineOfSight(eye, predicted)) continue;

        bestAngle = angle;
        best = p;
        found = true;
    }
    if (!found) return {};
    return best;
}

void FishingAssist::onTick() {
    alertText_.clear();
    if (!bridge_) return;

    auto players = bridge_->getPlayers();
    if (players.empty()) return;

    // Alerta de players proximos
    if (cfg_.alertPlayers) {
        int count = 0;
        float closest = 9999.0f;
        Vec3 lp = bridge_->getLocalPlayerPos();
        for (const auto& p : players) {
            if (!shouldExpandFor(p)) continue;
            float d = distance3D(lp, p.pos);
            if (d <= cfg_.alertRange) {
                count++;
                if (d < closest) closest = d;
            }
        }
        if (count > 0) {
            char buf[128];
            snprintf(buf, sizeof(buf), "Players perto: %d (mais proximo: %.1fm)", count, closest);
            alertText_ = buf;
        }
    }

    if (!cfg_.enabled) return;

    if ((cfg_.mode == "aim" || cfg_.mode == "both") && bridge_->isUsingFishingRod()) {
        PlayerData target = findBestTarget(players);
        if (target.actor) {
            Vec3 predicted = target.pos + target.velocity * static_cast<float>(cfg_.predictTicks);
            float yaw = 0.0f, pitch = 0.0f;
            calcYawPitch(bridge_->getLocalPlayerEyePos(), predicted, yaw, pitch);
            bridge_->setSilentRotation(yaw, pitch);
        }
    }
}

void FishingAssist::onRender() {}

bool FishingAssist::applyOption(const std::string& key, const std::string& val) {
    if (key == "enabled") { cfg_.enabled = (val == "1" || val == "true" || val == "on"); return true; }
    if (key == "toggle") { cfg_.enabled = !cfg_.enabled; return true; }
    if (key == "fov" && !val.empty()) { cfg_.fov = std::stof(val); return true; }
    if (key == "range" && !val.empty()) { cfg_.range = std::stof(val); return true; }
    if (key == "alert_range" && !val.empty()) { cfg_.alertRange = std::stof(val); return true; }
    if ((key == "predict" || key == "predict_ticks") && !val.empty()) { cfg_.predictTicks = std::stoi(val); return true; }
    if (key == "expand_xz" && !val.empty()) { cfg_.expandXZ = std::stof(val); return true; }
    if (key == "expand_y" && !val.empty()) { cfg_.expandY = std::stof(val); return true; }
    if (key == "only_players") { cfg_.onlyPlayers = (val == "1" || val == "true" || val == "on"); return true; }
    if (key == "ignore_team") { cfg_.ignoreTeam = (val == "1" || val == "true" || val == "on"); return true; }
    if ((key == "los" || key == "los_check")) { cfg_.losCheck = (val == "1" || val == "true" || val == "on"); return true; }
    if (key == "alert_players") { cfg_.alertPlayers = (val == "1" || val == "true" || val == "on"); return true; }
    if (key == "mode" && !val.empty()) { cfg_.mode = val; return true; }
    return false;
}

bool FishingAssist::handleCommand(const std::string& raw) {
    std::istringstream iss(raw);
    std::string prefix, key, val;
    iss >> prefix >> key >> val;
    if (prefix != ".fa") return false;
    if (key.empty() || key == "help") return true;
    if (applyOption(key, val)) save();
    return true;
}
