#ifndef SPHERE_H
#define SPHERE_H

#include <memory>

#include "hittable.h"
#include "sampling.h"

class Material;

class Sphere : public Hittable {
public:
    Point3 center_;
    double radius_;  // a negative radius flips the normals (hollow-glass trick)
    std::shared_ptr<Material> mat_ptr_;

    Sphere(Point3 center, double radius, std::shared_ptr<Material> m)
        : center_(center), radius_(radius), mat_ptr_(std::move(m)) {}

    bool hit(const Ray& r, double t_min, double t_max, HitRecord& rec) const override {
        Vec3 oc = r.origin() - center_;
        double a = r.direction().length_squared();
        double half_b = dot(oc, r.direction());
        double c = oc.length_squared() - radius_ * radius_;
        double discriminant = half_b * half_b - a * c;
        if (discriminant < 0) return false;
        double sqrtd = std::sqrt(discriminant);

        // Nearest root in range; if the near root is behind t_min (e.g. the ray
        // starts inside the sphere) take the far one.
        double root = (-half_b - sqrtd) / a;
        if (root < t_min || t_max < root) {
            root = (-half_b + sqrtd) / a;
            if (root < t_min || t_max < root) return false;
        }

        rec.t = root;
        rec.p = r.at(root);
        Vec3 outward_normal = (rec.p - center_) / radius_;
        rec.set_face_normal(r, outward_normal);
        rec.mat = mat_ptr_.get();
        rec.object = this;
        return true;
    }

    AABB bounding_box() const override {
        Vec3 rv(std::fabs(radius_));
        return AABB(center_ - rv, center_ + rv);
    }

    // Uniform sampling of the cone of directions subtended by the sphere.
    double pdf_value(const Point3& origin, const Vec3& dir) const override {
        HitRecord rec;
        if (!hit(Ray(origin, dir), 1e-4, infinity, rec)) return 0.0;
        double dist2 = (center_ - origin).length_squared();
        double r2 = radius_ * radius_;
        if (dist2 <= r2) return 0.0;  // origin inside the light: not sampled
        double cos_max = std::sqrt(1.0 - r2 / dist2);
        double solid_angle = 2.0 * pi * (1.0 - cos_max);
        return 1.0 / solid_angle;
    }

    Vec3 random_direction(const Point3& origin, Rng& rng) const override {
        Vec3 d = center_ - origin;
        double dist2 = d.length_squared();
        double r2 = radius_ * radius_;
        if (dist2 <= r2) return sample_uniform_sphere(rng);
        double cos_max = std::sqrt(1.0 - r2 / dist2);
        double z = 1.0 + rng.uniform() * (cos_max - 1.0);
        double phi = 2.0 * pi * rng.uniform();
        double s = std::sqrt(std::fmax(0.0, 1.0 - z * z));
        ONB onb(d / std::sqrt(dist2));
        return onb.to_world(Vec3(std::cos(phi) * s, std::sin(phi) * s, z));
    }
};

#endif // SPHERE_H
