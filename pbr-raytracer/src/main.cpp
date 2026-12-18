// PBR path tracer: command-line front end (headless rendering) and an optional
// GLFW/OpenGL window that displays progressive accumulation.

#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "camera.h"
#include "image_io.h"
#include "renderer.h"
#include "scene_loader.h"

#ifdef RT_WITH_GUI
#include <GLFW/glfw3.h>
#endif

namespace {

struct Options {
    bool headless = false;
    bool help = false;
    bool list = false;
    std::string scene = "materials";
    int spp = -1;         // headless default 64, GUI default 4096 (cap)
    int width = -1;       // headless default 640, GUI default 640
    int height = -1;      // default derived from scene aspect
    int depth = -1;
    int threads = 0;
    uint64_t seed = 1;
    bool nee = true;
    double clamp = 0.0;
    double exposure = 1.0;
    ToneMap tonemap = ToneMap::ACES;
    std::string out = "render.png";
    int frames = -1;      // GUI: auto-exit after N frames
    std::string capture;  // GUI: save the GL framebuffer to this file on exit
    bool spp_given = false, width_given = false, height_given = false;
};

void print_usage() {
    std::cout <<
        "Usage: raytracer [options]\n"
        "  --headless            render without a window and write --out\n"
        "  --scene NAME|FILE     built-in scene name or path to a .scene file (default: materials)\n"
        "  --list-scenes         list built-in scenes\n"
        "  --spp N               samples per pixel (headless default 64; GUI: stop accumulating at N)\n"
        "  --width W --height H  image size (height defaults to width / scene aspect)\n"
        "  --depth D             max bounces (default: per scene)\n"
        "  --threads T           worker threads (default: all cores)\n"
        "  --seed S              RNG seed (default 1)\n"
        "  --no-nee              disable next-event estimation (pure BSDF sampling)\n"
        "  --clamp X             clamp per-sample radiance to X (biased firefly removal; default off)\n"
        "  --tonemap aces|reinhard|clamp   (default aces)\n"
        "  --exposure E          linear exposure multiplier (default 1)\n"
        "  --out FILE            output image, .png or .ppm (default render.png)\n"
        "  --frames N            GUI: exit automatically after N frames\n"
        "  --capture FILE        GUI: on exit, save the displayed OpenGL framebuffer to FILE (.png/.ppm)\n"
        "GUI controls: left-drag orbit, scroll zoom, WASD/QE move, 1-5 scenes, R reset view,\n"
        "              [ ] exposure, Space pause, P save PNG, Esc quit\n";
}

bool parse_args(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&](std::string& v) {
            if (i + 1 >= argc) { std::cerr << "missing value for " << a << "\n"; return false; }
            v = argv[++i];
            return true;
        };
        std::string v;
        try {
            if (a == "--headless") o.headless = true;
            else if (a == "--help" || a == "-h") o.help = true;
            else if (a == "--list-scenes") o.list = true;
            else if (a == "--no-nee") o.nee = false;
            else if (a == "--scene") { if (!next(v)) return false; o.scene = v; }
            else if (a == "--spp") { if (!next(v)) return false; o.spp = std::stoi(v); o.spp_given = true; }
            else if (a == "--width") { if (!next(v)) return false; o.width = std::stoi(v); o.width_given = true; }
            else if (a == "--height") { if (!next(v)) return false; o.height = std::stoi(v); o.height_given = true; }
            else if (a == "--depth") { if (!next(v)) return false; o.depth = std::stoi(v); }
            else if (a == "--threads") { if (!next(v)) return false; o.threads = std::stoi(v); }
            else if (a == "--seed") { if (!next(v)) return false; o.seed = std::stoull(v); }
            else if (a == "--clamp") { if (!next(v)) return false; o.clamp = std::stod(v); }
            else if (a == "--exposure") { if (!next(v)) return false; o.exposure = std::stod(v); }
            else if (a == "--out") { if (!next(v)) return false; o.out = v; }
            else if (a == "--frames") { if (!next(v)) return false; o.frames = std::stoi(v); }
            else if (a == "--capture") { if (!next(v)) return false; o.capture = v; }
            else if (a == "--tonemap") {
                if (!next(v)) return false;
                if (v == "aces") o.tonemap = ToneMap::ACES;
                else if (v == "reinhard") o.tonemap = ToneMap::Reinhard;
                else if (v == "clamp") o.tonemap = ToneMap::Clamp;
                else { std::cerr << "unknown tonemap '" << v << "'\n"; return false; }
            } else {
                std::cerr << "unknown option '" << a << "'\n";
                return false;
            }
        } catch (const std::exception&) {
            std::cerr << "invalid value for " << a << "\n";
            return false;
        }
    }
    // Validate before any rendering work is done.
    auto has_ext = [](const std::string& p, const std::string& e) {
        if (p.size() < e.size()) return false;
        std::string tail = p.substr(p.size() - e.size());
        for (auto& ch : tail) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return tail == e;
    };
    if (o.spp_given && o.spp <= 0) { std::cerr << "error: --spp must be a positive integer\n"; return false; }
    if (o.width_given && o.width <= 0) { std::cerr << "error: --width must be positive\n"; return false; }
    if (o.height_given && o.height <= 0) { std::cerr << "error: --height must be positive\n"; return false; }
    if (o.threads < 0) { std::cerr << "error: --threads must be >= 0\n"; return false; }
    if (!has_ext(o.out, ".png") && !has_ext(o.out, ".ppm")) {
        std::cerr << "error: --out must end in .png or .ppm (got '" << o.out << "')\n";
        return false;
    }
    if (!o.capture.empty() && !has_ext(o.capture, ".png") && !has_ext(o.capture, ".ppm")) {
        std::cerr << "error: --capture must end in .png or .ppm\n";
        return false;
    }
    return true;
}

Camera make_camera(const CameraSettings& c, double aspect) {
    return Camera(c.lookfrom, c.lookat, c.vup, c.vfov, aspect, c.aperture, c.focus_dist);
}

void image_size(const Options& o, const Scene& s, int& w, int& h) {
    w = o.width > 0 ? o.width : 640;
    h = o.height > 0 ? o.height : std::max(1, static_cast<int>(std::lround(w / s.aspect)));
}

RenderSettings render_settings(const Options& o, int w, int h) {
    RenderSettings rs;
    rs.width = w;
    rs.height = h;
    rs.max_depth = o.depth;
    rs.threads = o.threads;
    rs.seed = o.seed;
    rs.next_event_estimation = o.nee;
    rs.sample_clamp = o.clamp;
    return rs;
}

int run_headless(const Options& o) {
    Scene scene;
    std::string err;
    if (!load_scene(o.scene, scene, err)) {
        std::cerr << "error: " << err << "\n";
        return 2;
    }
    int w, h;
    image_size(o, scene, w, h);
    const int spp = o.spp > 0 ? o.spp : 64;
    Renderer r(scene, render_settings(o, w, h), make_camera(scene.camera, double(w) / h));

    std::cout << "scene=" << scene.name << " objects=" << scene.objects.objects_.size()
              << " lights=" << scene.lights.size() << " size=" << w << "x" << h << " spp=" << spp
              << " nee=" << (o.nee ? "on" : "off") << "\n";
    auto t0 = std::chrono::steady_clock::now();
    int chunk = std::max(1, spp / 8);
    while (r.samples() < spp) {
        r.render_samples(std::min(chunk, spp - r.samples()));
        std::cout << "  " << r.samples() << "/" << spp << " spp\n" << std::flush;
    }
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

    auto lin = r.linear_image();
    double mean = 0;
    size_t nonfinite = 0;
    for (const auto& c : lin) {
        if (!c.is_finite()) ++nonfinite;
        else mean += luminance(c);
    }
    mean /= lin.size();
    std::printf("time=%.2fs  mean_linear_luminance=%.5f  nonfinite_pixels=%zu  discarded_samples=%llu\n", secs,
                mean, nonfinite, static_cast<unsigned long long>(r.discarded_samples()));

    ToneSettings ts;
    ts.op = o.tonemap;
    ts.exposure = o.exposure;
    if (!write_image(o.out, w, h, r.to_rgb8(ts))) {
        std::cerr << "error: failed to write '" << o.out << "' (use .png or .ppm)\n";
        return 3;
    }
    std::cout << "wrote " << o.out << "\n";
    return 0;
}

#ifdef RT_WITH_GUI
// ---------------------------------------------------------------------------
// GUI: legacy OpenGL 1.1 (textured quad), which every Windows/Linux driver
// exposes without an extension loader.
struct Orbit {
    Point3 target;
    double yaw = 0, pitch = 0, dist = 1;

    void from(const CameraSettings& c) {
        target = c.lookat;
        Vec3 d = c.lookfrom - c.lookat;
        dist = d.length();
        pitch = std::asin(clamp(d.y() / dist, -1.0, 1.0));
        yaw = std::atan2(d.x(), d.z());
    }
    Point3 eye() const {
        return target + dist * Vec3(std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw));
    }
};

struct GuiState {
    Options opt;
    std::vector<std::string> scene_names;
    std::unique_ptr<Scene> scene;
    std::unique_ptr<Renderer> renderer;
    Orbit orbit;
    CameraSettings base_cam;
    int width = 0, height = 0;
    GLuint tex = 0;
    bool dragging = false, paused = false, dirty = false;
    double last_x = 0, last_y = 0;
    double exposure = 1.0;
    int save_counter = 0;
};

void apply_camera(GuiState& g) {
    CameraSettings c = g.base_cam;
    c.lookat = g.orbit.target;
    c.lookfrom = g.orbit.eye();
    c.focus_dist = 0;  // keep focus on the orbit target
    g.renderer->set_camera(make_camera(c, double(g.width) / g.height));
}

bool load_gui_scene(GuiState& g, const std::string& name) {
    auto s = std::make_unique<Scene>();
    std::string err;
    if (!load_scene(name, *s, err)) {
        std::cerr << "error: " << err << "\n";
        return false;
    }
    g.renderer.reset();
    g.scene = std::move(s);
    image_size(g.opt, *g.scene, g.width, g.height);
    g.base_cam = g.scene->camera;
    g.orbit.from(g.base_cam);
    g.renderer = std::make_unique<Renderer>(*g.scene, render_settings(g.opt, g.width, g.height),
                                            make_camera(g.base_cam, double(g.width) / g.height));
    apply_camera(g);
    glBindTexture(GL_TEXTURE_2D, g.tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, g.width, g.height, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
    return true;
}

bool save_framebuffer(GLFWwindow* win, const std::string& path) {
    int fw, fh;
    glfwGetFramebufferSize(win, &fw, &fh);
    std::vector<uint8_t> px(static_cast<size_t>(fw) * fh * 3), flipped(px.size());
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, fw, fh, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    for (int y = 0; y < fh; ++y)
        std::copy(px.begin() + size_t(fh - 1 - y) * fw * 3, px.begin() + size_t(fh - y) * fw * 3,
                  flipped.begin() + size_t(y) * fw * 3);
    return write_image(path, fw, fh, flipped);
}

int run_gui(const Options& o) {
    if (!glfwInit()) {
        std::cerr << "error: glfwInit failed (no display?). Use --headless.\n";
        return 4;
    }
    GuiState g;
    g.opt = o;
    g.exposure = o.exposure;
    g.scene_names = builtin_scene_names();

    GLFWwindow* win = glfwCreateWindow(1280, 720, "PBR Path Tracer", nullptr, nullptr);
    if (!win) {
        std::cerr << "error: failed to create window\n";
        glfwTerminate();
        return 4;
    }
    glfwMakeContextCurrent(win);
    glfwSwapInterval(0);
    glfwSetWindowUserPointer(win, &g);
    std::cout << "OpenGL: " << glGetString(GL_VERSION) << " (" << glGetString(GL_RENDERER) << ")\n";

    glGenTextures(1, &g.tex);
    glBindTexture(GL_TEXTURE_2D, g.tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    if (!load_gui_scene(g, o.scene)) {
        glfwTerminate();
        return 2;
    }

    glfwSetMouseButtonCallback(win, [](GLFWwindow* w, int button, int action, int) {
        auto& s = *static_cast<GuiState*>(glfwGetWindowUserPointer(w));
        if (button == GLFW_MOUSE_BUTTON_LEFT) {
            s.dragging = action == GLFW_PRESS;
            glfwGetCursorPos(w, &s.last_x, &s.last_y);
        }
    });
    glfwSetCursorPosCallback(win, [](GLFWwindow* w, double x, double y) {
        auto& s = *static_cast<GuiState*>(glfwGetWindowUserPointer(w));
        if (!s.dragging) return;
        s.orbit.yaw -= (x - s.last_x) * 0.005;
        s.orbit.pitch = clamp(s.orbit.pitch + (y - s.last_y) * 0.005, -1.5, 1.5);
        s.last_x = x;
        s.last_y = y;
        s.dirty = true;
    });
    glfwSetScrollCallback(win, [](GLFWwindow* w, double, double yoff) {
        auto& s = *static_cast<GuiState*>(glfwGetWindowUserPointer(w));
        s.orbit.dist = std::max(1e-3, s.orbit.dist * std::pow(0.9, yoff));
        s.dirty = true;
    });
    glfwSetKeyCallback(win, [](GLFWwindow* w, int key, int, int action, int) {
        if (action != GLFW_PRESS) return;
        auto& s = *static_cast<GuiState*>(glfwGetWindowUserPointer(w));
        if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(w, 1);
        else if (key >= GLFW_KEY_1 && key < GLFW_KEY_1 + static_cast<int>(s.scene_names.size()))
            load_gui_scene(s, s.scene_names[key - GLFW_KEY_1]);
        else if (key == GLFW_KEY_R) { s.orbit.from(s.base_cam); s.dirty = true; }
        else if (key == GLFW_KEY_SPACE) s.paused = !s.paused;
        else if (key == GLFW_KEY_LEFT_BRACKET) s.exposure /= 1.25;
        else if (key == GLFW_KEY_RIGHT_BRACKET) s.exposure *= 1.25;
        else if (key == GLFW_KEY_P) {
            ToneSettings ts;
            ts.op = s.opt.tonemap;
            ts.exposure = s.exposure;
            std::string path = "screenshot_" + s.scene->name + "_" + std::to_string(s.save_counter++) + ".png";
            if (write_image(path, s.width, s.height, s.renderer->to_rgb8(ts))) std::cout << "saved " << path << "\n";
        }
    });

    const int max_spp = o.spp > 0 ? o.spp : 4096;
    int frame = 0;
    std::vector<uint8_t> rgb;
    auto t_last = std::chrono::steady_clock::now();
    while (!glfwWindowShouldClose(win)) {
        glfwPollEvents();
        // Keyboard movement (held keys).
        {
            Vec3 fwd = g.orbit.target - g.orbit.eye();
            fwd = unit_vector(Vec3(fwd.x(), 0, fwd.z()));
            Vec3 right = unit_vector(cross(fwd, Vec3(0, 1, 0)));
            double step = g.orbit.dist * 0.02;
            Vec3 move(0);
            if (glfwGetKey(win, GLFW_KEY_W) == GLFW_PRESS) move += fwd;
            if (glfwGetKey(win, GLFW_KEY_S) == GLFW_PRESS) move -= fwd;
            if (glfwGetKey(win, GLFW_KEY_D) == GLFW_PRESS) move += right;
            if (glfwGetKey(win, GLFW_KEY_A) == GLFW_PRESS) move -= right;
            if (glfwGetKey(win, GLFW_KEY_E) == GLFW_PRESS) move += Vec3(0, 1, 0);
            if (glfwGetKey(win, GLFW_KEY_Q) == GLFW_PRESS) move -= Vec3(0, 1, 0);
            if (move.length_squared() > 0) { g.orbit.target += step * move; g.dirty = true; }
        }
        if (g.dirty) { apply_camera(g); g.dirty = false; }

        auto t0 = std::chrono::steady_clock::now();
        if (!g.paused && g.renderer->samples() < max_spp) g.renderer->render_samples(1);
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

        ToneSettings ts;
        ts.op = o.tonemap;
        ts.exposure = g.exposure;
        rgb = g.renderer->to_rgb8(ts);
        glBindTexture(GL_TEXTURE_2D, g.tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, g.width, g.height, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());

        // Letterboxed, aspect-correct quad.
        int fw, fh;
        glfwGetFramebufferSize(win, &fw, &fh);
        double img_aspect = double(g.width) / g.height;
        int vw = fw, vh = static_cast<int>(fw / img_aspect);
        if (vh > fh) { vh = fh; vw = static_cast<int>(fh * img_aspect); }
        glViewport(0, 0, fw, fh);
        glClearColor(0.08f, 0.08f, 0.08f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glViewport((fw - vw) / 2, (fh - vh) / 2, vw, vh);
        glEnable(GL_TEXTURE_2D);
        glBegin(GL_QUADS);
        glTexCoord2f(0, 1); glVertex2f(-1, -1);
        glTexCoord2f(1, 1); glVertex2f(1, -1);
        glTexCoord2f(1, 0); glVertex2f(1, 1);
        glTexCoord2f(0, 0); glVertex2f(-1, 1);
        glEnd();
        glDisable(GL_TEXTURE_2D);

        ++frame;
        bool last = o.frames > 0 && frame >= o.frames;
        if (last && !o.capture.empty()) {
            glFinish();
            if (save_framebuffer(win, o.capture)) std::cout << "captured framebuffer to " << o.capture << "\n";
            else std::cerr << "error: framebuffer capture failed\n";
        }
        glfwSwapBuffers(win);

        auto now = std::chrono::steady_clock::now();
        if (std::chrono::duration<double>(now - t_last).count() > 0.25 || last) {
            t_last = now;
            char title[256];
            std::snprintf(title, sizeof title, "PBR Path Tracer - %s - %d spp - %.0f ms/pass%s", g.scene->name.c_str(),
                          g.renderer->samples(), ms, g.paused ? " (paused)" : "");
            glfwSetWindowTitle(win, title);
        }
        if (last) {
            std::cout << "frames=" << frame << " scene=" << g.scene->name << " spp=" << g.renderer->samples()
                      << " discarded_samples=" << g.renderer->discarded_samples() << "\n";
            break;
        }
    }
    g.renderer.reset();
    glDeleteTextures(1, &g.tex);
    glfwDestroyWindow(win);
    glfwTerminate();
    return 0;
}
#endif

}  // namespace

int main(int argc, char** argv) {
    Options o;
    if (!parse_args(argc, argv, o)) {
        print_usage();
        return 1;
    }
    if (o.help) {
        print_usage();
        return 0;
    }
    if (o.list) {
        for (const auto& n : builtin_scene_names()) std::cout << n << "\n";
        return 0;
    }
#ifdef RT_WITH_GUI
    if (!o.headless) return run_gui(o);
#else
    if (!o.headless) std::cout << "(built without GUI support; rendering headless)\n";
#endif
    return run_headless(o);
}
