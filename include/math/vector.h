#ifndef VECTOR_H
#define VECTOR_H

#include <cmath>
#include <iostream>
#include <stdexcept> // Required for std::out_of_range
#include "utils.h"   // For random_double(). utils.h should not include vector.h.

// Forward declaration for the friend ostream operator
class Vec3;
std::ostream& operator<<(std::ostream& out, const Vec3& v);

class Vec3 {
public:
    double e[3];

    // Constructors
    Vec3() : e{0, 0, 0} {}
    Vec3(double e0, double e1, double e2) : e{e0, e1, e2} {}

    // Component access (read-only)
    double x() const { return e[0]; }
    double y() const { return e[1]; }
    double z() const { return e[2]; }

    // Member functions
    double length() const {
        return std::sqrt(length_squared());
    }

    double length_squared() const {
        return e[0]*e[0] + e[1]*e[1] + e[2]*e[2];
    }

    void normalize() {
        double len = length();
        if (len > 0) { // Avoid division by zero
            e[0] /= len;
            e[1] /= len;
            e[2] /= len;
        }
    }

    Vec3 normalized() const {
        Vec3 result = *this;
        result.normalize();
        return result;
    }

    // Unary negation
    Vec3 operator-() const {
        return Vec3(-e[0], -e[1], -e[2]);
    }

    // Subscript operator (non-const)
    double& operator[](int i) {
        if (i < 0 || i > 2) throw std::out_of_range("Vec3 index out of range");
        return e[i];
    }

    // Subscript operator (const)
    double operator[](int i) const {
        if (i < 0 || i > 2) throw std::out_of_range("Vec3 index out of range");
        return e[i];
    }

    // Binary operators (element-wise with another Vec3)
    Vec3& operator+=(const Vec3& v) {
        e[0] += v.e[0];
        e[1] += v.e[1];
        e[2] += v.e[2];
        return *this;
    }

    Vec3& operator-=(const Vec3& v) {
        e[0] -= v.e[0];
        e[1] -= v.e[1];
        e[2] -= v.e[2];
        return *this;
    }

    Vec3& operator*=(const Vec3& v) {
        e[0] *= v.e[0];
        e[1] *= v.e[1];
        e[2] *= v.e[2];
        return *this;
    }

    Vec3& operator/=(const Vec3& v) {
        // Consider handling division by zero if necessary, e.g., by throwing an exception
        // or ensuring v's components are not zero. For simplicity, direct division is shown here.
        e[0] /= v.e[0];
        e[1] /= v.e[1];
        e[2] /= v.e[2];
        return *this;
    }

    // Scalar operators
    Vec3& operator*=(const double t) {
        e[0] *= t;
        e[1] *= t;
        e[2] *= t;
        return *this;
    }

    Vec3& operator/=(const double t) {
        return *this *= (1/t);
    }

    // Static utility functions
    static Vec3 random() { // Uses random_double from utils.h
        return Vec3(random_double(), random_double(), random_double());
    }

    static Vec3 random(double min, double max) { // Uses random_double(min,max) from utils.h
        return Vec3(random_double(min, max), random_double(min, max), random_double(min, max));
    }

    bool near_zero() const {
        // Return true if the vector is close to zero in all dimensions.
        // Using std::fabs for floating point comparison.
        const auto s = 1e-8;
        return (std::fabs(e[0]) < s) && (std::fabs(e[1]) < s) && (std::fabs(e[2]) < s);
    }
};

// Type aliases for Vec3
using Point3 = Vec3; // 3D point
using Color = Vec3;  // RGB color

// Vec3 utility functions (free functions)

inline std::ostream& operator<<(std::ostream& out, const Vec3& v) {
    return out << v.e[0] << ' ' << v.e[1] << ' ' << v.e[2];
}

inline Vec3 operator+(const Vec3& u, const Vec3& v) {
    return Vec3(u.e[0] + v.e[0], u.e[1] + v.e[1], u.e[2] + v.e[2]);
}

inline Vec3 operator-(const Vec3& u, const Vec3& v) {
    return Vec3(u.e[0] - v.e[0], u.e[1] - v.e[1], u.e[2] - v.e[2]);
}

inline Vec3 operator*(const Vec3& u, const Vec3& v) {
    return Vec3(u.e[0] * v.e[0], u.e[1] * v.e[1], u.e[2] * v.e[2]);
}

inline Vec3 operator*(double t, const Vec3& v) {
    return Vec3(t*v.e[0], t*v.e[1], t*v.e[2]);
}

inline Vec3 operator*(const Vec3& v, double t) {
    return t * v; // Reuse the above operator
}

inline Vec3 operator/(const Vec3& v, double t) {
    return (1/t) * v;
}

// Element-wise division by another Vec3
inline Vec3 operator/(const Vec3& u, const Vec3& v) {
    // Consider handling division by zero if necessary
    return Vec3(u.e[0] / v.e[0], u.e[1] / v.e[1], u.e[2] / v.e[2]);
}


inline double dot(const Vec3& u, const Vec3& v) {
    return u.e[0] * v.e[0]
         + u.e[1] * v.e[1]
         + u.e[2] * v.e[2];
}

inline Vec3 cross(const Vec3& u, const Vec3& v) {
    return Vec3(u.e[1] * v.e[2] - u.e[2] * v.e[1],
                u.e[2] * v.e[0] - u.e[0] * v.e[2],
                u.e[0] * v.e[1] - u.e[1] * v.e[0]);
}

inline Vec3 unit_vector(Vec3 v) {
    return v / v.length();
}

#endif // VECTOR_H
