#ifndef MATERIAL_H
#define MATERIAL_H

#include "math/ray.h"
#include "math/vector.h"
#include "utils.h"      // For random_unit_vector, random_double, reflect, refract, etc.
                        // and transitively for Vec3 via utils.h including vector.h

// Forward declaration for HitRecord is still fine if hittable.h is included by files that use materials.
// However, scatter methods use HitRecord by reference, so its definition must be known.
// The typical pattern is for material.h to only need Ray and Color.
// Specific material implementations (.cpp files or here in the header) would include hittable.h.
// For header-only, material.h will need hittable.h IF HitRecord is used as a concrete type in its interface.
// Scatter takes HitRecord&, so material.h needs the full def of HitRecord OR HitRecord must be forward declared
// and only used as pointer/reference in the Material base class, and concrete materials include hittable.h
// Let's include hittable.h here for simplicity in a header-only context.
#include "hittable.h"   // For HitRecord definition. This means hittable.h must not include material.h directly (it uses forward declaration for Material).
                        // This is a common pattern: hittable.h fwd-declares Material, material.h includes hittable.h.

// struct HitRecord; // No longer needed if hittable.h is included

class Material {
public:
    virtual ~Material() = default;

    // Computes how a ray interacts with the material.
    // r_in: The incoming ray.
    // rec: The HitRecord of the intersection.
    // color_attenuation: How much the color is reduced/changed.
    // scattered_ray: The resulting scattered ray (if any).
    // Returns true if the ray is scattered, false otherwise (e.g., absorbed).
    virtual bool scatter(
        const Ray& r_in, const HitRecord& rec, Color& color_attenuation, Ray& scattered_ray
    ) const = 0;
};


class Lambertian : public Material {
public:
    Color albedo_;

    Lambertian(const Color& a) : albedo_(a) {}

    bool scatter(const Ray& r_in, const HitRecord& rec, Color& attenuation, Ray& scattered_ray) const override {
        // (void)r_in; // r_in is not used directly for Lambertian after hit.
        auto scatter_direction = rec.normal + random_unit_vector(); // random_unit_vector from utils.h

        // Catch degenerate scatter direction
        if (scatter_direction.near_zero()) // near_zero from Vec3
            scatter_direction = rec.normal;

        scattered_ray = Ray(rec.p, scatter_direction);
        attenuation = albedo_;
        return true;
    }
};

class Metal : public Material {
public:
    Color albedo_;
    double fuzz_;

    Metal(const Color& a, double f) : albedo_(a), fuzz_(f < 1 ? f : 1) {}

    bool scatter(const Ray& r_in, const HitRecord& rec, Color& attenuation, Ray& scattered_ray) const override {
        Vec3 reflected_direction = reflect(unit_vector(r_in.direction()), rec.normal); // reflect from utils.h, unit_vector from vector.h
        scattered_ray = Ray(rec.p, reflected_direction + fuzz_ * random_in_unit_sphere()); // random_in_unit_sphere from utils.h
        attenuation = albedo_;
        return (dot(scattered_ray.direction(), rec.normal) > 0); // Check if scattered ray is not going inside the surface
    }
};

class Dielectric : public Material {
public:
    double ir_; // Index of Refraction

    Dielectric(double index_of_refraction) : ir_(index_of_refraction) {}

    bool scatter(const Ray& r_in, const HitRecord& rec, Color& attenuation, Ray& scattered_ray) const override {
        attenuation = Color(1.0, 1.0, 1.0); // Dielectrics typically don't absorb light, only refract/reflect
        double refraction_ratio = rec.front_face ? (1.0/ir_) : ir_;

        Vec3 unit_incident_dir = unit_vector(r_in.direction());
        double cos_theta = fmin(dot(-unit_incident_dir, rec.normal), 1.0);
        double sin_theta = sqrt(1.0 - cos_theta*cos_theta);

        bool cannot_refract = refraction_ratio * sin_theta > 1.0;
        Vec3 direction;

        if (cannot_refract || reflectance(cos_theta, refraction_ratio) > random_double()) { // reflectance and random_double from utils.h
            direction = reflect(unit_incident_dir, rec.normal); // reflect from utils.h
        } else {
            direction = refract(unit_incident_dir, rec.normal, refraction_ratio); // refract from utils.h
        }
        
        scattered_ray = Ray(rec.p, direction);
        return true;
    }
};

class PBRMaterial : public Material {
public:
    Color albedo_;
    double metallic_;
    double roughness_;
    double ao_; // Ambient Occlusion

    PBRMaterial(const Color& albedo, double metallic, double roughness, double ao)
        : albedo_(albedo), metallic_(metallic), roughness_(roughness), ao_(ao) {}

    bool scatter(const Ray& r_in, const HitRecord& rec, Color& attenuation, Ray& scattered_ray) const override {
        Vec3 N = unit_vector(rec.normal); // Ensure N is normalized
        Vec3 V = unit_vector(-r_in.direction()); // V points from hit point towards the eye/camera

        // F0 for non-metallic materials is around 0.04. For metallic, it's the albedo.
        Vec3 F0_base(0.04, 0.04, 0.04);
        Vec3 F0 = mix_vec3_scalar(F0_base, albedo_, metallic_); // mix_vec3_scalar from utils.h

        // Simplified behavior for guiding indirect bounces:
        // This part of scatter is for *indirect* light. Direct lighting is handled in ray_color.
        // We use metallic property to decide between diffuse-like bounce or reflection-like bounce.
        // random_double() is from utils.h
        if (metallic_ > 0.5 && random_double() < metallic_) { 
             // More metallic, higher chance of reflection-like bounce
             Vec3 reflected_dir = reflect(-V, N); // reflect is from utils.h. Note: reflect expects incident vector pointing away from surface.
             scattered_ray = Ray(rec.p, reflected_dir + roughness_ * random_in_unit_sphere()); // random_in_unit_sphere from utils.h
             attenuation = F0; // For metallic reflections, attenuation is F0 (Fresnel at normal incidence)
                              // More accurately, for bounces, it could be the full Fresnel F, but F0 is a common simplification.
             return dot(scattered_ray.direction(), rec.normal) > 0; // Ensure bounce is outwards
        } else {
            // More dielectric-like or diffuse bounce
            auto scatter_dir = rec.normal + random_unit_vector(); // random_unit_vector from utils.h
            if (scatter_dir.near_zero()) scatter_dir = rec.normal; // near_zero from Vec3
            
            scattered_ray = Ray(rec.p, scatter_dir);
            // For dielectric part of PBR, albedo is used for diffuse scattering.
            // (1.0 - metallic_) factor scales down diffuse component for more metallic surfaces.
            attenuation = albedo_ * (1.0 - metallic_); 
            return true;
        }
    }
};

#endif // MATERIAL_H
