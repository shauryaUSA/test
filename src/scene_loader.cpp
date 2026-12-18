#include "scene_loader.h"

#include <fstream>
#include <map>
#include <sstream>

namespace {

using MatPtr = std::shared_ptr<Material>;

void scene_materials(Scene& s) {
    s.name = "materials";
    s.aspect = 16.0 / 9.0;
    s.max_depth = 12;
    s.env.type = Environment::Type::Sky;
    s.env.horizon = Color(0.85, 0.85, 0.9) * 0.6;
    s.env.zenith = Color(0.35, 0.55, 0.95) * 0.6;
    s.camera.lookfrom = Point3(0, 1.4, 6.5);
    s.camera.lookat = Point3(0, 0.45, 0);
    s.camera.vfov = 28;

    s.add_sphere(Point3(0, -1000, 0), 1000, std::make_shared<Lambertian>(Color(0.45, 0.45, 0.45)));
    s.add_sphere(Point3(4, 7, 5), 1.0, std::make_shared<DiffuseLight>(Color(30, 27, 22)));

    const double y = 0.5, r = 0.5;
    s.add_sphere(Point3(-2.4, y, 0), r, std::make_shared<Lambertian>(Color(0.8, 0.15, 0.1)));
    s.add_sphere(Point3(-1.2, y, 0), r, std::make_shared<PBRMaterial>(Color(0.1, 0.3, 0.85), 0.0, 0.3));
    s.add_sphere(Point3(0.0, y, 0), r, std::make_shared<Dielectric>(1.5));
    s.add_sphere(Point3(1.2, y, 0), r, std::make_shared<Metal>(Color(1.0, 0.78, 0.34), 0.3));
    s.add_sphere(Point3(2.4, y, 0), r, std::make_shared<Metal>(Color(0.95, 0.95, 0.95), 0.0));
}

void scene_cornell(Scene& s) {
    s.name = "cornell";
    s.aspect = 1.0;
    s.max_depth = 16;
    s.env.type = Environment::Type::Constant;
    s.env.color = Color(0);
    s.camera.lookfrom = Point3(278, 278, -800);
    s.camera.lookat = Point3(278, 278, 0);
    s.camera.vfov = 40;

    auto red = std::make_shared<Lambertian>(Color(.65, .05, .05));
    auto white = std::make_shared<Lambertian>(Color(.73, .73, .73));
    auto green = std::make_shared<Lambertian>(Color(.12, .45, .15));
    auto light = std::make_shared<DiffuseLight>(Color(15, 15, 15));

    s.add_quad(Point3(555, 0, 0), Vec3(0, 555, 0), Vec3(0, 0, 555), red);    // x=555 appears on the left
    s.add_quad(Point3(0, 0, 0), Vec3(0, 555, 0), Vec3(0, 0, 555), green);
    s.add_quad(Point3(343, 554, 332), Vec3(-130, 0, 0), Vec3(0, 0, -105), light);  // faces down
    s.add_quad(Point3(0, 0, 0), Vec3(555, 0, 0), Vec3(0, 0, 555), white);
    s.add_quad(Point3(555, 555, 555), Vec3(-555, 0, 0), Vec3(0, 0, -555), white);
    s.add_quad(Point3(0, 0, 555), Vec3(555, 0, 0), Vec3(0, 555, 0), white);

    s.add_sphere(Point3(185, 100, 200), 100, std::make_shared<Dielectric>(1.5));
    s.add_sphere(Point3(380, 120, 380), 120, std::make_shared<Metal>(Color(0.91, 0.92, 0.92), 0.2));
}

void scene_random(Scene& s) {
    s.name = "random";
    s.aspect = 16.0 / 9.0;
    s.max_depth = 10;
    s.env.type = Environment::Type::Sky;
    s.env.horizon = Color(1, 1, 1);
    s.env.zenith = Color(0.5, 0.7, 1.0);
    s.camera.lookfrom = Point3(13, 2, 3);
    s.camera.lookat = Point3(0, 0, 0);
    s.camera.vfov = 20;
    s.camera.aperture = 0.1;
    s.camera.focus_dist = 10.0;

    Rng rng(42);
    s.add_sphere(Point3(0, -1000, 0), 1000, std::make_shared<Lambertian>(Color(0.5, 0.5, 0.5)));
    for (int a = -11; a < 11; ++a) {
        for (int b = -11; b < 11; ++b) {
            double choose = rng.uniform();
            Point3 center(a + 0.9 * rng.uniform(), 0.2, b + 0.9 * rng.uniform());
            if ((center - Point3(4, 0.2, 0)).length() <= 0.9) continue;
            MatPtr m;
            if (choose < 0.6) {
                Color albedo(rng.uniform() * rng.uniform(), rng.uniform() * rng.uniform(), rng.uniform() * rng.uniform());
                m = std::make_shared<Lambertian>(albedo);
            } else if (choose < 0.75) {
                Color base(rng.uniform(), rng.uniform(), rng.uniform());
                m = std::make_shared<PBRMaterial>(base, 0.0, rng.uniform(0.1, 0.6));
            } else if (choose < 0.9) {
                Color albedo(rng.uniform(0.5, 1), rng.uniform(0.5, 1), rng.uniform(0.5, 1));
                m = std::make_shared<Metal>(albedo, rng.uniform(0, 0.5));
            } else {
                m = std::make_shared<Dielectric>(1.5);
            }
            s.add_sphere(center, 0.2, m);
        }
    }
    s.add_sphere(Point3(0, 1, 0), 1.0, std::make_shared<Dielectric>(1.5));
    s.add_sphere(Point3(-4, 1, 0), 1.0, std::make_shared<Lambertian>(Color(0.4, 0.2, 0.1)));
    s.add_sphere(Point3(4, 1, 0), 1.0, std::make_shared<Metal>(Color(0.7, 0.6, 0.5), 0.0));
}

void scene_roughness(Scene& s) {
    s.name = "roughness";
    s.aspect = 16.0 / 9.0;
    s.max_depth = 12;
    s.env.type = Environment::Type::Sky;
    s.env.horizon = Color(0.8, 0.8, 0.85) * 0.5;
    s.env.zenith = Color(0.3, 0.45, 0.8) * 0.5;
    s.camera.lookfrom = Point3(0, 1.0, 9);
    s.camera.lookat = Point3(0, 1.0, 0);
    s.camera.vfov = 26;

    s.add_sphere(Point3(0, -1000, 0), 1000, std::make_shared<Lambertian>(Color(0.4, 0.4, 0.4)));
    s.add_sphere(Point3(-3, 6, 6), 1.0, std::make_shared<DiffuseLight>(Color(25, 25, 25)));
    const double rough[6] = {0.0, 0.1, 0.25, 0.45, 0.7, 1.0};
    for (int i = 0; i < 6; ++i) {
        double x = -2.75 + 1.1 * i;
        // top row: GGX conductor (gold); bottom row: metallic/roughness dielectric (red plastic)
        s.add_sphere(Point3(x, 1.65, 0), 0.45, std::make_shared<Metal>(Color(1.0, 0.78, 0.34), rough[i]));
        s.add_sphere(Point3(x, 0.45, 0), 0.45, std::make_shared<PBRMaterial>(Color(0.75, 0.08, 0.06), 0.0, rough[i]));
    }
}

void scene_furnace(Scene& s) {
    s.name = "furnace";
    s.aspect = 1.0;
    s.max_depth = 64;
    s.env.type = Environment::Type::Constant;
    s.env.color = Color(0.5, 0.5, 0.5);
    s.camera.lookfrom = Point3(0, 0, 4);
    s.camera.lookat = Point3(0, 0, 0);
    s.camera.vfov = 40;
    s.add_sphere(Point3(0, 0, 0), 1.0, std::make_shared<Lambertian>(Color(1, 1, 1)));
}

// ---------------------------------------------------------------------------
std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

struct LineReader {
    std::istringstream in;
    bool ok = true;
    explicit LineReader(const std::string& line) : in(line) {}
    double num() {
        double v = 0;
        if (!(in >> v)) ok = false;
        return v;
    }
    Vec3 vec() { double a = num(), b = num(), c = num(); return Vec3(a, b, c); }
    std::string word() {
        std::string w;
        if (!(in >> w)) ok = false;
        return w;
    }
    bool try_word(std::string& w) { return static_cast<bool>(in >> w); }
};

}  // namespace

std::vector<std::string> builtin_scene_names() {
    return {"materials", "cornell", "random", "roughness", "furnace"};
}

bool make_builtin_scene(const std::string& name, Scene& out) {
    out = Scene();
    if (name == "materials") scene_materials(out);
    else if (name == "cornell") scene_cornell(out);
    else if (name == "random") scene_random(out);
    else if (name == "roughness") scene_roughness(out);
    else if (name == "furnace") scene_furnace(out);
    else return false;
    out.build();
    return true;
}

bool parse_scene_text(const std::string& text, Scene& out, std::string& error) {
    out = Scene();
    out.name = "file";
    std::map<std::string, MatPtr> mats;
    std::istringstream all(text);
    std::string raw;
    int lineno = 0;
    auto fail = [&](const std::string& msg) {
        error = "line " + std::to_string(lineno) + ": " + msg;
        return false;
    };
    auto get_mat = [&](const std::string& n, MatPtr& m) {
        auto it = mats.find(n);
        if (it == mats.end()) return false;
        m = it->second;
        return true;
    };

    while (std::getline(all, raw)) {
        ++lineno;
        std::string line = trim(raw.substr(0, raw.find('#')));
        if (line.empty()) continue;
        LineReader r(line);
        std::string kw = r.word();
        if (kw == "name") {
            out.name = r.word();
        } else if (kw == "aspect") {
            double w = r.num(), h = r.num();
            if (!r.ok || w <= 0 || h <= 0) return fail("aspect expects two positive numbers");
            out.aspect = w / h;
        } else if (kw == "depth") {
            double d = r.num();
            if (!r.ok || d < 1) return fail("depth expects a positive integer");
            out.max_depth = static_cast<int>(d);
        } else if (kw == "camera") {
            std::string key;
            while (r.try_word(key)) {
                if (key == "lookfrom") out.camera.lookfrom = r.vec();
                else if (key == "lookat") out.camera.lookat = r.vec();
                else if (key == "vup") out.camera.vup = r.vec();
                else if (key == "vfov") out.camera.vfov = r.num();
                else if (key == "aperture") out.camera.aperture = r.num();
                else if (key == "focus") out.camera.focus_dist = r.num();
                else return fail("unknown camera key '" + key + "'");
                if (!r.ok) return fail("bad value for camera key '" + key + "'");
            }
        } else if (kw == "background") {
            std::string type = r.word();
            if (type == "constant") {
                out.env.type = Environment::Type::Constant;
                out.env.color = r.vec();
            } else if (type == "sky") {
                out.env.type = Environment::Type::Sky;
                out.env.horizon = r.vec();
                out.env.zenith = r.vec();
            } else {
                return fail("background must be 'constant' or 'sky'");
            }
            if (!r.ok) return fail("bad background values");
        } else if (kw == "material") {
            std::string mname = r.word(), type = r.word();
            if (!r.ok) return fail("material expects: material <name> <type> ...");
            MatPtr m;
            if (type == "lambertian") {
                Color c = r.vec();
                m = std::make_shared<Lambertian>(c);
            } else if (type == "metal") {
                Color c = r.vec();
                double rough = r.num();
                m = std::make_shared<Metal>(c, rough);
            } else if (type == "dielectric") {
                double ior = r.num();
                Color tint(1.0);
                std::string t0;
                if (r.try_word(t0)) {
                    double g = r.num(), b = r.num();
                    try { tint = Color(std::stod(t0), g, b); } catch (...) { r.ok = false; }
                }
                m = std::make_shared<Dielectric>(ior, tint);
            } else if (type == "pbr") {
                Color c = r.vec();
                double metallic = r.num(), rough = r.num();
                m = std::make_shared<PBRMaterial>(c, metallic, rough);
            } else if (type == "emissive") {
                Color c = r.vec();
                std::string opt;
                bool two = r.try_word(opt) && opt == "twosided";
                m = std::make_shared<DiffuseLight>(c, two);
            } else {
                return fail("unknown material type '" + type + "'");
            }
            if (!r.ok) return fail("bad parameters for material '" + mname + "'");
            mats[mname] = m;
        } else if (kw == "sphere") {
            Point3 c = r.vec();
            double rad = r.num();
            std::string mname = r.word();
            if (!r.ok) return fail("sphere expects: sphere x y z radius material");
            MatPtr m;
            if (!get_mat(mname, m)) return fail("unknown material '" + mname + "'");
            out.add_sphere(c, rad, m);
        } else if (kw == "quad") {
            Point3 Q = r.vec();
            Vec3 u = r.vec(), v = r.vec();
            std::string mname = r.word();
            if (!r.ok) return fail("quad expects: quad qx qy qz ux uy uz vx vy vz material");
            if (cross(u, v).length_squared() <= 0) return fail("degenerate quad");
            MatPtr m;
            if (!get_mat(mname, m)) return fail("unknown material '" + mname + "'");
            out.add_quad(Q, u, v, m);
        } else {
            return fail("unknown keyword '" + kw + "'");
        }
    }
    if (out.objects.objects_.empty()) {
        error = "scene contains no objects";
        return false;
    }
    out.build();
    return true;
}

bool load_scene_file(const std::string& path, Scene& out, std::string& error) {
    std::ifstream f(path);
    if (!f) {
        error = "cannot open scene file '" + path + "'";
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    if (!parse_scene_text(ss.str(), out, error)) {
        error = path + ": " + error;
        return false;
    }
    return true;
}

bool load_scene(const std::string& name_or_path, Scene& out, std::string& error) {
    if (make_builtin_scene(name_or_path, out)) return true;
    return load_scene_file(name_or_path, out, error);
}
