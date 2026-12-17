#ifndef SCENE_H
#define SCENE_H

#include <memory>
#include <string>
#include <vector>

#include "bvh.h"
#include "hittable_list.h"
#include "material.h"
#include "quad.h"
#include "sphere.h"

// Radiance arriving from rays that escape the scene.
struct Environment {
    enum class Type { Constant, Sky } type = Type::Constant;
    Color color{0, 0, 0};       // Constant
    Color horizon{1, 1, 1};     // Sky: gradient horizon -> zenith (below horizon = horizon)
    Color zenith{0.5, 0.7, 1.0};

    Color eval(const Vec3& unit_dir) const {
        if (type == Type::Constant) return color;
        double t = clamp(unit_dir.y(), 0.0, 1.0);
        return (1.0 - t) * horizon + t * zenith;
    }
};

struct CameraSettings {
    Point3 lookfrom{0, 0, 1};
    Point3 lookat{0, 0, 0};
    Vec3 vup{0, 1, 0};
    double vfov = 40.0;
    double aperture = 0.0;
    double focus_dist = 0.0;  // 0 = distance lookfrom->lookat
};

class Scene {
public:
    std::string name;
    HittableList objects;                          // all primitives
    std::vector<std::shared_ptr<Hittable>> lights; // emissive primitives (subset of objects)
    Environment env;
    CameraSettings camera;
    double aspect = 16.0 / 9.0;  // default image aspect for this scene
    int max_depth = 12;

    void add(const std::shared_ptr<Hittable>& obj, const Material& mat) {
        objects.add(obj);
        if (mat.is_emissive()) lights.push_back(obj);
        built_ = false;
    }
    void add_sphere(const Point3& c, double r, const std::shared_ptr<Material>& m) {
        add(std::make_shared<Sphere>(c, r, m), *m);
    }
    void add_quad(const Point3& Q, const Vec3& u, const Vec3& v, const std::shared_ptr<Material>& m) {
        add(std::make_shared<Quad>(Q, u, v, m), *m);
    }

    // Build the acceleration structure. Must be called before rendering.
    void build() {
        if (objects.objects_.empty()) bvh_.reset();
        else bvh_ = std::make_shared<BVHNode>(objects.objects_);
        built_ = true;
    }
    bool built() const { return built_; }

    bool hit(const Ray& r, double t_min, double t_max, HitRecord& rec) const {
        return bvh_ ? bvh_->hit(r, t_min, t_max, rec) : false;
    }

private:
    std::shared_ptr<Hittable> bvh_;
    bool built_ = false;
};

#endif // SCENE_H
