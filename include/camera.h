#ifndef CAMERA_H
#define CAMERA_H

#include "math/vector.h"
#include "utils.h" // For random_double, pi

// Helper function for random point in unit disk (can be in anonymous namespace or static private)
namespace { // Anonymous namespace to limit scope to this file
    inline Vec3 random_in_unit_disk() {
        while (true) {
            auto p = Vec3(random_double(-1, 1), random_double(-1, 1), 0);
            if (p.length_squared() < 1) {
                return p;
            }
        }
    }
}

class Camera {
private:
    Point3 origin_;
    Point3 lower_left_corner_;
    Vec3 horizontal_;
    Vec3 vertical_;
    Vec3 u_, v_, w_; // Orthonormal basis for camera orientation
    double lens_radius_;

public:
    Camera(Point3 lookfrom, Point3 lookat, Vec3 vup, double vfov_degrees, 
           double aspect_ratio, double aperture, double focus_dist) {
        
        auto theta = vfov_degrees * pi / 180.0; // Convert vfov to radians
        auto h = std::tan(theta / 2.0);
        auto viewport_height = 2.0 * h;
        auto viewport_width = aspect_ratio * viewport_height;

        w_ = unit_vector(lookfrom - lookat);
        u_ = unit_vector(cross(vup, w_));
        v_ = cross(w_, u_);

        origin_ = lookfrom;
        horizontal_ = focus_dist * viewport_width * u_;
        vertical_ = focus_dist * viewport_height * v_;
        lower_left_corner_ = origin_ - horizontal_ / 2.0 - vertical_ / 2.0 - focus_dist * w_;
        
        lens_radius_ = aperture / 2.0;
    }

    Ray get_ray(double s, double t) const {
        if (lens_radius_ < 1e-8) { // Treat as pinhole camera
            return Ray(origin_, lower_left_corner_ + s * horizontal_ + t * vertical_ - origin_);
        }
        // Depth of field
        Vec3 rd = lens_radius_ * random_in_unit_disk();
        Vec3 offset = u_ * rd.x() + v_ * rd.y();
        return Ray(origin_ + offset, 
                   lower_left_corner_ + s * horizontal_ + t * vertical_ - origin_ - offset);
    }
};

#endif // CAMERA_H
