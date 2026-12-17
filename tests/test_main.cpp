// Unit / integration tests for the path tracer.
// Usage: rt_tests <group>          run one test group (see main())
//        rt_tests all              run every group
//        rt_tests check_ppm FILE W H   validate an image written by the CLI

#include <cmath>
#include <cstdio>
#include <functional>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "camera.h"
#include "image_io.h"
#include "material.h"
#include "renderer.h"
#include "scene.h"
#include "scene_loader.h"

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool cond, const std::string& what) {
    ++g_checks;
    if (!cond) {
        ++g_failures;
        std::cout << "  FAIL: " << what << "\n";
    }
}
void check_near(double a, double b, double tol, const std::string& what) {
    bool ok = std::isfinite(a) && std::isfinite(b) && std::fabs(a - b) <= tol;
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("  FAIL: %s: got %.9g expected %.9g (tol %.3g)\n", what.c_str(), a, b, tol);
    }
}
void check_vec(const Vec3& a, const Vec3& b, double tol, const std::string& what) {
    for (int i = 0; i < 3; ++i) check_near(a[i], b[i], tol, what + "[" + std::to_string(i) + "]");
}

// ---------------------------------------------------------------------------
void test_vector() {
    Vec3 a(1, 2, 3), b(4, -5, 6);
    check_vec(a + b, Vec3(5, -3, 9), 0, "add");
    check_vec(a - b, Vec3(-3, 7, -3), 0, "sub");
    check_vec(a * b, Vec3(4, -10, 18), 0, "hadamard");
    check_vec(2.0 * a, Vec3(2, 4, 6), 0, "scale");
    check_vec(a / 2.0, Vec3(0.5, 1, 1.5), 1e-15, "div");
    check_near(dot(a, b), 4 - 10 + 18, 0, "dot");
    check_vec(cross(a, b), Vec3(2 * 6 - 3 * -5, 3 * 4 - 1 * 6, 1 * -5 - 2 * 4), 0, "cross");
    check_near(dot(cross(a, b), a), 0, 1e-12, "cross orthogonal to a");
    check_near(dot(cross(a, b), b), 0, 1e-12, "cross orthogonal to b");
    check_vec(cross(Vec3(1, 0, 0), Vec3(0, 1, 0)), Vec3(0, 0, 1), 0, "x cross y = z");
    check_near(Vec3(3, 4, 0).length(), 5, 1e-15, "length");
    check_near(unit_vector(b).length(), 1, 1e-15, "unit length");
    check_vec(-a, Vec3(-1, -2, -3), 0, "negate");
    Vec3 c = a; c += b; c *= 2.0;
    check_vec(c, Vec3(10, -6, 18), 0, "compound ops");
    check(Vec3(1e-9, -1e-9, 0).near_zero(), "near_zero true");
    check(!Vec3(1e-3, 0, 0).near_zero(), "near_zero false");
    check(!Vec3(NAN, 0, 0).is_finite() && Vec3(1, 2, 3).is_finite(), "is_finite");
    // Orthonormal basis for many normals.
    Rng rng(7);
    for (int i = 0; i < 1000; ++i) {
        Vec3 n = sample_uniform_sphere(rng);
        ONB o(n);
        bool ok = std::fabs(o.u.length() - 1) < 1e-12 && std::fabs(o.v.length() - 1) < 1e-12 &&
                  std::fabs(dot(o.u, o.v)) < 1e-12 && std::fabs(dot(o.u, n)) < 1e-12 && std::fabs(dot(o.v, n)) < 1e-12;
        Vec3 x(0.3, -0.2, 0.9);
        ok = ok && (o.to_world(o.to_local(x)) - x).length() < 1e-12;
        if (!ok) { check(false, "ONB orthonormal"); break; }
    }
}

// ---------------------------------------------------------------------------
void test_ray_sphere() {
    auto m = std::make_shared<Lambertian>(Color(0.5));
    Sphere s(Point3(0, 0, -5), 1.0, m);
    HitRecord rec;

    // Hit from outside.
    check(s.hit(Ray(Point3(0, 0, 0), Vec3(0, 0, -1)), 1e-4, infinity, rec), "hit from outside");
    check_near(rec.t, 4.0, 1e-12, "outside t");
    check_vec(rec.p, Point3(0, 0, -4), 1e-12, "outside p");
    check_vec(rec.normal, Vec3(0, 0, 1), 1e-12, "outside normal");
    check(rec.front_face, "outside front_face");
    check(rec.mat == m.get() && rec.object == &s, "hit record material/object");

    // Non-normalized direction: same point, scaled t.
    check(s.hit(Ray(Point3(0, 0, 0), Vec3(0, 0, -2)), 1e-4, infinity, rec), "hit non-unit dir");
    check_near(rec.t, 2.0, 1e-12, "non-unit t");
    check_vec(rec.p, Point3(0, 0, -4), 1e-12, "non-unit p");

    // Misses.
    check(!s.hit(Ray(Point3(0, 0, 0), Vec3(0, 1, 0)), 1e-4, infinity, rec), "miss (perpendicular)");
    check(!s.hit(Ray(Point3(0, 0, 0), Vec3(0, 0, 1)), 1e-4, infinity, rec), "miss (sphere behind)");
    check(!s.hit(Ray(Point3(0, 1.0001, 0), Vec3(0, 0, -1)), 1e-4, infinity, rec), "miss (just above)");
    check(!s.hit(Ray(Point3(0, 0, 0), Vec3(0, 0, -1)), 1e-4, 3.9, rec), "miss (t_max too small)");

    // Inside: ray starting at the centre hits the far wall, back face.
    check(s.hit(Ray(Point3(0, 0, -5), Vec3(1, 0, 0)), 1e-4, infinity, rec), "hit from inside");
    check_near(rec.t, 1.0, 1e-12, "inside t");
    check(!rec.front_face, "inside back face");
    check_vec(rec.normal, Vec3(-1, 0, 0), 1e-12, "inside normal faces the ray");

    // Off-centre hit: normal is unit length and points outwards.
    check(s.hit(Ray(Point3(0.5, 0.3, 0), Vec3(0, 0, -1)), 1e-4, infinity, rec), "off-centre hit");
    check_near(rec.normal.length(), 1.0, 1e-12, "off-centre normal unit");
    check_near((rec.p - Point3(0, 0, -5)).length(), 1.0, 1e-12, "off-centre point on sphere");

    // Sphere light sampling: sampled directions hit the sphere and pdf matches the cone.
    Rng rng(3);
    Point3 o(0, 0, 0);
    double cos_max = std::sqrt(1 - 1.0 / 25.0);
    double expected_pdf = 1.0 / (2 * pi * (1 - cos_max));
    bool all_hit = true;
    for (int i = 0; i < 1000; ++i) {
        Vec3 d = s.random_direction(o, rng);
        if (!s.hit(Ray(o, d), 1e-4, infinity, rec)) all_hit = false;
        if (std::fabs(s.pdf_value(o, d) - expected_pdf) > 1e-6 * expected_pdf) all_hit = false;
    }
    check(all_hit, "sphere cone sampling hits sphere with correct pdf");
}

void test_quad() {
    auto m = std::make_shared<Lambertian>(Color(0.5));
    Quad q(Point3(-1, -1, -3), Vec3(2, 0, 0), Vec3(0, 2, 0), m);  // normal +z
    HitRecord rec;
    check(q.hit(Ray(Point3(0, 0, 0), Vec3(0, 0, -1)), 1e-4, infinity, rec), "quad hit");
    check_near(rec.t, 3, 1e-12, "quad t");
    check(rec.front_face, "quad front face");
    check_vec(rec.normal, Vec3(0, 0, 1), 1e-12, "quad normal");
    check(!q.hit(Ray(Point3(1.5, 0, 0), Vec3(0, 0, -1)), 1e-4, infinity, rec), "quad miss outside");
    check(!q.hit(Ray(Point3(0, 0, 0), Vec3(1, 0, 0)), 1e-4, infinity, rec), "quad miss parallel");
    check(q.hit(Ray(Point3(0, 0, -6), Vec3(0, 0, 1)), 1e-4, infinity, rec) && !rec.front_face, "quad back face");
    // Light pdf: integrate pdf over directions sampled uniformly on the sphere -> should be ~1
    // (the quad's solid-angle pdf integrates to one over the directions that hit it).
    Rng rng(11);
    const int N = 400000;
    double sum = 0;
    for (int i = 0; i < N; ++i) sum += q.pdf_value(Point3(0.3, 0.2, 0), sample_uniform_sphere(rng)) * 4 * pi;
    check_near(sum / N, 1.0, 0.03, "quad pdf integrates to 1 over the sphere");
}

// ---------------------------------------------------------------------------
void test_reflect_refract() {
    check_vec(reflect(Vec3(1, -1, 0), Vec3(0, 1, 0)), Vec3(1, 1, 0), 1e-15, "reflect");
    check_vec(reflect(Vec3(0, -1, 0), Vec3(0, 1, 0)), Vec3(0, 1, 0), 1e-15, "reflect normal incidence");
    // Normal incidence passes straight through.
    check_vec(refract(Vec3(0, -1, 0), Vec3(0, 1, 0), 1 / 1.5), Vec3(0, -1, 0), 1e-12, "refract normal incidence");
    // Snell's law at 45 degrees into glass.
    Vec3 in = unit_vector(Vec3(1, -1, 0));
    Vec3 out = refract(in, Vec3(0, 1, 0), 1 / 1.5);
    check_near(out.length(), 1.0, 1e-12, "refracted is unit");
    double sin_i = std::sqrt(0.5), sin_t = out.x();
    check_near(sin_i * 1.0, sin_t * 1.5, 1e-12, "Snell n1 sin_i = n2 sin_t");
    check(out.y() < 0, "refracted continues into the surface");
    // Reversibility: going back out recovers the incident direction.
    Vec3 back = refract(-out, Vec3(0, -1, 0), 1.5);
    check_vec(back, -in, 1e-12, "refraction reversible");

    // Dielectric material: total internal reflection beyond the critical angle.
    Dielectric glass(1.5);
    HitRecord rec;
    rec.normal = Vec3(0, 1, 0);
    rec.front_face = false;  // ray inside the glass
    Vec3 wo = unit_vector(Vec3(-1, 0.3, 0));  // grazing, sin ~0.96 > 1/1.5
    Rng rng(5);
    bool all_tir = true;
    for (int i = 0; i < 200; ++i) {
        BsdfSample s;
        glass.sample(wo, rec, rng, s);
        if ((s.wi - reflect(-wo, rec.normal)).length() > 1e-12 || !s.is_delta) all_tir = false;
    }
    check(all_tir, "dielectric: total internal reflection");

    // Mirror metal: weight is the Schlick Fresnel of its F0 (tinted reflection).
    Metal mirror(Color(0.9, 0.5, 0.2), 0.0);
    HitRecord mrec;
    mrec.normal = Vec3(0, 0, 1);
    BsdfSample ms;
    check(mirror.sample(Vec3(0, 0, 1), mrec, rng, ms) && ms.is_delta, "mirror sample is delta");
    check_vec(ms.weight, Color(0.9, 0.5, 0.2), 1e-12, "mirror weight at normal incidence = F0");
    check_vec(ms.wi, Vec3(0, 0, 1), 1e-12, "mirror reflects back at normal incidence");
}

// Camera geometry and image orientation.
void test_camera() {
    Rng rng(1);
    // 90 degree vertical FOV, square: the top-centre ray is 45 degrees up.
    Camera cam(Point3(0, 0, 0), Point3(0, 0, -1), Vec3(0, 1, 0), 90.0, 1.0);
    check_vec(cam.get_ray(0.5, 0.5, rng).direction(), Vec3(0, 0, -1), 1e-12, "centre ray looks at lookat");
    check_vec(cam.get_ray(0.5, 1.0, rng).direction(), unit_vector(Vec3(0, 1, -1)), 1e-12, "top edge ray (vfov/2 up)");
    check_vec(cam.get_ray(0.0, 0.5, rng).direction(), unit_vector(Vec3(-1, 0, -1)), 1e-12, "left edge ray");
    Camera wide(Point3(0, 0, 0), Point3(0, 0, -1), Vec3(0, 1, 0), 60.0, 2.0);
    Vec3 d = wide.get_ray(1.0, 0.5, rng).direction();
    check_near(d.x() / -d.z(), 2.0 * std::tan(degrees_to_radians(30)), 1e-12, "horizontal extent = aspect * tan(vfov/2)");

    // Image row 0 is the top: sky (bright above, black below the horizon).
    Scene s;
    s.env.type = Environment::Type::Sky;
    s.env.horizon = Color(0);
    s.env.zenith = Color(1);
    s.add_sphere(Point3(0, 0, -1000), 1.0, std::make_shared<Lambertian>(Color(0.5)));  // far away, tiny
    s.build();
    RenderSettings rs;
    rs.width = 16; rs.height = 16;
    Renderer r(s, rs, Camera(Point3(0, 0, 0), Point3(0, 0, -1), Vec3(0, 1, 0), 90.0, 1.0));
    r.render_samples(4);
    double top = 0, bottom = 0;
    for (int x = 0; x < 16; ++x) { top += luminance(r.pixel(x, 0)); bottom += luminance(r.pixel(x, 15)); }
    check(top > 5.0 && bottom < 1e-9, "row 0 of the image is the top (sky above, black below)");
}

void test_tonemap() {
    check_near(linear_to_srgb(0.0), 0.0, 1e-12, "sRGB(0)");
    check_near(linear_to_srgb(1.0), 1.0, 1e-12, "sRGB(1)");
    check_near(linear_to_srgb(0.5), 0.7353569830524495, 1e-9, "sRGB(0.5)");
    check_near(linear_to_srgb(0.002), 0.02584, 1e-9, "sRGB linear segment");
    ToneSettings ts;
    ts.srgb = false;
    ts.op = ToneMap::Clamp;
    check_vec(tonemap(Color(0.25, 2.0, -1.0), ts), Color(0.25, 1.0, 0.0), 1e-12, "clamp operator");
    ts.op = ToneMap::Reinhard;
    check_near(tonemap(Color(1.0), ts).x(), 0.5, 1e-12, "Reinhard(1) = 0.5");
    ts.op = ToneMap::ACES;
    check_near(tonemap(Color(1.0), ts).x(), 2.54 / 3.16, 1e-12, "ACES fit (1)");
    check_near(tonemap(Color(0.0), ts).x(), 0.0, 1e-12, "ACES fit (0)");
    ts.exposure = 2.0;
    ts.op = ToneMap::Clamp;
    check_near(tonemap(Color(0.25), ts).x(), 0.5, 1e-12, "exposure multiplies");
}

void test_schlick() {
    check_near(reflectance(1.0, 1.5), 0.04, 1e-12, "Schlick R0 for n=1.5");
    check_near(reflectance(0.0, 1.5), 1.0, 1e-12, "Schlick grazing = 1");
    check_near(reflectance(1.0, 1.0), 0.0, 1e-12, "Schlick matched index = 0");
    double prev = 0;
    bool mono = true;
    for (int i = 100; i >= 0; --i) {
        double r = reflectance(i / 100.0, 1.5);
        if (r < prev - 1e-15) mono = false;
        prev = r;
    }
    check(mono, "Schlick monotonic in angle");
    check_near(reflectance(0.5, 1.5), 0.04 + 0.96 * std::pow(0.5, 5), 1e-12, "Schlick at cos=0.5");
    check_vec(fresnel_schlick(1.0, Color(0.9, 0.6, 0.2)), Color(0.9, 0.6, 0.2), 1e-12, "conductor F(0deg)=F0");
    check_vec(fresnel_schlick(0.0, Color(0.9, 0.6, 0.2)), Color(1, 1, 1), 1e-12, "conductor F(90deg)=1");

    // Dielectric sampler reflects with probability R (normal incidence, entering).
    Dielectric glass(1.5);
    HitRecord rec;
    rec.normal = Vec3(0, 0, 1);
    rec.front_face = true;
    Rng rng(9);
    const int N = 200000;
    int reflected = 0;
    for (int i = 0; i < N; ++i) {
        BsdfSample s;
        glass.sample(Vec3(0, 0, 1), rec, rng, s);
        if (s.wi.z() > 0) ++reflected;
    }
    double frac = double(reflected) / N;
    double se = std::sqrt(0.04 * 0.96 / N);
    std::printf("  dielectric normal-incidence reflect fraction = %.5f (expected 0.04, se %.5f)\n", frac, se);
    check_near(frac, 0.04, 5 * se, "dielectric reflects with Schlick probability");

    // Leaving the glass (front_face=false) at sin_i = 0.6: Schlick must be evaluated with
    // the cosine on the less dense side (cos_t), so that R(exit at i) == R(enter at t).
    {
        HitRecord inside;
        inside.normal = Vec3(0, 0, 1);
        inside.front_face = false;
        const double sin_i = 0.6, cos_i = 0.8;
        const double sin_t = 1.5 * sin_i, cos_t = std::sqrt(1 - sin_t * sin_t);
        const double expected = reflectance(cos_t, 1.5);
        int refl = 0;
        for (int i = 0; i < N; ++i) {
            BsdfSample s;
            glass.sample(Vec3(sin_i, 0, cos_i), inside, rng, s);
            if (s.wi.z() > 0) ++refl;
        }
        double f = double(refl) / N, se2 = std::sqrt(expected * (1 - expected) / N);
        std::printf("  dielectric exiting (sin_i=0.6) reflect fraction = %.5f (expected %.5f)\n", f, expected);
        check_near(f, expected, 5 * se2, "dielectric exiting: Fresnel uses the transmitted-side cosine");
    }
}

// ---------------------------------------------------------------------------
void test_ggx() {
    // Normalization of the NDF: integral of D(h) cos(theta_h) over the hemisphere = 1.
    for (double alpha : {0.05, 0.2, 0.5, 1.0}) {
        const int N = 2000000;
        double sum = 0;
        for (int i = 0; i < N; ++i) {
            double th = (i + 0.5) / N * (pi / 2);
            sum += ggx_D(std::cos(th), alpha) * std::cos(th) * std::sin(th);
        }
        sum *= 2 * pi * (pi / 2) / N;
        check_near(sum, 1.0, 1e-3, "GGX D normalized, alpha=" + std::to_string(alpha));
    }
    // Smith G1 properties.
    check_near(ggx_G1(1.0, 0.5), 1.0, 1e-12, "G1 at normal incidence = 1");
    bool bounded = true;
    for (int i = 1; i <= 100; ++i)
        for (double a : {0.1, 0.5, 1.0}) {
            double g = ggx_G1(i / 100.0, a);
            if (!(g > 0 && g <= 1 + 1e-12)) bounded = false;
            double g2 = ggx_G2(i / 100.0, 0.7, a);
            if (!(g2 > 0 && g2 <= std::fmin(ggx_G1(i / 100.0, a), ggx_G1(0.7, a)) + 1e-12)) bounded = false;
        }
    check(bounded, "0 < G2 <= min(G1) <= 1");
    // Visible normal distribution integrates to 1 for any view direction.
    for (double cv : {0.95, 0.5, 0.1}) {
        Vec3 V(std::sqrt(1 - cv * cv), 0, cv);
        const double alpha = 0.4;
        const int NT = 1500, NP = 600;
        double sum = 0;
        for (int i = 0; i < NT; ++i) {
            double th = (i + 0.5) / NT * (pi / 2);
            for (int j = 0; j < NP; ++j) {
                double ph = (j + 0.5) / NP * 2 * pi;
                Vec3 h(std::sin(th) * std::cos(ph), std::sin(th) * std::sin(ph), std::cos(th));
                sum += ggx_G1(V.z(), alpha) * std::fmax(0.0, dot(V, h)) * ggx_D(h.z(), alpha) / V.z() * std::sin(th);
            }
        }
        sum *= (pi / 2 / NT) * (2 * pi / NP);
        check_near(sum, 1.0, 2e-3, "VNDF normalized, cos_v=" + std::to_string(cv));
    }
}

// For a BSDF and view direction, compare: (a) albedo from importance sampling,
// (b) albedo from uniform-hemisphere integration of eval(), (c) integral of pdf
// vs. fraction of successful samples, and (d) weight == eval/pdf per sample.
void bsdf_check(const std::string& name, const Material& m, double cos_o, bool expect_energy_leq_one) {
    HitRecord rec;
    rec.normal = Vec3(0, 0, 1);
    rec.front_face = true;
    Vec3 wo(std::sqrt(1 - cos_o * cos_o), 0, cos_o);
    const int N = 400000;
    Rng rng(1234);

    double s_sum = 0, s_sq = 0;
    int ok_count = 0;
    double max_rel_err = 0, max_pdf_err = 0;
    for (int i = 0; i < N; ++i) {
        BsdfSample s;
        double w = 0;
        if (m.sample(wo, rec, rng, s)) {
            ++ok_count;
            w = luminance(s.weight);
            Color e = m.eval(wo, s.wi, rec);
            double p = m.pdf(wo, s.wi, rec);
            double rel = (luminance(e) / p - w);
            max_rel_err = std::fmax(max_rel_err, std::fabs(rel) / std::fmax(1e-6, w));
            // The pdf reported with the sample must equal pdf() for that direction.
            max_pdf_err = std::fmax(max_pdf_err, std::fabs(s.pdf - p) / s.pdf);
        }
        s_sum += w;
        s_sq += w * w;
    }
    double Es = s_sum / N, se_s = std::sqrt(std::fmax(0.0, s_sq / N - Es * Es) / N);

    double u_sum = 0, u_sq = 0, p_sum = 0, p_sq = 0;
    for (int i = 0; i < N; ++i) {
        Vec3 wi = sample_uniform_hemisphere(rng);
        double f = luminance(m.eval(wo, wi, rec)) * 2 * pi;
        double p = m.pdf(wo, wi, rec) * 2 * pi;
        u_sum += f; u_sq += f * f;
        p_sum += p; p_sq += p * p;
    }
    double Eu = u_sum / N, se_u = std::sqrt(std::fmax(0.0, u_sq / N - Eu * Eu) / N);
    double Pu = p_sum / N, se_p = std::sqrt(std::fmax(0.0, p_sq / N - Pu * Pu) / N);
    double frac_ok = double(ok_count) / N, se_f = std::sqrt(frac_ok * (1 - frac_ok) / N);

    std::printf("  %-28s cos_o=%.2f  albedo(sampled)=%.4f+-%.4f  albedo(uniform)=%.4f+-%.4f  "
                "int(pdf)=%.4f+-%.4f  P(valid)=%.4f  max|w-f/p|/w=%.2e\n",
                name.c_str(), cos_o, Es, se_s, Eu, se_u, Pu, se_p, frac_ok, max_rel_err);
    std::string tag = name + " cos_o=" + std::to_string(cos_o);
    check_near(Es, Eu, 5 * std::sqrt(se_s * se_s + se_u * se_u) + 2e-3, tag + ": sampled vs uniform albedo");
    check_near(Pu, frac_ok, 5 * std::sqrt(se_p * se_p + se_f * se_f) + 2e-3, tag + ": pdf integral == P(valid sample)");
    check(max_rel_err < 1e-6, tag + ": sample weight == eval/pdf");
    check(max_pdf_err < 1e-9, tag + ": BsdfSample::pdf == pdf(wo, wi) (max rel err " + std::to_string(max_pdf_err) + ")");
    if (expect_energy_leq_one) check(Es <= 1.0 + 5 * se_s, tag + ": energy conserving (albedo <= 1)");
}

void test_bsdf_consistency() {
    for (double c : {0.9, 0.5, 0.2}) {
        bsdf_check("Lambertian(0.7)", Lambertian(Color(0.7)), c, true);
        bsdf_check("Metal(white, r=0.5)", Metal(Color(1.0), 0.5), c, true);
        bsdf_check("Metal(gold, r=0.8)", Metal(Color(1.0, 0.78, 0.34), 0.8), c, true);
        bsdf_check("PBR(white, m=0, r=0.5)", PBRMaterial(Color(1.0), 0.0, 0.5), c, true);
        bsdf_check("PBR(white, m=1, r=0.7)", PBRMaterial(Color(1.0), 1.0, 0.7), c, true);
        bsdf_check("PBR(red, m=0.5, r=0.4)", PBRMaterial(Color(0.8, 0.1, 0.1), 0.5, 0.4), c, true);
    }
}

// ---------------------------------------------------------------------------
// White-furnace tests: a closed object with non-absorbing material inside a
// uniform environment of radiance Le must look exactly like the environment.
struct FurnaceResult { double mean, se; uint64_t discarded; };

FurnaceResult furnace_render(Scene& s, int spp) {
    s.build();
    const int W = 48, H = 48;
    RenderSettings rs;
    rs.width = W; rs.height = H; rs.seed = 99;
    Renderer r(s, rs, Camera(s.camera.lookfrom, s.camera.lookat, s.camera.vup, s.camera.vfov, 1.0));
    r.render_samples(spp);
    // Average over the central disc of pixels, which is fully covered by the object.
    double sum = 0, sq = 0;
    int n = 0;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            double nx = (x + 0.5) / W * 2 - 1, ny = (y + 0.5) / H * 2 - 1;
            if (nx * nx + ny * ny > 0.25) continue;
            double v = luminance(r.pixel(x, y));
            sum += v; sq += v * v; ++n;
        }
    double mean = sum / n;
    return {mean, std::sqrt(std::fmax(0.0, sq / n - mean * mean) / n), r.discarded_samples()};
}

Scene furnace_scene(double env, const std::shared_ptr<Material>& m) {
    Scene s;
    s.env.type = Environment::Type::Constant;
    s.env.color = Color(env);
    s.max_depth = 256;
    s.camera.lookfrom = Point3(0, 0, 4);
    s.camera.lookat = Point3(0, 0, 0);
    s.camera.vfov = 40;
    s.add_sphere(Point3(0, 0, 0), 1.0, m);
    return s;
}

void test_furnace() {
    const double env = 0.5;
    struct Case { std::string name; std::shared_ptr<Material> m; double lo, hi; };
    // Lossless materials must match env (up to MC error); single-scattering microfacet
    // models lose energy to masking (about 10% for GGX alpha=0.25; the exact albedo is
    // cross-checked in bsdf_consistency) but must never exceed env.
    std::vector<Case> cases = {
        {"Lambertian albedo 1", std::make_shared<Lambertian>(Color(1)), 1.0, 1.0},
        {"Mirror metal F0=1", std::make_shared<Metal>(Color(1), 0.0), 1.0, 1.0},
        {"Glass ior 1.5", std::make_shared<Dielectric>(1.5), 1.0, 1.0},
        {"GGX metal F0=1 r=0.5", std::make_shared<Metal>(Color(1), 0.5), 0.85, 1.0},
        {"PBR white dielectric r=0.5", std::make_shared<PBRMaterial>(Color(1), 0.0, 0.5), 0.85, 1.0},
    };
    for (auto& c : cases) {
        Scene s = furnace_scene(env, c.m);
        FurnaceResult r = furnace_render(s, 64);
        double ratio = r.mean / env, se = r.se / env;
        std::printf("  furnace %-28s radiance/env = %.5f (+-%.5f)  expected [%.2f, %.2f]\n", c.name.c_str(), ratio,
                    se, c.lo, c.hi);
        check(r.discarded == 0, "furnace " + c.name + ": no NaN samples");
        check(ratio >= c.lo - 0.005 - 5 * se && ratio <= c.hi + 0.005 + 5 * se, "furnace " + c.name);
    }

    // Multi-bounce furnace: a cluster of overlapping white diffuse spheres (concave
    // crevices force many inter-reflections; Russian roulette is exercised).
    {
        Scene s;
        s.env.type = Environment::Type::Constant;
        s.env.color = Color(env);
        s.max_depth = 512;
        s.camera.lookfrom = Point3(0, 0, 4);
        s.camera.lookat = Point3(0, 0, 0);
        s.camera.vfov = 40;
        auto white = std::make_shared<Lambertian>(Color(1));
        s.add_sphere(Point3(0, 0, 0), 0.8, white);
        for (int i = 0; i < 6; ++i) {
            double a = i * pi / 3;
            s.add_sphere(Point3(0.75 * std::cos(a), 0.75 * std::sin(a), 0.3), 0.45, white);
        }
        FurnaceResult r = furnace_render(s, 256);
        double ratio = r.mean / env, se = r.se / env;
        std::printf("  furnace %-28s radiance/env = %.5f (+-%.5f)  expected 1\n", "7 overlapping white spheres",
                    ratio, se);
        check(r.discarded == 0, "multi-sphere furnace: no NaN samples");
        check_near(ratio, 1.0, std::fmax(0.01, 5 * se), "multi-sphere furnace converges to env");
    }

    // The built-in "furnace" scene, through the public scene API.
    {
        Scene s;
        check(make_builtin_scene("furnace", s), "builtin furnace scene exists");
        FurnaceResult r = furnace_render(s, 32);
        std::printf("  builtin furnace scene: radiance = %.6f (env 0.5)\n", r.mean);
        check_near(r.mean, 0.5, 0.005, "builtin furnace scene == env");
    }
}

// Exact 8-bit output of the full pipeline (env radiance -> accumulate -> tonemap -> sRGB -> 8 bit),
// plus horizontal image orientation.
void test_output_pipeline() {
    Scene empty;  // no objects: every camera ray sees the constant environment
    empty.env.type = Environment::Type::Constant;
    empty.env.color = Color(0.5, 0.2, 0.0);
    empty.build();
    RenderSettings rs;
    rs.width = 4; rs.height = 2;
    Renderer r(empty, rs, Camera(Point3(0, 0, 0), Point3(0, 0, -1), Vec3(0, 1, 0), 60.0, 2.0));
    r.render_samples(3);
    ToneSettings ts;
    ts.op = ToneMap::Clamp;
    ts.srgb = true;
    auto rgb = r.to_rgb8(ts);
    // sRGB(0.5) = 0.735357 -> 187.5 -> 188; sRGB(0.2) = 0.484529 -> 123.6 -> 124; sRGB(0) = 0.
    bool ok = true;
    for (size_t i = 0; i < rgb.size(); i += 3)
        if (rgb[i] != 188 || rgb[i + 1] != 124 || rgb[i + 2] != 0) ok = false;
    std::printf("  8-bit sRGB of linear (0.5, 0.2, 0.0) = (%d, %d, %d), expected (188, 124, 0)\n", rgb[0], rgb[1], rgb[2]);
    check(ok, "to_rgb8 sRGB output is exactly (188, 124, 0)");
    ts.srgb = false;
    rgb = r.to_rgb8(ts);
    check(rgb[0] == 128 && rgb[1] == 51 && rgb[2] == 0, "to_rgb8 linear output is exactly (128, 51, 0)");
    check_vec(tonemap(Color(1.0, 0.0031308, 0.04045 / 12.92), ToneSettings{ToneMap::Clamp, 1.0, true}),
              Color(1.0, 0.0031308 * 12.92, 0.04045), 1e-6, "tonemap(srgb=true) known values");

    // Horizontal orientation: an emitter covering only x > 0 must light the right-hand columns.
    Scene s;
    s.env.type = Environment::Type::Constant;
    s.env.color = Color(0);
    s.add_quad(Point3(0, -10, -1), Vec3(10, 0, 0), Vec3(0, 20, 0), std::make_shared<DiffuseLight>(Color(1)));
    s.build();
    RenderSettings rs2;
    rs2.width = 16; rs2.height = 8;
    Renderer r2(s, rs2, Camera(Point3(0, 0, 0), Point3(0, 0, -1), Vec3(0, 1, 0), 90.0, 2.0));
    r2.render_samples(4);
    double left = 0, right = 0;
    for (int y = 0; y < 8; ++y) { left += luminance(r2.pixel(0, y)); right += luminance(r2.pixel(15, y)); }
    check(right > 7.9 && left < 1e-12, "column 0 is the left (-x) side of the image");
}

// Targeted material properties.
void test_material_details() {
    Rng rng(21);
    // GGX: Fresnel is evaluated at dot(wo, h), not at dot(n, wo).
    {
        const double alpha = 0.3;
        const Color F0(0.04);
        GGXLobe lobe{alpha, F0};
        Vec3 wo = unit_vector(Vec3(0.95, 0, 0.12));   // grazing view
        Vec3 wi = unit_vector(Vec3(-0.2, 0.1, 0.97));  // near-normal light, h far from n
        Vec3 h = unit_vector(wo + wi);
        double NoV = wo.z(), NoL = wi.z();
        double F = 0.04 + 0.96 * std::pow(1.0 - dot(wo, h), 5);
        double expected = F * ggx_D(h.z(), alpha) * ggx_G2(NoV, NoL, alpha) / (4 * NoV);
        double got = lobe.eval_local(wo, wi).x();
        check_near(got, expected, 1e-12 * expected, "GGX eval uses F(dot(wo,h))");
        double wrongF = 0.04 + 0.96 * std::pow(1.0 - NoV, 5);
        check(std::fabs(F - wrongF) > 0.05, "test setup: F(wo.h) and F(n.wo) differ");
    }
    // Mirror metal: Schlick Fresnel at grazing incidence.
    {
        Metal mirror(Color(0.5, 0.2, 0.9), 0.0);
        HitRecord rec;
        rec.normal = Vec3(0, 0, 1);
        double c = 0.1;
        Vec3 wo(std::sqrt(1 - c * c), 0, c);
        BsdfSample s;
        check(mirror.sample(wo, rec, rng, s), "grazing mirror sample");
        double m = std::pow(1 - c, 5);
        check_vec(s.weight, Color(0.5 + 0.5 * m, 0.2 + 0.8 * m, 0.9 + 0.1 * m), 1e-12, "mirror weight = Schlick F at grazing");
        check_vec(s.wi, Vec3(-wo.x(), 0, c), 1e-12, "grazing mirror direction");
    }
    // One-sided emitter: dark from behind; two-sided: bright from both sides.
    {
        auto one = std::make_shared<DiffuseLight>(Color(3));
        auto two = std::make_shared<DiffuseLight>(Color(3), true);
        HitRecord rec;
        rec.front_face = false;
        check_vec(one->emitted(rec), Color(0), 0, "one-sided emitter is black from behind");
        check_vec(two->emitted(rec), Color(3), 0, "two-sided emitter emits from behind");
        rec.front_face = true;
        check_vec(one->emitted(rec), Color(3), 0, "one-sided emitter emits from the front");
        // Through the renderer: camera behind a downward-facing quad light sees nothing.
        Scene s;
        s.env.type = Environment::Type::Constant;
        s.env.color = Color(0);
        s.add_quad(Point3(-5, 1, -5), Vec3(10, 0, 0), Vec3(0, 0, 10), one);  // cross(u,v) = -y: faces down
        s.build();
        RenderSettings rs;
        rs.width = 8; rs.height = 8;
        Renderer above(s, rs, Camera(Point3(0, 3, 0), Point3(0, 0, 0), Vec3(0, 0, -1), 40.0, 1.0));
        Renderer below(s, rs, Camera(Point3(0, -1, 0), Point3(0, 1, 0), Vec3(0, 0, -1), 40.0, 1.0));
        above.render_samples(2);
        below.render_samples(2);
        check(luminance(above.pixel(4, 4)) == 0.0 && luminance(below.pixel(4, 4)) > 2.9,
              "rendered one-sided quad light: black from behind, bright from the front");
    }
    // Tinted dielectric: tint applies to transmission only, never to reflection.
    {
        Dielectric green(1.5, Color(0.2, 0.9, 0.3));
        HitRecord rec;
        rec.normal = Vec3(0, 0, 1);
        rec.front_face = true;
        Vec3 wo = unit_vector(Vec3(0.8, 0, 0.3));  // fairly grazing: many reflections
        int nrefl = 0, ntrans = 0;
        bool ok = true;
        for (int i = 0; i < 20000; ++i) {
            BsdfSample s;
            green.sample(wo, rec, rng, s);
            if (s.wi.z() > 0) { ++nrefl; if ((s.weight - Color(1)).length() > 0) ok = false; }
            else { ++ntrans; if ((s.weight - Color(0.2, 0.9, 0.3)).length() > 0) ok = false; }
        }
        check(nrefl > 100 && ntrans > 100, "tinted glass: both events sampled");
        check(ok, "tint applied to transmission only");
        rec.front_face = false;  // total internal reflection from inside: untinted
        BsdfSample s;
        green.sample(unit_vector(Vec3(0.95, 0, 0.2)), rec, rng, s);
        check_vec(s.weight, Color(1), 0, "total internal reflection is untinted");
    }
}

// Hollow glass sphere (outer radius 1, inner radius -0.9): normals, eta on the inner
// surface, and a white-furnace check through the shell.
void test_hollow_glass() {
    auto glass = std::make_shared<Dielectric>(1.5);
    Sphere inner(Point3(0, 0, 0), -0.9, glass);
    HitRecord rec;
    // A ray inside the glass wall travelling inwards hits the inner surface from the glass side.
    Vec3 dir = unit_vector(Vec3(0.5, 0, -1));
    Point3 o = Point3(0, 0, 0.95) - 0.5 * dir;
    check(inner.hit(Ray(o, dir), 1e-4, infinity, rec), "inner surface hit");
    check_near(rec.p.length(), 0.9, 1e-12, "inner hit point on radius 0.9");
    check(!rec.front_face, "inner surface of hollow shell is a back face (glass -> air)");
    check(dot(rec.normal, dir) < 0, "normal faces the incoming ray");
    // Leaving glass into the air cavity: refracted rays obey 1.5 sin_i = 1.0 sin_t.
    Vec3 wo = -dir;
    double cos_i = dot(wo, rec.normal), sin_i = std::sqrt(1 - cos_i * cos_i);
    Rng rng(4);
    int nt = 0;
    bool snell = true;
    for (int i = 0; i < 2000; ++i) {
        BsdfSample s;
        glass->sample(wo, rec, rng, s);
        if (dot(s.wi, rec.normal) < 0) {
            ++nt;
            double cos_t = -dot(s.wi, rec.normal), sin_t = std::sqrt(1 - cos_t * cos_t);
            if (std::fabs(1.5 * sin_i - sin_t) > 1e-9) snell = false;
        }
    }
    check(nt > 0 && snell, "inner surface uses eta = 1.5 (glass -> air)");
    // Ray from the cavity outwards hits the inner surface from the air side.
    check(inner.hit(Ray(Point3(0, 0, 0), Vec3(1, 0, 0)), 1e-4, infinity, rec) && rec.front_face,
          "from inside the cavity the inner surface is a front face (air -> glass)");

    // Furnace through a hollow shell: lossless, so it must equal the environment.
    Scene s = furnace_scene(0.5, glass);
    s.add_sphere(Point3(0, 0, 0), -0.9, glass);
    FurnaceResult r = furnace_render(s, 64);
    std::printf("  furnace hollow glass shell: radiance/env = %.5f (+-%.5f)\n", r.mean / 0.5, r.se / 0.5);
    check(r.discarded == 0, "hollow furnace: no NaN samples");
    check_near(r.mean / 0.5, 1.0, std::fmax(0.003, 5 * r.se / 0.5), "hollow glass furnace == env");
}

// ---------------------------------------------------------------------------
// NEE + MIS must be unbiased: same expected image as pure BSDF sampling.
void nee_compare_scene(const Scene& s, const std::string& scene_name, int W, int H, int spp_nee, int spp_bsdf) {
    const int K = 16;
    double m[2][K];
    for (int mode = 0; mode < 2; ++mode) {
        for (int k = 0; k < K; ++k) {
            RenderSettings rs;
            rs.width = W; rs.height = H; rs.seed = 1000 + k + 100 * mode;
            rs.next_event_estimation = (mode == 0);
            Renderer r(s, rs, Camera(s.camera.lookfrom, s.camera.lookat, s.camera.vup, s.camera.vfov, double(W) / H,
                                     s.camera.aperture, s.camera.focus_dist));
            r.render_samples(mode == 0 ? spp_nee : spp_bsdf);
            double sum = 0;
            for (const auto& c : r.linear_image()) sum += luminance(c);
            m[mode][k] = sum / (W * H);
            check(r.discarded_samples() == 0, scene_name + ": no NaN samples");
        }
    }
    double mean[2], se[2];
    for (int mode = 0; mode < 2; ++mode) {
        double a = 0, q = 0;
        for (int k = 0; k < K; ++k) a += m[mode][k];
        a /= K;
        for (int k = 0; k < K; ++k) q += (m[mode][k] - a) * (m[mode][k] - a);
        mean[mode] = a;
        se[mode] = std::sqrt(q / (K - 1) / K);
    }
    std::printf("  %-10s mean luminance: NEE+MIS = %.5f +- %.5f   BSDF-only = %.5f +- %.5f   rel diff = %.4f\n",
                scene_name.c_str(), mean[0], se[0], mean[1], se[1], (mean[0] - mean[1]) / mean[1]);
    // Pure statistical tolerance (4 combined standard errors, 16 seeds per estimator).
    double tol = 4 * std::sqrt(se[0] * se[0] + se[1] * se[1]);
    check_near(mean[0], mean[1], tol, scene_name + ": NEE+MIS agrees with BSDF-only sampling");
    check(se[0] < se[1] * 2, scene_name + ": NEE reduces (or does not blow up) variance");
}

void nee_compare(const std::string& scene_name, int W, int H, int spp_nee, int spp_bsdf) {
    Scene s;
    make_builtin_scene(scene_name, s);
    nee_compare_scene(s, scene_name, W, H, spp_nee, spp_bsdf);
}

// Several lights of different size, shape and power (exercises light selection).
Scene multi_light_scene() {
    Scene s;
    s.name = "multi-light";
    s.env.type = Environment::Type::Constant;
    s.env.color = Color(0.02);
    s.camera.lookfrom = Point3(0, 2, 6);
    s.camera.lookat = Point3(0, 0.5, 0);
    s.camera.vfov = 45;
    s.add_sphere(Point3(0, -1000, 0), 1000, std::make_shared<Lambertian>(Color(0.6)));
    s.add_sphere(Point3(-1, 0.6, 0), 0.6, std::make_shared<PBRMaterial>(Color(0.2, 0.5, 0.8), 0.0, 0.4));
    s.add_sphere(Point3(1, 0.6, 0), 0.6, std::make_shared<Metal>(Color(0.9, 0.7, 0.4), 0.5));
    s.add_sphere(Point3(-3, 3, 1), 0.5, std::make_shared<DiffuseLight>(Color(12, 10, 8)));
    s.add_sphere(Point3(3, 2, -1), 0.3, std::make_shared<DiffuseLight>(Color(5, 8, 20)));
    s.add_quad(Point3(-0.5, 4, -0.5), Vec3(1, 0, 0), Vec3(0, 0, 1), std::make_shared<DiffuseLight>(Color(6)));
    s.build();
    return s;
}

// A large, nearby light: light-sampling and BSDF-sampling pdfs are comparable, so MIS
// weights matter (a wrong weight shows up as a clear bias here).
Scene big_light_scene() {
    Scene s;
    s.name = "big-light";
    s.env.type = Environment::Type::Constant;
    s.env.color = Color(0);
    s.camera.lookfrom = Point3(0, 1.5, 5);
    s.camera.lookat = Point3(0, 0, 0);
    s.camera.vfov = 50;
    s.add_sphere(Point3(0, -1000, 0), 1000, std::make_shared<Lambertian>(Color(0.8)));
    s.add_sphere(Point3(1.8, 0.5, 0.5), 0.5, std::make_shared<PBRMaterial>(Color(0.8, 0.4, 0.2), 0.0, 0.6));
    s.add_sphere(Point3(0, 2.5, 0), 1.5, std::make_shared<DiffuseLight>(Color(2)));
    s.build();
    return s;
}

void test_nee_mis() {
    nee_compare("cornell", 48, 48, 32, 128);
    nee_compare("materials", 64, 36, 32, 128);
    nee_compare("roughness", 64, 36, 32, 128);
    Scene ml = multi_light_scene();
    check(ml.lights.size() == 3, "multi-light scene has 3 lights");
    nee_compare_scene(ml, "multi-light", 64, 36, 32, 128);
    nee_compare_scene(big_light_scene(), "big-light", 64, 36, 16, 64);
}

// ---------------------------------------------------------------------------
void test_render_sanity() {
    for (const auto& name : builtin_scene_names()) {
        Scene s;
        check(make_builtin_scene(name, s), "builtin scene " + name);
        const int W = 96, H = std::max(1, int(std::lround(W / s.aspect)));
        RenderSettings rs;
        rs.width = W; rs.height = H;
        Renderer r(s, rs, Camera(s.camera.lookfrom, s.camera.lookat, s.camera.vup, s.camera.vfov, double(W) / H,
                                 s.camera.aperture, s.camera.focus_dist));
        r.render_samples(16);
        size_t nonfinite = 0;
        double sum = 0, mn = 1e30, mx = -1e30;
        for (const auto& c : r.linear_image()) {
            if (!c.is_finite()) { ++nonfinite; continue; }
            double l = luminance(c);
            sum += l; mn = std::fmin(mn, l); mx = std::fmax(mx, l);
        }
        double mean = sum / (W * H);
        auto rgb = r.to_rgb8(ToneSettings{});
        int max8 = 0;
        for (auto v : rgb) max8 = std::max<int>(max8, v);
        std::printf("  %-10s %dx%d 16spp: mean=%.4f min=%.4f max=%.4f nonfinite=%zu discarded=%llu max8bit=%d\n",
                    name.c_str(), W, H, mean, mn, mx, nonfinite,
                    static_cast<unsigned long long>(r.discarded_samples()), max8);
        check(nonfinite == 0, name + ": no NaN/Inf pixels");
        check(r.discarded_samples() == 0, name + ": no NaN/Inf path samples");
        check(mean > 0.02, name + ": image is not black");
        check(max8 > 50, name + ": 8-bit output not black");
        if (name != "furnace") check(mx - mn > 0.05, name + ": image is not uniform");
    }
}

// ---------------------------------------------------------------------------
void test_scene_file() {
    Scene f, b;
    std::string err;
    std::string path = std::string(RT_SOURCE_DIR) + "/scenes/cornell.scene";
    bool ok = load_scene_file(path, f, err);
    check(ok, "load scenes/cornell.scene (" + err + ")");
    if (!ok) return;
    make_builtin_scene("cornell", b);
    check(f.objects.objects_.size() == b.objects.objects_.size(), "file scene object count matches builtin");
    check(f.lights.size() == 1, "file scene has one light");
    check_near(f.aspect, 1.0, 1e-12, "file scene aspect");
    // Same scene -> same image.
    double means[2];
    Scene* sc[2] = {&f, &b};
    for (int i = 0; i < 2; ++i) {
        RenderSettings rs;
        rs.width = 32; rs.height = 32;
        Renderer r(*sc[i], rs, Camera(sc[i]->camera.lookfrom, sc[i]->camera.lookat, sc[i]->camera.vup,
                                      sc[i]->camera.vfov, 1.0));
        r.render_samples(8);
        double s = 0;
        for (const auto& c : r.linear_image()) s += luminance(c);
        means[i] = s / (32 * 32);
    }
    check_near(means[0], means[1], 1e-9 * means[1], "file cornell renders identically to builtin cornell");

    // Every shipped .scene file parses.
    for (const char* n : {"cornell", "materials", "glass_and_gold"}) {
        Scene s;
        std::string e;
        check(load_scene_file(std::string(RT_SOURCE_DIR) + "/scenes/" + n + ".scene", s, e),
              std::string("parse scenes/") + n + ".scene " + e);
    }

    // Error reporting.
    Scene s;
    check(!parse_scene_text("material m lambertian 1 1 1\nfoo 1 2 3\n", s, err) && err.find("line 2") != std::string::npos,
          "unknown keyword reported with line number: " + err);
    check(!parse_scene_text("sphere 0 0 0 1 nomat\n", s, err) && err.find("unknown material") != std::string::npos,
          "unknown material reported: " + err);
    check(!parse_scene_text("material m metal 1 1\n", s, err), "missing parameter rejected");
    check(!parse_scene_text("# only a comment\n", s, err), "empty scene rejected");
    check(parse_scene_text("material m dielectric 1.5 0.9 1 0.9\nsphere 0 0 0 1 m\n", s, err), "tinted dielectric parses");
    check(!load_scene("no_such_scene_xyz", s, err), "unknown scene name/file rejected");
}

void test_determinism() {
    Scene s;
    make_builtin_scene("cornell", s);
    std::vector<Color> img[2];
    for (int i = 0; i < 2; ++i) {
        RenderSettings rs;
        rs.width = 40; rs.height = 40; rs.threads = (i == 0) ? 1 : 8;
        Renderer r(s, rs, Camera(s.camera.lookfrom, s.camera.lookat, s.camera.vup, s.camera.vfov, 1.0));
        r.render_samples(3);
        r.render_samples(2);  // progressive accumulation in two passes
        img[i] = r.linear_image();
    }
    bool same = img[0].size() == img[1].size();
    for (size_t i = 0; same && i < img[0].size(); ++i)
        if ((img[0][i] - img[1][i]).length() != 0) same = false;
    check(same, "1-thread and 8-thread renders are bit-identical");
}

int check_ppm(const std::string& path, int w, int h) {
    int W, H;
    std::vector<uint8_t> rgb;
    if (!read_ppm(path, W, H, rgb)) { std::cout << "FAIL: cannot read " << path << "\n"; return 1; }
    check(W == w && H == h, "image size");
    int mx = 0, mn = 255;
    double sum = 0;
    for (auto v : rgb) { mx = std::max<int>(mx, v); mn = std::min<int>(mn, v); sum += v; }
    std::printf("  %s: %dx%d min=%d max=%d mean=%.2f\n", path.c_str(), W, H, mn, mx, sum / rgb.size());
    check(mx > 50, "image not black");
    check(mx - mn > 50, "image not uniform");
    return g_failures ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::map<std::string, std::function<void()>> tests = {
        {"vector", test_vector},
        {"ray_sphere", test_ray_sphere},
        {"quad", test_quad},
        {"reflect_refract", test_reflect_refract},
        {"schlick", test_schlick},
        {"camera", test_camera},
        {"tonemap", test_tonemap},
        {"output_pipeline", test_output_pipeline},
        {"material_details", test_material_details},
        {"hollow_glass", test_hollow_glass},
        {"ggx", test_ggx},
        {"bsdf_consistency", test_bsdf_consistency},
        {"furnace", test_furnace},
        {"nee_mis", test_nee_mis},
        {"render_sanity", test_render_sanity},
        {"scene_file", test_scene_file},
        {"determinism", test_determinism},
    };
    if (argc >= 2 && std::string(argv[1]) == "check_ppm") {
        if (argc != 5) { std::cerr << "usage: rt_tests check_ppm FILE W H\n"; return 2; }
        int rc = check_ppm(argv[2], std::stoi(argv[3]), std::stoi(argv[4]));
        std::cout << (rc ? "FAILED" : "PASSED") << "\n";
        return rc;
    }
    std::string which = argc >= 2 ? argv[1] : "all";
    bool ran = false;
    for (auto& [name, fn] : tests) {
        if (which != "all" && which != name) continue;
        ran = true;
        int before = g_failures, before_checks = g_checks;
        std::cout << "[ RUN  ] " << name << "\n" << std::flush;
        fn();
        std::cout << (g_failures == before ? "[ PASS ] " : "[ FAIL ] ") << name << " (" << (g_checks - before_checks)
                  << " checks, " << (g_failures - before) << " failed)\n";
    }
    if (!ran) { std::cerr << "unknown test group '" << which << "'\n"; return 2; }
    std::cout << g_checks << " checks, " << g_failures << " failures\n";
    return g_failures ? 1 : 0;
}
