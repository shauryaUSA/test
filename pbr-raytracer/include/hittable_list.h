#ifndef HITTABLE_LIST_H
#define HITTABLE_LIST_H

#include <memory>
#include <vector>

#include "hittable.h"

class HittableList : public Hittable {
public:
    std::vector<std::shared_ptr<Hittable>> objects_;

    HittableList() = default;
    explicit HittableList(std::shared_ptr<Hittable> object) { add(std::move(object)); }

    void clear() { objects_.clear(); }
    void add(std::shared_ptr<Hittable> object) { objects_.push_back(std::move(object)); }

    bool hit(const Ray& r, double t_min, double t_max, HitRecord& rec) const override {
        HitRecord temp;
        bool hit_anything = false;
        double closest = t_max;
        for (const auto& o : objects_) {
            if (o->hit(r, t_min, closest, temp)) {
                hit_anything = true;
                closest = temp.t;
                rec = temp;
            }
        }
        return hit_anything;
    }

    AABB bounding_box() const override {
        AABB box;
        for (const auto& o : objects_) box = AABB::merge(box, o->bounding_box());
        return box;
    }
};

#endif // HITTABLE_LIST_H
