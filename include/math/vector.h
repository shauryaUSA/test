#ifndef VECTOR_H
#define VECTOR_H

// Self-contained 3D vector type. (The original version included utils.h,
// which in turn included this file; that circular include is removed.)

#include <cmath>
#include <iostream>

class Vec3 {
public:
    double e[3];

    Vec3() : e{0, 0, 0} {}
    Vec3(double e0, double e1, double e2) : e{e0, e1, e2} {}
    explicit Vec3(double s) : e{s, s, s} {}

    double x() const { return e[0]; }
    double y() const { return e[1]; }
    double z() const { return e[2]; }

    double length() const { return std::sqrt(length_squared()); }
    double length_squared() const { return e[0] * e[0] + e[1] * e[1] + e[2] * e[2]; }

    void normalize() {
        double len = length();
        if (len > 0) { e[0] /= len; e[1] /= len; e[2] /= len; }
    }
    Vec3 normalized() const { Vec3 r = *this; r.normalize(); return r; }

    Vec3 operator-() const { return Vec3(-e[0], -e[1], -e[2]); }
    double& operator[](int i) { return e[i]; }
    double operator[](int i) const { return e[i]; }

    Vec3& operator+=(const Vec3& v) { e[0] += v.e[0]; e[1] += v.e[1]; e[2] += v.e[2]; return *this; }
    Vec3& operator-=(const Vec3& v) { e[0] -= v.e[0]; e[1] -= v.e[1]; e[2] -= v.e[2]; return *this; }
    Vec3& operator*=(const Vec3& v) { e[0] *= v.e[0]; e[1] *= v.e[1]; e[2] *= v.e[2]; return *this; }
    Vec3& operator/=(const Vec3& v) { e[0] /= v.e[0]; e[1] /= v.e[1]; e[2] /= v.e[2]; return *this; }
    Vec3& operator*=(double t) { e[0] *= t; e[1] *= t; e[2] *= t; return *this; }
    Vec3& operator/=(double t) { return *this *= (1 / t); }

    bool near_zero() const {
        const double s = 1e-8;
        return std::fabs(e[0]) < s && std::fabs(e[1]) < s && std::fabs(e[2]) < s;
    }
    bool is_finite() const {
        return std::isfinite(e[0]) && std::isfinite(e[1]) && std::isfinite(e[2]);
    }
    double max_component() const { return std::fmax(e[0], std::fmax(e[1], e[2])); }
};

using Point3 = Vec3;
using Color = Vec3;

inline std::ostream& operator<<(std::ostream& out, const Vec3& v) {
    return out << v.e[0] << ' ' << v.e[1] << ' ' << v.e[2];
}
inline Vec3 operator+(const Vec3& u, const Vec3& v) { return Vec3(u.e[0] + v.e[0], u.e[1] + v.e[1], u.e[2] + v.e[2]); }
inline Vec3 operator-(const Vec3& u, const Vec3& v) { return Vec3(u.e[0] - v.e[0], u.e[1] - v.e[1], u.e[2] - v.e[2]); }
inline Vec3 operator*(const Vec3& u, const Vec3& v) { return Vec3(u.e[0] * v.e[0], u.e[1] * v.e[1], u.e[2] * v.e[2]); }
inline Vec3 operator*(double t, const Vec3& v) { return Vec3(t * v.e[0], t * v.e[1], t * v.e[2]); }
inline Vec3 operator*(const Vec3& v, double t) { return t * v; }
inline Vec3 operator/(const Vec3& v, double t) { return (1 / t) * v; }
inline Vec3 operator/(const Vec3& u, const Vec3& v) { return Vec3(u.e[0] / v.e[0], u.e[1] / v.e[1], u.e[2] / v.e[2]); }

inline double dot(const Vec3& u, const Vec3& v) { return u.e[0] * v.e[0] + u.e[1] * v.e[1] + u.e[2] * v.e[2]; }
inline Vec3 cross(const Vec3& u, const Vec3& v) {
    return Vec3(u.e[1] * v.e[2] - u.e[2] * v.e[1],
                u.e[2] * v.e[0] - u.e[0] * v.e[2],
                u.e[0] * v.e[1] - u.e[1] * v.e[0]);
}
inline Vec3 unit_vector(const Vec3& v) { return v / v.length(); }

inline double luminance(const Color& c) { return 0.2126 * c.x() + 0.7152 * c.y() + 0.0722 * c.z(); }

#endif // VECTOR_H
