#ifndef HITTABLE_LIST_H
#define HITTABLE_LIST_H

#include "hittable.h" // For Hittable, HitRecord

#include <vector>
#include <memory> // For std::shared_ptr

class HittableList : public Hittable {
public:
    std::vector<std::shared_ptr<Hittable>> objects_;

    HittableList() {}
    HittableList(std::shared_ptr<Hittable> object) {
        add(object);
    }

    void clear() {
        objects_.clear();
    }

    void add(std::shared_ptr<Hittable> object) {
        objects_.push_back(object);
    }

    virtual bool hit(const Ray& r, double t_min, double t_max, HitRecord& rec) const override {
        HitRecord temp_rec;
        bool hit_anything = false;
        auto closest_so_far = t_max;

        for (const auto& object : objects_) {
            if (object->hit(r, t_min, closest_so_far, temp_rec)) {
                hit_anything = true;
                closest_so_far = temp_rec.t;
                rec = temp_rec;
            }
        }

        return hit_anything;
    }
};

#endif // HITTABLE_LIST_H
