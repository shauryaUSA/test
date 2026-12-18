#ifndef BVH_H
#define BVH_H

#include <algorithm>
#include <memory>
#include <vector>

#include "hittable.h"

// Simple median-split bounding volume hierarchy.
class BVHNode : public Hittable {
public:
    explicit BVHNode(std::vector<std::shared_ptr<Hittable>> objects)
        : BVHNode(objects, 0, objects.size()) {}

    BVHNode(std::vector<std::shared_ptr<Hittable>>& objects, size_t start, size_t end) {
        for (size_t i = start; i < end; ++i) box_ = AABB::merge(box_, objects[i]->bounding_box());
        size_t span = end - start;
        if (span == 1) {
            left_ = right_ = objects[start];
        } else if (span == 2) {
            left_ = objects[start];
            right_ = objects[start + 1];
        } else {
            AABB cbox;
            for (size_t i = start; i < end; ++i) {
                Point3 c = objects[i]->bounding_box().centroid();
                cbox = AABB::merge(cbox, AABB(c, c));
            }
            int axis = cbox.longest_axis();
            size_t mid = start + span / 2;
            std::nth_element(objects.begin() + start, objects.begin() + mid, objects.begin() + end,
                             [axis](const std::shared_ptr<Hittable>& a, const std::shared_ptr<Hittable>& b) {
                                 return a->bounding_box().centroid()[axis] < b->bounding_box().centroid()[axis];
                             });
            left_ = std::make_shared<BVHNode>(objects, start, mid);
            right_ = std::make_shared<BVHNode>(objects, mid, end);
        }
    }

    bool hit(const Ray& r, double t_min, double t_max, HitRecord& rec) const override {
        Vec3 inv(1.0 / r.dir.x(), 1.0 / r.dir.y(), 1.0 / r.dir.z());
        if (!box_.hit(r, inv, t_min, t_max)) return false;
        bool hit_left = left_->hit(r, t_min, t_max, rec);
        if (right_ == left_) return hit_left;
        bool hit_right = right_->hit(r, t_min, hit_left ? rec.t : t_max, rec);
        return hit_left || hit_right;
    }

    AABB bounding_box() const override { return box_; }

private:
    std::shared_ptr<Hittable> left_, right_;
    AABB box_;
};

#endif // BVH_H
