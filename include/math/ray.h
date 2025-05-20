#ifndef RAY_H
#define RAY_H

#include "vector.h" // Assuming vector.h is in the same include/math directory or accessible via include paths

class Ray {
public:
    Point3 orig; // Origin of the ray
    Vec3 dir;    // Direction of the ray

    // Default constructor: initializes origin and direction to zero vectors
    Ray() : orig(), dir() {}

    // Constructor taking an origin and a direction
    Ray(const Point3& origin, const Vec3& direction)
        : orig(origin), dir(direction) {}

    // Getter for the origin of the ray
    Point3 origin() const { return orig; }

    // Getter for the direction of the ray
    Vec3 direction() const { return dir; }

    // Calculates the point along the ray at parameter t
    // P(t) = A + t*b, where A is the origin and b is the direction
    Point3 at(double t) const {
        return orig + t * dir;
    }
};

#endif // RAY_H
