#ifndef AABB_H
#define AABB_H

#include "math/ray.h"
#include "utils.h"

struct AABB {
    Point3 lo{infinity, infinity, infinity};
    Point3 hi{-infinity, -infinity, -infinity};

    AABB() = default;
    AABB(const Point3& a, const Point3& b)
        : lo(std::fmin(a.x(), b.x()), std::fmin(a.y(), b.y()), std::fmin(a.z(), b.z())),
          hi(std::fmax(a.x(), b.x()), std::fmax(a.y(), b.y()), std::fmax(a.z(), b.z())) {}

    static AABB merge(const AABB& a, const AABB& b) {
        AABB r;
        for (int i = 0; i < 3; ++i) {
            r.lo[i] = std::fmin(a.lo[i], b.lo[i]);
            r.hi[i] = std::fmax(a.hi[i], b.hi[i]);
        }
        return r;
    }

    // Make sure no side is degenerate (planar quads).
    AABB padded(double delta = 1e-4) const {
        AABB r = *this;
        for (int i = 0; i < 3; ++i)
            if (r.hi[i] - r.lo[i] < delta) { r.lo[i] -= delta / 2; r.hi[i] += delta / 2; }
        return r;
    }

    Point3 centroid() const { return 0.5 * (lo + hi); }

    int longest_axis() const {
        Vec3 d = hi - lo;
        if (d.x() > d.y() && d.x() > d.z()) return 0;
        return d.y() > d.z() ? 1 : 2;
    }

    bool hit(const Ray& r, const Vec3& inv_dir, double t_min, double t_max) const {
        for (int a = 0; a < 3; ++a) {
            double t0 = (lo[a] - r.orig[a]) * inv_dir[a];
            double t1 = (hi[a] - r.orig[a]) * inv_dir[a];
            if (inv_dir[a] < 0) std::swap(t0, t1);
            t_min = t0 > t_min ? t0 : t_min;
            t_max = t1 < t_max ? t1 : t_max;
            if (t_max < t_min) return false;
        }
        return true;
    }
};

#endif // AABB_H
