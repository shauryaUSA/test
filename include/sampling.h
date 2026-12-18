#ifndef SAMPLING_H
#define SAMPLING_H

#include "math/vector.h"
#include "rng.h"
#include "utils.h"

// Orthonormal basis around a unit vector w (Duff et al. 2017, branchless).
struct ONB {
    Vec3 u, v, w;
    explicit ONB(const Vec3& n) {
        w = n;
        double sign = std::copysign(1.0, n.z());
        double a = -1.0 / (sign + n.z());
        double b = n.x() * n.y() * a;
        u = Vec3(1.0 + sign * n.x() * n.x() * a, sign * b, -sign * n.x());
        v = Vec3(b, sign + n.y() * n.y() * a, -n.y());
    }
    Vec3 to_world(const Vec3& a) const { return a.x() * u + a.y() * v + a.z() * w; }
    Vec3 to_local(const Vec3& a) const { return Vec3(dot(a, u), dot(a, v), dot(a, w)); }
};

// Cosine-weighted hemisphere direction around +z; pdf = z / pi.
inline Vec3 sample_cosine_hemisphere(Rng& rng) {
    double r1 = rng.uniform(), r2 = rng.uniform();
    double phi = 2 * pi * r1;
    double r = std::sqrt(r2);
    return Vec3(r * std::cos(phi), r * std::sin(phi), std::sqrt(std::fmax(0.0, 1.0 - r2)));
}

// Uniform direction on the unit sphere; pdf = 1 / (4 pi).
inline Vec3 sample_uniform_sphere(Rng& rng) {
    double z = 1.0 - 2.0 * rng.uniform();
    double r = std::sqrt(std::fmax(0.0, 1.0 - z * z));
    double phi = 2 * pi * rng.uniform();
    return Vec3(r * std::cos(phi), r * std::sin(phi), z);
}

// Uniform direction on the +z hemisphere; pdf = 1 / (2 pi).
inline Vec3 sample_uniform_hemisphere(Rng& rng) {
    double z = rng.uniform();
    double r = std::sqrt(std::fmax(0.0, 1.0 - z * z));
    double phi = 2 * pi * rng.uniform();
    return Vec3(r * std::cos(phi), r * std::sin(phi), z);
}

inline Vec3 random_in_unit_disk(Rng& rng) {
    double r = std::sqrt(rng.uniform());
    double phi = 2 * pi * rng.uniform();
    return Vec3(r * std::cos(phi), r * std::sin(phi), 0);
}

// ---------------------------------------------------------------------------
// GGX / Trowbridge-Reitz microfacet distribution (isotropic), local frame (+z = normal).
// alpha = roughness^2.
// ---------------------------------------------------------------------------
inline double ggx_D(double NoH, double alpha) {
    if (NoH <= 0) return 0;
    double a2 = alpha * alpha;
    double d = NoH * NoH * (a2 - 1.0) + 1.0;
    return a2 / (pi * d * d);
}

// Smith masking function G1 for GGX.
inline double ggx_G1(double NoV, double alpha) {
    if (NoV <= 0) return 0;
    double a2 = alpha * alpha;
    return 2.0 * NoV / (NoV + std::sqrt(a2 + (1.0 - a2) * NoV * NoV));
}

// Height-correlated Smith masking-shadowing G2.
inline double ggx_G2(double NoV, double NoL, double alpha) {
    if (NoV <= 0 || NoL <= 0) return 0;
    double a2 = alpha * alpha;
    double lv = NoL * std::sqrt(a2 + (1.0 - a2) * NoV * NoV);
    double ll = NoV * std::sqrt(a2 + (1.0 - a2) * NoL * NoL);
    return 2.0 * NoV * NoL / (lv + ll);
}

// Sample a visible microfacet normal (Heitz 2018, "Sampling the GGX Distribution
// of Visible Normals"). Ve is the view direction in the local frame (z>0).
// The returned half vector has pdf D_v(h) = G1(Ve) * max(0, Ve.h) * D(h) / Ve.z.
inline Vec3 sample_ggx_vndf(const Vec3& Ve, double alpha, double u1, double u2) {
    Vec3 Vh = unit_vector(Vec3(alpha * Ve.x(), alpha * Ve.y(), Ve.z()));
    double lensq = Vh.x() * Vh.x() + Vh.y() * Vh.y();
    Vec3 T1 = lensq > 0 ? Vec3(-Vh.y(), Vh.x(), 0) / std::sqrt(lensq) : Vec3(1, 0, 0);
    Vec3 T2 = cross(Vh, T1);
    double r = std::sqrt(u1);
    double phi = 2.0 * pi * u2;
    double t1 = r * std::cos(phi);
    double t2 = r * std::sin(phi);
    double s = 0.5 * (1.0 + Vh.z());
    t2 = (1.0 - s) * std::sqrt(std::fmax(0.0, 1.0 - t1 * t1)) + s * t2;
    Vec3 Nh = t1 * T1 + t2 * T2 + std::sqrt(std::fmax(0.0, 1.0 - t1 * t1 - t2 * t2)) * Vh;
    return unit_vector(Vec3(alpha * Nh.x(), alpha * Nh.y(), std::fmax(1e-12, Nh.z())));
}

// pdf (solid angle, w.r.t. wi) of reflecting about a VNDF-sampled normal.
inline double ggx_vndf_reflection_pdf(double NoV, double NoH, double alpha) {
    if (NoV <= 0) return 0;
    return ggx_G1(NoV, alpha) * ggx_D(NoH, alpha) / (4.0 * NoV);
}

#endif // SAMPLING_H
