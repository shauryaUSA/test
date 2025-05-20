#ifndef UTILS_H
#define UTILS_H

#include <cmath>
#include <limits>
#include <random>

// Constants
const double infinity = std::numeric_limits<double>::infinity();
#ifdef M_PI // Check if M_PI is already defined (e.g. by cmath)
const double pi = M_PI;
#else // Define it if not
const double pi = 3.1415926535897932385;
#endif

#include "math/vector.h" // For Vec3. This creates a circular dependency with vector.h including utils.h.
                         // This is generally problematic. We rely on include guards.

// Utility Functions

// Clamp function
inline double clamp(double x, double min_val, double max_val) {
    if (x < min_val) return min_val;
    if (x > max_val) return max_val;
    return x;
}

inline double random_double() {
    // Using thread_local for static variables in headers if C++11 or later,
    // to avoid potential issues in multi-threaded contexts, though std::mt19937 is not thread-safe by itself.
    // For this project, sticking to original static.
    static std::uniform_real_distribution<double> distribution(0.0, 1.0);
    static std::mt19937 generator; // Standard mersenne_twister_engine seeded with rd()
    return distribution(generator);
}

inline double random_double(double min, double max) {
    // Returns a random real in [min,max).
    return min + (max - min) * random_double();
}

// Vec3 related utility functions
// These require Vec3 to be defined, hence the include to math/vector.h above.

inline Vec3 random_in_unit_sphere() {
    while (true) {
        // Assumes Vec3 has a constructor Vec3(double, double, double)
        // and random_double(min,max) is available from this file.
        auto p = Vec3(random_double(-1,1), random_double(-1,1), random_double(-1,1));
        if (p.length_squared() >= 1) continue; // Needs Vec3::length_squared()
        return p;
    }
}

inline Vec3 random_unit_vector() {
    return unit_vector(random_in_unit_sphere()); // Needs unit_vector (free function in vector.h or Vec3 method)
                                                 // and random_in_unit_sphere() from this file.
}

inline Vec3 reflect(const Vec3& v, const Vec3& n) {
    return v - 2*dot(v,n)*n; // Needs dot (free function in vector.h or Vec3 method)
}

// Snell's Law for refraction
inline Vec3 refract(const Vec3& uv, const Vec3& n, double etai_over_etat) {
    auto cos_theta = fmin(dot(-uv, n), 1.0); // Needs dot
    Vec3 r_out_perp =  etai_over_etat * (uv + cos_theta*n);
    Vec3 r_out_parallel = -sqrt(fabs(1.0 - r_out_perp.length_squared())) * n; // Needs Vec3::length_squared
    return r_out_perp + r_out_parallel;
}

// Schlick's approximation for reflectance
inline double reflectance(double cosine, double ref_idx) {
    // Calculate r0
    auto r0 = (1.0-ref_idx) / (1.0+ref_idx);
    r0 = r0*r0;
    return r0 + (1.0-r0)*pow((1.0 - cosine),5);
}

// PBR Math Functions

inline Vec3 fresnel_schlick(double cos_theta, const Vec3& F0) {
    // Ensure 1.0 - cos_theta is not negative for pow. fmax is used.
    return F0 + (Vec3(1.0,1.0,1.0) - F0) * pow(fmax(1.0 - cos_theta, 0.0), 5.0);
}

inline double distribution_ggx(const Vec3& N, const Vec3& H, double roughness) {
    // Avoid a=0 for perfectly smooth; minimum roughness helps prevent division by zero.
    double a = fmax(0.001, roughness * roughness); 
    double a2 = a * a;
    // NdotH should be non-negative.
    double NdotH = fmax(dot(N, H), 0.0);
    double NdotH2 = NdotH * NdotH;
    
    double num = a2;
    // Denominator of GGX NDF
    double den = pi * (NdotH2 * (a2 - 1.0) + 1.0); 
    den = den * den; // Square the denominator
    
    // Ensure non-negative result and avoid division by zero or extremely small denominator.
    return fmax(0.0, num / fmax(den, 1e-7)); // Added fmax for den to avoid issues
}

// Part of the Smith G term for Schlick-GGX
inline double geometry_schlick_ggx_smith_part(double NdotRelevant, double roughness) {
    double r = (roughness + 1.0);
    // k_direct for direct lighting (or k_ibl for IBL)
    double k = (r * r) / 8.0; 
    
    double num = NdotRelevant;
    double den = NdotRelevant * (1.0 - k) + k;
    
    // Ensure non-negative and avoid division by zero if den is tiny.
    return fmax(0.0, num / fmax(den, 1e-7)); 
}

// Smith's method for Geometry term G(N, V, L, roughness)
inline double geometry_smith(const Vec3& N, const Vec3& V, const Vec3& L, double roughness) {
    // Add epsilon to avoid issues if V or L is parallel to surface or grazing angles.
    double NdotV = fmax(dot(N, V), 0.0001); 
    double NdotL = fmax(dot(N, L), 0.0001); 
    
    double ggx1 = geometry_schlick_ggx_smith_part(NdotV, roughness);
    double ggx2 = geometry_schlick_ggx_smith_part(NdotL, roughness);
    
    return ggx1 * ggx2;
}

// Simple linear interpolation between two Vec3s using a scalar factor.
inline Vec3 mix_vec3_scalar(const Vec3& v1, const Vec3& v2, double factor) {
    return v1 * (1.0 - factor) + v2 * factor;
}

#endif // UTILS_H
