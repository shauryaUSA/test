#ifndef CAMERA_H
#define CAMERA_H

#include "math/ray.h"
#include "rng.h"
#include "sampling.h"
#include "utils.h"

// Thin-lens perspective camera.
class Camera {
public:
    Camera() = default;
    Camera(Point3 lookfrom, Point3 lookat, Vec3 vup, double vfov_degrees, double aspect_ratio,
           double aperture = 0.0, double focus_dist = 0.0) {
        if (focus_dist <= 0) focus_dist = (lookfrom - lookat).length();
        double h = std::tan(degrees_to_radians(vfov_degrees) / 2.0);
        double viewport_height = 2.0 * h;
        double viewport_width = aspect_ratio * viewport_height;

        w_ = unit_vector(lookfrom - lookat);
        u_ = unit_vector(cross(vup, w_));
        v_ = cross(w_, u_);

        origin_ = lookfrom;
        horizontal_ = focus_dist * viewport_width * u_;
        vertical_ = focus_dist * viewport_height * v_;
        lower_left_corner_ = origin_ - horizontal_ / 2.0 - vertical_ / 2.0 - focus_dist * w_;
        lens_radius_ = aperture / 2.0;
    }

    // s in [0,1] left->right, t in [0,1] bottom->top. Returned direction is normalized.
    Ray get_ray(double s, double t, Rng& rng) const {
        Vec3 offset(0, 0, 0);
        if (lens_radius_ > 1e-12) {
            Vec3 rd = lens_radius_ * random_in_unit_disk(rng);
            offset = u_ * rd.x() + v_ * rd.y();
        }
        Vec3 dir = lower_left_corner_ + s * horizontal_ + t * vertical_ - origin_ - offset;
        return Ray(origin_ + offset, unit_vector(dir));
    }

private:
    Point3 origin_;
    Point3 lower_left_corner_;
    Vec3 horizontal_, vertical_;
    Vec3 u_, v_, w_;
    double lens_radius_ = 0;
};

#endif // CAMERA_H
