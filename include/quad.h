#ifndef QUAD_H
#define QUAD_H

#include <memory>

#include "hittable.h"
#include "sampling.h"

class Material;

// Parallelogram Q + a*u + b*v, a,b in [0,1]. Front face is the side cross(u,v) points to.
class Quad : public Hittable {
public:
    Quad(const Point3& Q, const Vec3& u, const Vec3& v, std::shared_ptr<Material> m)
        : Q_(Q), u_(u), v_(v), mat_(std::move(m)) {
        Vec3 n = cross(u, v);
        area_ = n.length();
        normal_ = n / area_;
        D_ = dot(normal_, Q);
        w_ = n / dot(n, n);
    }

    bool hit(const Ray& r, double t_min, double t_max, HitRecord& rec) const override {
        double denom = dot(normal_, r.direction());
        if (std::fabs(denom) < 1e-12) return false;
        double t = (D_ - dot(normal_, r.origin())) / denom;
        if (t < t_min || t > t_max) return false;
        Point3 p = r.at(t);
        Vec3 ph = p - Q_;
        double alpha = dot(w_, cross(ph, v_));
        double beta = dot(w_, cross(u_, ph));
        if (alpha < 0 || alpha > 1 || beta < 0 || beta > 1) return false;
        rec.t = t;
        rec.p = p;
        rec.set_face_normal(r, normal_);
        rec.mat = mat_.get();
        rec.object = this;
        return true;
    }

    AABB bounding_box() const override {
        AABB a(Q_, Q_ + u_ + v_);
        AABB b(Q_ + u_, Q_ + v_);
        return AABB::merge(a, b).padded();
    }

    double pdf_value(const Point3& origin, const Vec3& dir) const override {
        HitRecord rec;
        if (!hit(Ray(origin, dir), 1e-4, infinity, rec)) return 0.0;
        double dist2 = rec.t * rec.t * dir.length_squared();
        double cosine = std::fabs(dot(dir, rec.normal) / dir.length());
        if (cosine < 1e-9) return 0.0;
        return dist2 / (cosine * area_);
    }

    Vec3 random_direction(const Point3& origin, Rng& rng) const override {
        Point3 p = Q_ + rng.uniform() * u_ + rng.uniform() * v_;
        return p - origin;
    }

    double area() const { return area_; }

private:
    Point3 Q_;
    Vec3 u_, v_, w_, normal_;
    double D_ = 0, area_ = 0;
    std::shared_ptr<Material> mat_;
};

#endif // QUAD_H
