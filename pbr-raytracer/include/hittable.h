#ifndef HITTABLE_H
#define HITTABLE_H

#include "aabb.h"
#include "math/ray.h"
#include "math/vector.h"
#include "rng.h"

class Material;
class Hittable;

struct HitRecord {
    Point3 p;                          // intersection point
    Vec3 normal;                       // unit normal, always facing against the incoming ray
    const Material* mat = nullptr;     // material of the hit primitive (non-owning)
    const Hittable* object = nullptr;  // primitive that was hit (used for light MIS)
    double t = 0;                      // ray parameter
    bool front_face = true;            // true if the ray hit the outside

    void set_face_normal(const Ray& r, const Vec3& outward_normal) {
        front_face = dot(r.direction(), outward_normal) < 0;
        normal = front_face ? outward_normal : -outward_normal;
    }
};

class Hittable {
public:
    virtual ~Hittable() = default;
    virtual bool hit(const Ray& r, double t_min, double t_max, HitRecord& rec) const = 0;
    virtual AABB bounding_box() const = 0;

    // Light-sampling interface (only meaningful for emissive primitives):
    // solid-angle pdf of direction `dir` from `origin` when sampling this shape,
    // and a direction sampled with that pdf.
    virtual double pdf_value(const Point3& /*origin*/, const Vec3& /*dir*/) const { return 0.0; }
    virtual Vec3 random_direction(const Point3& /*origin*/, Rng& /*rng*/) const { return Vec3(1, 0, 0); }
};

#endif // HITTABLE_H
