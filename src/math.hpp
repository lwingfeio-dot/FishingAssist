#pragma once
#include <cmath>

struct Vec3 {
    float x = 0, y = 0, z = 0;

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }

    float length() const { return std::sqrt(x * x + y * y + z * z); }
};

inline float distance3D(const Vec3& a, const Vec3& b) {
    return (a - b).length();
}

inline Vec3 normalize(const Vec3& v) {
    float len = v.length();
    if (len < 1e-6f) return {0, 0, 0};
    return {v.x / len, v.y / len, v.z / len};
}

inline float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline float angleBetweenDeg(const Vec3& a, const Vec3& b) {
    float d = dot(normalize(a), normalize(b));
    d = d > 1.0f ? 1.0f : (d < -1.0f ? -1.0f : d);
    return std::acos(d) * (180.0f / 3.14159265f);
}

inline void calcYawPitch(const Vec3& origin, const Vec3& target, float& yaw, float& pitch) {
    Vec3 d = target - origin;
    yaw = std::atan2(d.z, d.x) * (180.0f / 3.14159265f) - 90.0f;
    pitch = -std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)) * (180.0f / 3.14159265f);
}
