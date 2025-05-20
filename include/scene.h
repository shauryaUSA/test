#ifndef SCENE_H
#define SCENE_H

#include <string>
#include <vector>
#include <memory> // For std::shared_ptr

// Assuming 'include/' is an include path for the compiler
#include "hittable_list.h" 
#include "math/vector.h"   // For Point3, Color
#include "material.h"      // For Material, Lambertian, Metal, Dielectric, PBRMaterial

// Forward declare for shared_ptr usage if Material definition is not needed directly in Scene struct
// class Hittable; 
// class Material; // Already forward declared in hittable.h if needed there

struct Scene {
    std::string name;
    HittableList world; // Stores the objects of the scene
    Point3 default_lookfrom;
    Point3 default_lookat;
    float default_vfov;
    Point3 light_position; // Renamed from LIGHT_POSITION to be part of the scene
    Color light_color;    // Renamed from LIGHT_COLOR to be part of the scene

    Scene(std::string n, Point3 lf, Point3 la, float fov, Point3 lp, Color lc)
        : name(std::move(n)), default_lookfrom(lf), default_lookat(la), default_vfov(fov),
          light_position(lp), light_color(lc) {}
    
    // Method to add objects, makes scene setup cleaner
    void add(const std::shared_ptr<Hittable>& object) {
        world.add(object);
    }
};

#endif // SCENE_H
