#pragma once
#include "config.hpp"
#include "math.hpp"
#include <vector>
#include <string>

struct PlayerData {
    void* actor = nullptr;
    Vec3 pos;
    Vec3 velocity;
    Vec3 eyePos;
    bool isPlayer = false;
    bool isTeam = false;
    bool alive = true;
    float hp = 20.0f;
};

class IGameBridge {
public:
    virtual ~IGameBridge() = default;

    virtual void* getLocalPlayer() = 0;
    virtual Vec3 getLocalPlayerPos() = 0;
    virtual Vec3 getLocalPlayerEyePos() = 0;
    virtual Vec3 getViewDir() = 0;
    virtual bool isUsingFishingRod() = 0;
    virtual std::vector<PlayerData> getPlayers() = 0;
    virtual bool hasLineOfSight(const Vec3& from, const Vec3& to) = 0;
    virtual void setSilentRotation(float yaw, float pitch) = 0;

    virtual bool isFishingHookCollidingWithPlayer(void* hook, void* player) = 0;
    virtual void forceFishingHookHit(void* hook, void* player) = 0;
};

class FishingAssist {
public:
    explicit FishingAssist(IGameBridge* bridge);

    void onTick();
    void onRender();
    void onKey(int vk);
    void reloadConfig(const std::string& path);

    bool handleCommand(const std::string& raw);

    Config& config() { return cfg_; }
    const std::string& alertText() const { return alertText_; }

private:
    IGameBridge* bridge_ = nullptr;
    Config cfg_;
    std::string alertText_;

    PlayerData findBestTarget(const std::vector<PlayerData>& players);
    bool shouldExpandFor(const PlayerData& p) const;

    void save() { saveConfig("FishingAssist.ini", cfg_); }
    bool applyOption(const std::string& key, const std::string& val);
};
