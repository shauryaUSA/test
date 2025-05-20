#ifndef SPHERE_H
#define SPHERE_H

#include "hittable.h" // Provides Hittable, HitRecord, and forward declaration for Material
#include "material.h" // Provides the full definition of Material for std::shared_ptr

class Sphere : public Hittable {
public:
    Point3 center_;
    double radius_;
    std::shared_ptr<Material> mat_ptr_;

    Sphere(Point3 center, double radius, std::shared_ptr<Material> m)
        : center_(center), radius_(radius), mat_ptr_(m) {}

    virtual bool hit(const Ray& r, double t_min, double t_max, HitRecord& rec) const override {
        Vec3 oc = r.origin() - center_;
        auto a = r.direction().length_squared();
        auto half_b = dot(oc, r.direction());
        auto c = oc.length_squared() - radius_ * radius_;

        auto discriminant = half_b * half_b - a * c;
        if (discriminant < 0) {
            return false;
        }
        auto sqrtd = std::sqrt(discriminant);

        // Find the nearest root that lies in the acceptable range.
        auto root = (-half_b - sqrtd) / a;
        if (root < t_min || t_max < root) {
            root = (-half_b + sqrtd) / a;
            if (root < t_min || t_max < root) {
                return false;
            }
        }

        rec.t = root;
        rec.p = r.at(rec.t);
        Vec3 outward_normal = (rec.p - center_) / radius_;
        rec.set_face_normal(r, outward_normal);
        rec.mat_ptr = mat_ptr_; // Store the material of the sphere

        return true;
    }
};

#endif // SPHERE_H
