#ifndef RENDERER_H
#define RENDERER_H

#include <atomic>
#include <cstdint>
#include <vector>

#include "camera.h"
#include "scene.h"

enum class ToneMap { Clamp, Reinhard, ACES };

struct RenderSettings {
    int width = 640;
    int height = 360;
    int max_depth = -1;          // -1: use scene default
    int threads = 0;             // 0: hardware concurrency
    uint64_t seed = 1;
    bool next_event_estimation = true;
    double sample_clamp = 0.0;   // >0 clamps per-sample radiance (biased firefly suppression); 0 = off
};

struct ToneSettings {
    ToneMap op = ToneMap::ACES;
    double exposure = 1.0;       // linear multiplier before tone mapping
    bool srgb = true;            // apply the sRGB transfer function
};

// Path-trace a single camera ray (exposed for tests).
Color trace_path(const Scene& scene, Ray ray, Rng& rng, int max_depth, bool nee);

// Progressive multithreaded path tracer with a floating-point accumulation buffer.
class Renderer {
public:
    Renderer(const Scene& scene, const RenderSettings& rs, const Camera& cam);

    // Add `spp` samples per pixel to the accumulation buffer (blocking, multithreaded).
    void render_samples(int spp);
    void reset();
    void set_camera(const Camera& cam) { camera_ = cam; reset(); }

    int samples() const { return samples_; }
    int width() const { return rs_.width; }
    int height() const { return rs_.height; }
    // Number of non-finite path samples that were discarded (should be 0).
    uint64_t discarded_samples() const { return discarded_.load(); }

    // Mean linear radiance of pixel (x, y), y=0 is the top row.
    Color pixel(int x, int y) const;
    // Linear radiance image (row-major, top row first).
    std::vector<Color> linear_image() const;
    // Tone-mapped 8-bit RGB image (row-major, top row first).
    std::vector<uint8_t> to_rgb8(const ToneSettings& ts) const;

private:
    const Scene& scene_;
    RenderSettings rs_;
    Camera camera_;
    std::vector<Color> accum_;
    int samples_ = 0;
    std::atomic<uint64_t> discarded_{0};
};

Color tonemap(const Color& linear, const ToneSettings& ts);
double linear_to_srgb(double x);

#endif // RENDERER_H
