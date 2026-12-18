#include "renderer.h"

#include <algorithm>
#include <thread>

namespace {

constexpr double kRayEps = 1e-4;

inline double power_heuristic(double a, double b) {
    double a2 = a * a, b2 = b * b;
    return (a2 + b2) > 0 ? a2 / (a2 + b2) : 0.0;
}

}  // namespace

// Unidirectional path tracer with next-event estimation (light sampling) and
// multiple importance sampling (power heuristic) between light and BSDF sampling.
// max_depth = maximum number of scattering events.
Color trace_path(const Scene& scene, Ray ray, Rng& rng, int max_depth, bool nee) {
    Color L(0), beta(1);
    bool prev_delta = true;
    double prev_pdf = 0;
    Point3 prev_p;
    nee = nee && !scene.lights.empty();
    const double n_lights = static_cast<double>(scene.lights.size());

    for (int depth = 0;; ++depth) {
        HitRecord rec;
        if (!scene.hit(ray, kRayEps, infinity, rec)) {
            L += beta * scene.env.eval(ray.direction());
            break;
        }
        const Material& m = *rec.mat;
        const Vec3 wo = -ray.direction();

        // Emission hit by BSDF sampling (or camera ray).
        if (m.is_emissive()) {
            Color Le = m.emitted(rec);
            if (Le.max_component() > 0) {
                if (!nee || prev_delta) {
                    L += beta * Le;
                } else {
                    double pl = rec.object->pdf_value(prev_p, ray.direction()) / n_lights;
                    L += beta * Le * power_heuristic(prev_pdf, pl);
                }
            }
        }
        if (depth >= max_depth) break;

        // Next-event estimation: sample one light uniformly, then a direction towards it.
        if (nee && m.has_non_delta()) {
            size_t idx = std::min(static_cast<size_t>(rng.uniform() * n_lights), scene.lights.size() - 1);
            const Hittable* light = scene.lights[idx].get();
            Vec3 d = light->random_direction(rec.p, rng);
            if (d.length_squared() > 0) {
                d = unit_vector(d);
                double pl = light->pdf_value(rec.p, d) / n_lights;
                if (pl > 0) {
                    Color f = m.eval(wo, d, rec);
                    if (f.max_component() > 0) {
                        HitRecord srec;
                        if (scene.hit(Ray(rec.p, d), kRayEps, infinity, srec) && srec.object == light) {
                            Color Le = srec.mat->emitted(srec);
                            double pb = m.pdf(wo, d, rec);
                            L += beta * f * Le * (power_heuristic(pl, pb) / pl);
                        }
                    }
                }
            }
        }

        BsdfSample s;
        if (!m.sample(wo, rec, rng, s)) break;
        beta *= s.weight;
        if (beta.max_component() <= 0) break;
        prev_delta = s.is_delta;
        prev_pdf = s.pdf;
        prev_p = rec.p;
        ray = Ray(rec.p, unit_vector(s.wi));

        // Russian roulette (unbiased path termination).
        if (depth >= 3) {
            double q = std::max(0.05, 1.0 - beta.max_component());
            if (rng.uniform() < q) break;
            beta /= (1.0 - q);
        }
    }
    return L;
}

Renderer::Renderer(const Scene& scene, const RenderSettings& rs, const Camera& cam)
    : scene_(scene), rs_(rs), camera_(cam), accum_(static_cast<size_t>(rs.width) * rs.height, Color(0)) {}

void Renderer::reset() {
    std::fill(accum_.begin(), accum_.end(), Color(0));
    samples_ = 0;
    discarded_ = 0;
}

void Renderer::render_samples(int spp) {
    if (spp <= 0) return;
    const int W = rs_.width, H = rs_.height;
    const int depth = rs_.max_depth >= 0 ? rs_.max_depth : scene_.max_depth;
    const int first_sample = samples_;
    int nthreads = rs_.threads > 0 ? rs_.threads : static_cast<int>(std::thread::hardware_concurrency());
    nthreads = std::max(1, std::min(nthreads, H));

    std::atomic<int> next_row{0};
    auto worker = [&]() {
        uint64_t local_discarded = 0;
        for (int y; (y = next_row.fetch_add(1)) < H;) {
            for (int x = 0; x < W; ++x) {
                const uint64_t pix = static_cast<uint64_t>(y) * W + x;
                Color sum(0);
                for (int s = first_sample; s < first_sample + spp; ++s) {
                    Rng rng(hash64(rs_.seed * 0x9E3779B97F4A7C15ULL ^ hash64(pix)), hash64(static_cast<uint64_t>(s)));
                    double u = (x + rng.uniform()) / W;
                    double v = 1.0 - (y + rng.uniform()) / H;
                    Color c = trace_path(scene_, camera_.get_ray(u, v, rng), rng, depth, rs_.next_event_estimation);
                    if (!c.is_finite()) { ++local_discarded; continue; }
                    if (rs_.sample_clamp > 0) {
                        double mx = c.max_component();
                        if (mx > rs_.sample_clamp) c *= rs_.sample_clamp / mx;
                    }
                    sum += c;
                }
                accum_[pix] += sum;
            }
        }
        discarded_ += local_discarded;
    };

    std::vector<std::thread> pool;
    for (int i = 1; i < nthreads; ++i) pool.emplace_back(worker);
    worker();
    for (auto& t : pool) t.join();
    samples_ += spp;
}

Color Renderer::pixel(int x, int y) const {
    if (samples_ == 0) return Color(0);
    return accum_[static_cast<size_t>(y) * rs_.width + x] / static_cast<double>(samples_);
}

std::vector<Color> Renderer::linear_image() const {
    std::vector<Color> out(accum_.size());
    double inv = samples_ > 0 ? 1.0 / samples_ : 0.0;
    for (size_t i = 0; i < accum_.size(); ++i) out[i] = accum_[i] * inv;
    return out;
}

double linear_to_srgb(double x) {
    x = clamp(x, 0.0, 1.0);
    return x <= 0.0031308 ? 12.92 * x : 1.055 * std::pow(x, 1.0 / 2.4) - 0.055;
}

Color tonemap(const Color& linear, const ToneSettings& ts) {
    Color c = linear * ts.exposure;
    for (int i = 0; i < 3; ++i) {
        double x = std::max(0.0, c[i]);
        switch (ts.op) {
            case ToneMap::Clamp: break;
            case ToneMap::Reinhard: x = x / (1.0 + x); break;
            case ToneMap::ACES:  // Narkowicz 2015 fit
                x = (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
                break;
        }
        x = clamp(x, 0.0, 1.0);
        c[i] = ts.srgb ? linear_to_srgb(x) : x;
    }
    return c;
}

std::vector<uint8_t> Renderer::to_rgb8(const ToneSettings& ts) const {
    std::vector<uint8_t> out(accum_.size() * 3);
    double inv = samples_ > 0 ? 1.0 / samples_ : 0.0;
    for (size_t i = 0; i < accum_.size(); ++i) {
        Color c = tonemap(accum_[i] * inv, ts);
        for (int k = 0; k < 3; ++k) out[i * 3 + k] = static_cast<uint8_t>(std::lround(c[k] * 255.0));
    }
    return out;
}
