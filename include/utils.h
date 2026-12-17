#ifndef UTILS_H
#define UTILS_H

#include <algorithm>
#include <cmath>
#include <limits>

#include "math/vector.h"

const double infinity = std::numeric_limits<double>::infinity();
const double pi = 3.14159265358979323846;
const double inv_pi = 1.0 / pi;

inline double clamp(double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline double degrees_to_radians(double deg) { return deg * pi / 180.0; }
inline double sqr(double x) { return x * x; }

// Mirror reflection of incident direction v (pointing towards the surface) about normal n.
inline Vec3 reflect(const Vec3& v, const Vec3& n) { return v - 2 * dot(v, n) * n; }

// Snell refraction of unit incident direction uv (pointing towards the surface)
// through unit normal n (on the incident side). etai_over_etat = n1/n2.
// Caller must make sure total internal reflection does not occur.
inline Vec3 refract(const Vec3& uv, const Vec3& n, double etai_over_etat) {
    double cos_theta = std::fmin(dot(-uv, n), 1.0);
    Vec3 r_out_perp = etai_over_etat * (uv + cos_theta * n);
    Vec3 r_out_parallel = -std::sqrt(std::fabs(1.0 - r_out_perp.length_squared())) * n;
    return r_out_perp + r_out_parallel;
}

// Schlick's approximation of Fresnel reflectance for a dielectric interface
// with relative index ref_idx, given the cosine of the angle on the *less dense* side.
inline double reflectance(double cosine, double ref_idx) {
    double r0 = (1.0 - ref_idx) / (1.0 + ref_idx);
    r0 = r0 * r0;
    return r0 + (1.0 - r0) * std::pow(1.0 - clamp(cosine, 0.0, 1.0), 5);
}

// Schlick Fresnel with a (possibly coloured) F0, used by conductors / microfacet models.
inline Color fresnel_schlick(double cos_theta, const Color& F0) {
    double m = std::pow(std::fmax(1.0 - cos_theta, 0.0), 5.0);
    return F0 + (Color(1.0) - F0) * m;
}

inline Vec3 mix_vec3_scalar(const Vec3& a, const Vec3& b, double t) { return a * (1.0 - t) + b * t; }

#endif // UTILS_H
