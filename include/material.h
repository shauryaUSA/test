#ifndef MATERIAL_H
#define MATERIAL_H

// Physically based materials.
//
// Conventions: all directions are unit vectors pointing AWAY from the surface.
//   wo  = direction towards the viewer (i.e. -ray.direction)
//   wi  = sampled / evaluated incident-light direction
//   rec.normal faces the incoming ray, so dot(wo, rec.normal) >= 0.
// eval() returns f(wo, wi) * |cos(theta_i)|  (BSDF times cosine).
// pdf()  returns the solid-angle pdf of sample() producing wi.
// sample() returns weight = f * |cos| / pdf (or the exact delta weight).

#include "hittable.h"
#include "rng.h"
#include "sampling.h"
#include "utils.h"

struct BsdfSample {
    Vec3 wi;
    Color weight;      // f * cos / pdf
    double pdf = 0;    // 0 for delta lobes
    bool is_delta = false;
};

class Material {
public:
    virtual ~Material() = default;

    virtual bool sample(const Vec3& wo, const HitRecord& rec, Rng& rng, BsdfSample& s) const = 0;
    virtual Color eval(const Vec3& /*wo*/, const Vec3& /*wi*/, const HitRecord& /*rec*/) const { return Color(0); }
    virtual double pdf(const Vec3& /*wo*/, const Vec3& /*wi*/, const HitRecord& /*rec*/) const { return 0; }
    virtual Color emitted(const HitRecord& /*rec*/) const { return Color(0); }

    // True if eval()/pdf() are non-trivial, i.e. next-event estimation is useful.
    virtual bool has_non_delta() const { return false; }
    virtual bool is_emissive() const { return false; }
};

// ---------------------------------------------------------------------------
class Lambertian : public Material {
public:
    Color albedo_;
    explicit Lambertian(const Color& a) : albedo_(a) {}

    bool sample(const Vec3& /*wo*/, const HitRecord& rec, Rng& rng, BsdfSample& s) const override {
        Vec3 local = sample_cosine_hemisphere(rng);
        if (local.z() <= 1e-9) return false;
        s.wi = ONB(rec.normal).to_world(local);
        s.pdf = local.z() * inv_pi;
        s.weight = albedo_;  // (albedo/pi * cos) / (cos/pi)
        s.is_delta = false;
        return true;
    }
    Color eval(const Vec3&, const Vec3& wi, const HitRecord& rec) const override {
        double c = dot(wi, rec.normal);
        return c > 0 ? albedo_ * (c * inv_pi) : Color(0);
    }
    double pdf(const Vec3&, const Vec3& wi, const HitRecord& rec) const override {
        double c = dot(wi, rec.normal);
        return c > 0 ? c * inv_pi : 0.0;
    }
    bool has_non_delta() const override { return true; }
};

// ---------------------------------------------------------------------------
// Shared GGX (Cook-Torrance) specular lobe: D * G2 * F / (4 NoV NoL).
struct GGXLobe {
    double alpha;
    Color F0;

    Color eval_local(const Vec3& wo, const Vec3& wi) const {
        double NoV = wo.z(), NoL = wi.z();
        if (NoV <= 0 || NoL <= 0) return Color(0);
        Vec3 h = unit_vector(wo + wi);
        Color F = fresnel_schlick(std::fmax(0.0, dot(wo, h)), F0);
        double D = ggx_D(h.z(), alpha);
        double G = ggx_G2(NoV, NoL, alpha);
        return F * (D * G / (4.0 * NoV));  // already multiplied by NoL
    }
    double pdf_local(const Vec3& wo, const Vec3& wi) const {
        if (wo.z() <= 0 || wi.z() <= 0) return 0;
        Vec3 h = unit_vector(wo + wi);
        return ggx_vndf_reflection_pdf(wo.z(), h.z(), alpha);
    }
    // Returns false if the sampled direction goes below the surface.
    bool sample_local(const Vec3& wo, Rng& rng, Vec3& wi) const {
        Vec3 h = sample_ggx_vndf(wo, alpha, rng.uniform(), rng.uniform());
        wi = reflect(-wo, h);
        return wi.z() > 0;
    }
};

// Conductor. roughness 0 -> perfect mirror (delta), otherwise GGX microfacet
// with VNDF importance sampling. albedo is used as the Schlick F0.
class Metal : public Material {
public:
    Color albedo_;
    double roughness_;

    Metal(const Color& a, double roughness) : albedo_(a), roughness_(clamp(roughness, 0.0, 1.0)) {}

    bool is_mirror() const { return roughness_ < 0.02; }
    double alpha() const { return std::fmax(roughness_ * roughness_, 1e-4); }

    bool sample(const Vec3& wo, const HitRecord& rec, Rng& rng, BsdfSample& s) const override {
        if (is_mirror()) {
            s.wi = reflect(-wo, rec.normal);
            s.weight = fresnel_schlick(std::fmax(0.0, dot(wo, rec.normal)), albedo_);
            s.pdf = 0;
            s.is_delta = true;
            return dot(s.wi, rec.normal) > 0;
        }
        ONB onb(rec.normal);
        Vec3 wo_l = onb.to_local(wo);
        if (wo_l.z() <= 0) return false;
        GGXLobe lobe{alpha(), albedo_};
        Vec3 wi_l;
        if (!lobe.sample_local(wo_l, rng, wi_l)) return false;  // energy lost to masking
        s.pdf = lobe.pdf_local(wo_l, wi_l);
        if (s.pdf <= 0) return false;
        s.weight = lobe.eval_local(wo_l, wi_l) / s.pdf;  // == F * G2 / G1(wo)
        s.wi = onb.to_world(wi_l);
        s.is_delta = false;
        return true;
    }
    Color eval(const Vec3& wo, const Vec3& wi, const HitRecord& rec) const override {
        if (is_mirror()) return Color(0);
        ONB onb(rec.normal);
        return GGXLobe{alpha(), albedo_}.eval_local(onb.to_local(wo), onb.to_local(wi));
    }
    double pdf(const Vec3& wo, const Vec3& wi, const HitRecord& rec) const override {
        if (is_mirror()) return 0;
        ONB onb(rec.normal);
        return GGXLobe{alpha(), albedo_}.pdf_local(onb.to_local(wo), onb.to_local(wi));
    }
    bool has_non_delta() const override { return !is_mirror(); }
};

// ---------------------------------------------------------------------------
// Smooth dielectric (glass / water). Fresnel via Schlick's approximation,
// evaluated on the less dense side so it is correct both entering and exiting.
class Dielectric : public Material {
public:
    double ir_;
    Color tint_;

    explicit Dielectric(double index_of_refraction, const Color& tint = Color(1.0))
        : ir_(index_of_refraction), tint_(tint) {}

    bool sample(const Vec3& wo, const HitRecord& rec, Rng& rng, BsdfSample& s) const override {
        double eta = rec.front_face ? (1.0 / ir_) : ir_;  // n_incident / n_transmitted
        double cos_i = clamp(dot(wo, rec.normal), 0.0, 1.0);
        double sin2_t = eta * eta * (1.0 - cos_i * cos_i);
        s.pdf = 0;
        s.is_delta = true;
        if (sin2_t >= 1.0) {  // total internal reflection
            s.wi = reflect(-wo, rec.normal);
            s.weight = Color(1.0);
            return true;
        }
        double cos_t = std::sqrt(1.0 - sin2_t);
        double R = reflectance(eta <= 1.0 ? cos_i : cos_t, ir_);
        if (rng.uniform() < R) {
            s.wi = reflect(-wo, rec.normal);
            s.weight = Color(1.0);
        } else {
            s.wi = unit_vector(refract(-wo, rec.normal, eta));
            s.weight = tint_;
        }
        return true;
    }
};

// ---------------------------------------------------------------------------
// Emitter (area light). Emits `radiance` from its front face (or both faces).
class DiffuseLight : public Material {
public:
    Color radiance_;
    bool two_sided_;
    explicit DiffuseLight(const Color& radiance, bool two_sided = false) : radiance_(radiance), two_sided_(two_sided) {}

    bool sample(const Vec3&, const HitRecord&, Rng&, BsdfSample&) const override { return false; }
    Color emitted(const HitRecord& rec) const override {
        return (rec.front_face || two_sided_) ? radiance_ : Color(0);
    }
    bool is_emissive() const override { return true; }
};

// ---------------------------------------------------------------------------
// Metallic/roughness "PBR" material (glTF-style): GGX Cook-Torrance specular
// with F0 = mix(0.04, base, metallic) plus a Lambertian diffuse lobe scaled by
// (1 - metallic) * (1 - F(NoV)). Sampling picks a lobe stochastically and the
// weight is eval / (combined pdf), which is unbiased for the sum of lobes.
class PBRMaterial : public Material {
public:
    Color albedo_;
    double metallic_;
    double roughness_;

    PBRMaterial(const Color& base, double metallic, double roughness)
        : albedo_(base), metallic_(clamp(metallic, 0.0, 1.0)), roughness_(clamp(roughness, 0.0, 1.0)) {}

    double alpha() const { return std::fmax(roughness_ * roughness_, 2.5e-3); }
    Color F0() const { return mix_vec3_scalar(Color(0.04), albedo_, metallic_); }
    Color diffuse_color() const { return albedo_ * (1.0 - metallic_); }

    double spec_probability(double NoV) const {
        Color F = fresnel_schlick(NoV, F0());
        double ls = luminance(F);
        double ld = luminance(diffuse_color() * (Color(1.0) - F));
        if (ld <= 0) return 1.0;
        return clamp(ls / (ls + ld), 0.1, 0.9);
    }

    Color eval_local(const Vec3& wo, const Vec3& wi) const {
        if (wo.z() <= 0 || wi.z() <= 0) return Color(0);
        Color spec = GGXLobe{alpha(), F0()}.eval_local(wo, wi);
        Color kd = Color(1.0) - fresnel_schlick(wo.z(), F0());
        Color diff = diffuse_color() * kd * (wi.z() * inv_pi);
        return spec + diff;
    }
    double pdf_local(const Vec3& wo, const Vec3& wi) const {
        if (wo.z() <= 0 || wi.z() <= 0) return 0;
        double ps = spec_probability(wo.z());
        return ps * GGXLobe{alpha(), F0()}.pdf_local(wo, wi) + (1.0 - ps) * wi.z() * inv_pi;
    }

    bool sample(const Vec3& wo, const HitRecord& rec, Rng& rng, BsdfSample& s) const override {
        ONB onb(rec.normal);
        Vec3 wo_l = onb.to_local(wo);
        if (wo_l.z() <= 0) return false;
        double ps = spec_probability(wo_l.z());
        Vec3 wi_l;
        if (rng.uniform() < ps) {
            if (!GGXLobe{alpha(), F0()}.sample_local(wo_l, rng, wi_l)) return false;
        } else {
            wi_l = sample_cosine_hemisphere(rng);
        }
        if (wi_l.z() <= 1e-9) return false;
        s.pdf = pdf_local(wo_l, wi_l);
        if (s.pdf <= 0) return false;
        s.weight = eval_local(wo_l, wi_l) / s.pdf;
        s.wi = onb.to_world(wi_l);
        s.is_delta = false;
        return true;
    }
    Color eval(const Vec3& wo, const Vec3& wi, const HitRecord& rec) const override {
        ONB onb(rec.normal);
        return eval_local(onb.to_local(wo), onb.to_local(wi));
    }
    double pdf(const Vec3& wo, const Vec3& wi, const HitRecord& rec) const override {
        ONB onb(rec.normal);
        return pdf_local(onb.to_local(wo), onb.to_local(wi));
    }
    bool has_non_delta() const override { return true; }
};

#endif // MATERIAL_H
