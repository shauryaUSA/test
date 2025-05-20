#ifndef HITTABLE_H
#define HITTABLE_H

#include "math/ray.h"
#include "math/vector.h" // For Point3, Vec3
#include <memory>       // For std::shared_ptr

// Forward declaration for Material class.
// This is sufficient for std::shared_ptr<Material> in HitRecord.
class Material; 

struct HitRecord {
    Point3 p;           // Intersection point
    Vec3 normal;        // Normal at the intersection point
    std::shared_ptr<Material> mat_ptr; // Pointer to the material of the hit object
    double t;           // Parameter along the ray where the intersection occurred
    bool front_face;    // True if the ray hits the front face of the object

    // Method to set the hit record's normal vector.
    // The 'outward_normal' is assumed to be unit length.
    inline void set_face_normal(const Ray& r, const Vec3& outward_normal) {
        front_face = dot(r.direction(), outward_normal) < 0;
        normal = front_face ? outward_normal : -outward_normal;
    }
};

class Hittable {
  public:
    virtual ~Hittable() = default;

    // Pure virtual function to check for ray-object intersection.
    // r: The incoming ray.
    // t_min, t_max: The interval of t values to consider for a valid hit.
    // rec: The HitRecord to store intersection details if a hit occurs.
    // Returns true if there is a hit within the [t_min, t_max] interval.
    virtual bool hit(const Ray& r, double t_min, double t_max, HitRecord& rec) const = 0;
};

#endif // HITTABLE_H
