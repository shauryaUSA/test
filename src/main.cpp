#include <iostream>
#include <vector>
// GLAD (must be included before GLFW)
#include <glad/glad.h>
// GLFW
#include <GLFW/glfw3.h>

// ImGui
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

// Ray tracing headers
#include "include/utils.h"       // For random_double, pi, clamp, etc.
#include "include/math/vector.h" // For Color, Point3, Vec3
#include "include/math/ray.h"
#include "include/hittable.h"
#include "include/hittable_list.h"
#include "include/sphere.h"
#include "include/camera.h"
#include "include/material.h"    // Material base class, includes PBRMaterial, Lambertian etc.
#include "include/scene.h"       // For Scene structure

// Global/Application State
static std::vector<unsigned char> g_image_data;
static int g_image_width = 800; // Default width
static double g_aspect_ratio = 16.0 / 9.0;
static int g_image_height = static_cast<int>(g_image_width / g_aspect_ratio);
static GLuint g_texture_id = 0;
// static HittableList g_world; // Now part of Scene, g_world will be populated by the selected scene's world.
static GLuint g_shader_program = 0;
static GLuint g_VAO = 0;

// Scene Management
static std::vector<Scene> g_scenes;
static int g_current_scene_index = 0;

// Camera and Render settings (will be initialized from the current scene)
static Point3 g_lookfrom;
static Point3 g_lookat;
static float g_vfov;
static int g_samples_per_pixel = 10; // Default for UI, can be overridden by scene or UI
static int g_max_depth = 5;          // Default for UI, can be overridden by scene or UI
static bool g_render_requested = true;

// Light constants are now part of the Scene struct.

// --- Unit Test Utilities ---
static int g_tests_run = 0;
static int g_tests_failed = 0;

static void TEST_ASSERT_TRUE(bool condition, const std::string& test_name) {
    g_tests_run++;
    if (!condition) {
        g_tests_failed++;
        std::cerr << "TEST FAILED: " << test_name << std::endl;
    }
}

static bool VEC3_CHECK_EQUAL(const Vec3& v1, const Vec3& v2, double epsilon = 1e-7) {
    return (fabs(v1.x() - v2.x()) < epsilon) &&
           (fabs(v1.y() - v2.y()) < epsilon) &&
           (fabs(v1.z() - v2.z()) < epsilon);
}

static void VEC3_TEST_EQUAL(const Vec3& v1, const Vec3& v2, const std::string& test_name, double epsilon = 1e-7) {
    g_tests_run++;
    if (!VEC3_CHECK_EQUAL(v1, v2, epsilon)) {
        g_tests_failed++;
        std::cerr << "TEST FAILED: " << test_name 
                  << " Expected: " << v2 << " Got: " << v1 << std::endl;
    }
}

static void DOUBLE_TEST_EQUAL(double d1, double d2, const std::string& test_name, double epsilon = 1e-7) {
    g_tests_run++;
    if (fabs(d1 - d2) >= epsilon) {
        g_tests_failed++;
        std::cerr << "TEST FAILED: " << test_name 
                  << " Expected: " << d2 << " Got: " << d1 << std::endl;
    }
}
// --- End Unit Test Utilities ---

// --- Test Function Implementations ---

void test_vec3() {
    std::cout << "Running Vec3 tests..." << std::endl;
    Vec3 v_def; VEC3_TEST_EQUAL(v_def, Vec3(0,0,0), "Vec3 Default Ctor");
    Vec3 v1(1,2,3); VEC3_TEST_EQUAL(v1, Vec3(1,2,3), "Vec3 Value Ctor");
    
    VEC3_TEST_EQUAL(Vec3(1,2,3) + Vec3(4,5,6), Vec3(5,7,9), "Vec3 Addition");
    VEC3_TEST_EQUAL(Vec3(5,7,9) - Vec3(4,5,6), Vec3(1,2,3), "Vec3 Subtraction");
    
    VEC3_TEST_EQUAL(Vec3(1,2,3) * 2.0, Vec3(2,4,6), "Vec3 Scalar Mul");
    VEC3_TEST_EQUAL(Vec3(2,4,6) / 2.0, Vec3(1,2,3), "Vec3 Scalar Div");
    
    DOUBLE_TEST_EQUAL(dot(Vec3(1,0,0), Vec3(0,1,0)), 0.0, "Vec3 Dot Ortho");
    DOUBLE_TEST_EQUAL(dot(Vec3(1,2,3), Vec3(1,2,3)), 14.0, "Vec3 Dot Self");
    
    VEC3_TEST_EQUAL(cross(Vec3(1,0,0), Vec3(0,1,0)), Vec3(0,0,1), "Vec3 Cross X Y");
    VEC3_TEST_EQUAL(cross(Vec3(1,0,0), Vec3(1,0,0)), Vec3(0,0,0), "Vec3 Cross Parallel");
    
    DOUBLE_TEST_EQUAL(Vec3(3,4,0).length(), 5.0, "Vec3 Length");
    DOUBLE_TEST_EQUAL(Vec3(3,4,0).length_squared(), 25.0, "Vec3 LengthSquared"); // Added for completeness
    
    Vec3 v_norm(1,2,3); 
    if (v_norm.length() > 1e-8) { // Avoid normalizing zero vector
        v_norm.normalize(); 
        DOUBLE_TEST_EQUAL(v_norm.length(), 1.0, "Vec3 Normalize_Length");
    } else {
        TEST_ASSERT_TRUE(false, "Vec3 Normalize_Length (skipped for zero vec)");
    }

    Vec3 v_unit_test_vec(0,5,0);
    if (v_unit_test_vec.length() > 1e-8) {
        Vec3 v_unit = unit_vector(v_unit_test_vec); 
        VEC3_TEST_EQUAL(v_unit, Vec3(0,1,0), "Vec3 unit_vector");
    } else {
         TEST_ASSERT_TRUE(false, "Vec3 unit_vector (skipped for zero vec)");
    }
    
    TEST_ASSERT_TRUE(Vec3(1e-9, 1e-9, 1e-9).near_zero(), "Vec3 NearZero True");
    TEST_ASSERT_TRUE(!Vec3(1, 1e-9, 1e-9).near_zero(), "Vec3 NearZero False X");
    TEST_ASSERT_TRUE(!Vec3(1e-9, 1, 1e-9).near_zero(), "Vec3 NearZero False Y");
    TEST_ASSERT_TRUE(!Vec3(1e-9, 1e-9, 1).near_zero(), "Vec3 NearZero False Z");
}

void test_ray() {
    std::cout << "Running Ray tests..." << std::endl;
    Ray r_test(Point3(0,0,0), Vec3(1,2,3));
    VEC3_TEST_EQUAL(r_test.origin(), Point3(0,0,0), "Ray Origin");
    VEC3_TEST_EQUAL(r_test.direction(), Vec3(1,2,3), "Ray Direction");
    VEC3_TEST_EQUAL(r_test.at(0), Point3(0,0,0), "Ray at(0)");
    VEC3_TEST_EQUAL(r_test.at(1), Point3(1,2,3), "Ray at(1)");
    VEC3_TEST_EQUAL(r_test.at(2), Point3(2,4,6), "Ray at(2)");
}

void test_sphere_hit() {
    std::cout << "Running Sphere::hit tests..." << std::endl;
    auto dummy_mat = std::make_shared<Lambertian>(Color(0,0,0));
    Sphere s(Point3(0,0,0), 1.0, dummy_mat);
    HitRecord rec;

    // Ray miss
    Ray r_miss(Point3(0,0,5), Vec3(0,1,0)); // Ray parallel to z-axis, starting at z=5, going in +y
    TEST_ASSERT_TRUE(!s.hit(r_miss, 0.001, infinity, rec), "Sphere Miss: Parallel ray");

    Ray r_miss2(Point3(2,0,0), Vec3(1,0,0)); // Ray starting outside, pointing away
    TEST_ASSERT_TRUE(!s.hit(r_miss2, 0.001, infinity, rec), "Sphere Miss: Pointing away");

    // Ray hit from outside
    Ray r_hit_outside(Point3(0,0,5), Vec3(0,0,-1)); // Ray along z-axis towards origin
    TEST_ASSERT_TRUE(s.hit(r_hit_outside, 0.001, infinity, rec), "Sphere Hit Outside");
    DOUBLE_TEST_EQUAL(rec.t, 4.0, "Sphere Hit Outside: t");
    VEC3_TEST_EQUAL(rec.p, Point3(0,0,1), "Sphere Hit Outside: Point");
    VEC3_TEST_EQUAL(rec.normal, Vec3(0,0,1), "Sphere Hit Outside: Normal"); // Normal at (0,0,1) is (0,0,1)
    TEST_ASSERT_TRUE(rec.front_face, "Sphere Hit Outside: FrontFace");

    // Ray hit from inside
    Ray r_inside(Point3(0,0,0), Vec3(0,0,1)); // Ray from origin along +z
    TEST_ASSERT_TRUE(s.hit(r_inside, 0.001, infinity, rec), "Sphere Hit Inside");
    DOUBLE_TEST_EQUAL(rec.t, 1.0, "Sphere Hit Inside: t");
    VEC3_TEST_EQUAL(rec.p, Point3(0,0,1), "Sphere Hit Inside: Point");
    // For a ray originating inside, the normal should be outward, but front_face should be false.
    // The normal stored in HitRecord is always against the ray (if front_face is true) or with the ray (if front_face is false and normal points outward).
    // So, normal should be (0,0,1) but rec.normal (after set_face_normal) should be (0,0,-1) because it's an inside hit.
    VEC3_TEST_EQUAL(rec.normal, Vec3(0,0,-1), "Sphere Hit Inside: Normal (Corrected for inside hit)");
    TEST_ASSERT_TRUE(!rec.front_face, "Sphere Hit Inside: FrontFace False");

    // Ray grazing edge
    Ray r_graze(Point3(1,0,5), Vec3(0,0,-1)); // Ray grazes at (1,0,0)
    TEST_ASSERT_TRUE(s.hit(r_graze, 0.001, infinity, rec), "Sphere Hit Graze");
    DOUBLE_TEST_EQUAL(rec.t, 5.0, "Sphere Hit Graze: t");
    VEC3_TEST_EQUAL(rec.p, Point3(1,0,0), "Sphere Hit Graze: Point");
    VEC3_TEST_EQUAL(rec.normal, Vec3(1,0,0), "Sphere Hit Graze: Normal");
    TEST_ASSERT_TRUE(rec.front_face, "Sphere Hit Graze: FrontFace");

    // Ray starting on surface, pointing outward
    Ray r_on_surface_out(Point3(0,0,1), Vec3(0,0,1));
    TEST_ASSERT_TRUE(!s.hit(r_on_surface_out, 0.001, infinity, rec), "Sphere Hit: On surface pointing out");

    // Ray starting on surface, pointing inward (should hit far side)
    Ray r_on_surface_in(Point3(0,0,1), Vec3(0,0,-1));
    TEST_ASSERT_TRUE(s.hit(r_on_surface_in, 0.001, infinity, rec), "Sphere Hit: On surface pointing in");
    DOUBLE_TEST_EQUAL(rec.t, 2.0, "Sphere Hit: On surface pointing in t"); // Hits at (0,0,-1)
    VEC3_TEST_EQUAL(rec.p, Point3(0,0,-1), "Sphere Hit: On surface pointing in p");
}

void test_material_utils() {
    std::cout << "Running Material Utility tests..." << std::endl;
    // Test reflect
    Vec3 v_reflect_in(1,-1,0);
    Vec3 n_reflect(0,1,0);
    Vec3 reflected = reflect(v_reflect_in, n_reflect); // from utils.h
    VEC3_TEST_EQUAL(reflected, Vec3(1,1,0), "Reflect Util: Basic case");

    Vec3 v_reflect_in_angle(unit_vector(Vec3(1,-1,0))); // 45 deg incident
    Vec3 n_reflect_angle(0,1,0);
    Vec3 reflected_angle = reflect(v_reflect_in_angle, n_reflect_angle);
    // Expected: x component same, y component inverted.
    VEC3_TEST_EQUAL(reflected_angle, unit_vector(Vec3(1,1,0)), "Reflect Util: Angled incidence", 1e-6);


    // Test refract
    // Case 1: Normal incidence, same refractive index (eta1/eta2 = 1.0)
    Vec3 uv_refract1 = unit_vector(Vec3(0,-1,0)); // Ray straight down
    Vec3 n_refract1(0,1,0);                    // Normal pointing up
    double etai_over_etat1 = 1.0;
    Vec3 refracted1 = refract(uv_refract1, n_refract1, etai_over_etat1); // from utils.h
    VEC3_TEST_EQUAL(refracted1, Vec3(0,-1,0), "Refract Util: Normal incidence, same index");

    // Case 2: Normal incidence, going into denser medium (e.g. air to glass, eta1/eta2 = 1.0/1.5)
    double etai_over_etat2 = 1.0 / 1.5;
    Vec3 refracted2 = refract(uv_refract1, n_refract1, etai_over_etat2);
    VEC3_TEST_EQUAL(refracted2, Vec3(0,-1,0), "Refract Util: Normal incidence, into denser (no change in dir)");
    
    // Case 3: Angled incidence, air to glass (example from Shirley's book)
    // Ray hits at an angle, let's use a known vector that will not cause total internal reflection.
    // Incident vector uv must be unit length.
    // Let ray come from (1,1,0) towards origin, normal is (0,1,0)
    Vec3 uv_refract3 = unit_vector(Vec3(-1,-1,0)); // Incident from top-left towards origin
    Vec3 n_refract3(0,1,0); // Normal is up
    double n1 = 1.0; // Air
    double n2 = 1.5; // Glass
    double etai_over_etat3 = n1 / n2;
    Vec3 refracted3 = refract(uv_refract3, n_refract3, etai_over_etat3);
    // Expected: ray bends towards the normal. Original angle with normal > refracted angle with normal.
    // This is harder to assert with exact values without calculation.
    // We can check if dot(refracted3, n_refract3) < dot(uv_refract3, n_refract3) if both y are negative.
    // Or simpler: check that it's not total internal reflection (which refract handles by returning zero vector, though our current refract might not)
    // Our refract function returns a direction, not zero for TIR. It relies on Dielectric::scatter to handle TIR.
    // For now, just ensure it's not parallel to surface and has some reasonable direction.
    TEST_ASSERT_TRUE(refracted3.length() > 0.99 && refracted3.length() < 1.01, "Refract Util: Angled (check length is ~1)");
    // Check that y component is still negative (going "down")
    TEST_ASSERT_TRUE(refracted3.y() < 0, "Refract Util: Angled (y component check)");
    // Check that x component is still negative (going "left") but less than original x due to bending towards normal
    TEST_ASSERT_TRUE(refracted3.x() < 0 && refracted3.x() > uv_refract3.x(), "Refract Util: Angled (x component check)");


    // Test reflectance (Schlick's approximation)
    // Case 1: Perpendicular incidence (cosine = 1)
    double cos_theta1 = 1.0;
    double ref_idx1 = 1.5; // Air to glass
    double r0_1 = (1.0 - ref_idx1) / (1.0 + ref_idx1);
    r0_1 = r0_1 * r0_1; // ( (1-1.5)/(1+1.5) )^2 = (-0.5/2.5)^2 = (-1/5)^2 = 1/25 = 0.04
    DOUBLE_TEST_EQUAL(reflectance(cos_theta1, ref_idx1), r0_1, "Schlick Reflectance: Cos=1 (perpendicular)");

    // Case 2: Grazing angle (cosine = 0)
    double cos_theta2 = 0.0;
    DOUBLE_TEST_EQUAL(reflectance(cos_theta2, ref_idx1), 1.0, "Schlick Reflectance: Cos=0 (grazing angle)");

    // Case 3: Intermediate angle (e.g. cosine = 0.5)
    double cos_theta3 = 0.5;
    double expected_reflectance3 = r0_1 + (1.0 - r0_1) * pow((1.0 - cos_theta3), 5.0);
    DOUBLE_TEST_EQUAL(reflectance(cos_theta3, ref_idx1), expected_reflectance3, "Schlick Reflectance: Cos=0.5");
}


bool run_unit_tests() {
    g_tests_run = 0; // Reset counters for each run
    g_tests_failed = 0;
    std::cout << "\n--- Running Unit Tests ---" << std::endl;

    test_vec3();
    test_ray();
    test_sphere_hit();
    test_material_utils();
    // Add calls to PBR math tests if implemented (not part of this subtask)

    std::cout << "--- Unit Tests Complete ---" << std::endl;
    std::cout << "Total tests run: " << g_tests_run << std::endl;
    std::cout << "Tests failed: " << g_tests_failed << std::endl;
    std::cout << "-------------------------" << std::endl;
    return g_tests_failed == 0;
}


// Shader Sources
const char* vertex_shader_source = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec2 aTexCoord;
out vec2 TexCoord;
void main() {
    gl_Position = vec4(aPos, 1.0);
    TexCoord = aTexCoord;
}
)";

const char* fragment_shader_source = R"(
#version 330 core
out vec4 FragColor;
in vec2 TexCoord;
uniform sampler2D screenTexture;
void main() {
    FragColor = texture(screenTexture, TexCoord);
}
)";

// Helper function to compile a shader
GLuint compile_shader(GLenum type, const char* source, const std::string& shader_name = "") {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    GLint success;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char infoLog[512];
        glGetShaderInfoLog(shader, 512, NULL, infoLog);
        std::cerr << "ERROR::SHADER" << (!shader_name.empty() ? "::" + shader_name : "") << "::COMPILATION_FAILED\n" << infoLog << std::endl;
    }
    return shader;
}

// Helper function to link shaders into a program
GLuint link_program(GLuint vertex_shader, GLuint fragment_shader) {
    GLuint program = glCreateProgram();
    glAttachShader(program, vertex_shader);
    glAttachShader(program, fragment_shader);
    glLinkProgram(program);
    GLint success;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (!success) {
        char infoLog[512];
        glGetProgramInfoLog(program, 512, NULL, infoLog);
        std::cerr << "ERROR::PROGRAM::LINKING_FAILED\n" << infoLog << std::endl;
    }
    return program;
}

// Updated ray_color function with light parameters
Color ray_color(const Ray& r, const Hittable& world, int depth, const Point3& current_light_pos, const Color& current_light_color) {
    HitRecord rec;
    if (depth <= 0) return Color(0,0,0);

    if (!world.hit(r, 0.001, infinity, rec)) { // Background if no hit
        Vec3 unit_direction = unit_vector(r.direction());
        auto t = 0.5*(unit_direction.y() + 1.0);
        return (1.0-t)*Color(1.0, 1.0, 1.0) + t*Color(0.5, 0.7, 1.0);
    }

    Color emitted_light(0,0,0); 
    Ray scattered_bounce_ray;
    Color attenuation_for_bounce;
    bool can_bounce = rec.mat_ptr && rec.mat_ptr->scatter(r, rec, attenuation_for_bounce, scattered_bounce_ray);

    Color direct_light_contribution(0,0,0); // This will be updated by PBR if applicable
    if (auto pbr_mat = std::dynamic_pointer_cast<const PBRMaterial>(rec.mat_ptr)) {
        Vec3 N = unit_vector(rec.normal);
        Vec3 V = unit_vector(-r.direction()); 
        Vec3 L = unit_vector(current_light_pos - rec.p); // L points from hit point to light
        Vec3 H = unit_vector(V + L); 
        double NdotL = fmax(dot(N, L), 0.0);

        Color direct_light_contribution_for_pbr(0,0,0); // Initialize here

        if (NdotL > 0.0) { // Only calculate lighting if light is on the correct side of the surface
            bool in_shadow = false;
            Point3 shadow_ray_origin = rec.p + rec.normal * 0.0001; // Offset to avoid self-intersection
            // L is already unit_vector(current_light_pos - rec.p), so it's the correct direction.
            Ray shadow_ray(shadow_ray_origin, L); 
            
            HitRecord shadow_rec;
            double distance_to_light = (current_light_pos - rec.p).length();

            // Check for hits on objects between the current point and the light source
            // Note: world.hit uses t_max for the upper bound of the ray segment.
            if (world.hit(shadow_ray, 0.001, distance_to_light - 0.0001, shadow_rec)) { // Subtract epsilon from distance_to_light
                in_shadow = true;
            }

            if (!in_shadow) {
                // All the Cook-Torrance BRDF calculations (F0, F, D_ggx, G_smith, specular_component, diffuse_component, current_light_intensity)
                // should be inside this '!in_shadow' block.
                Vec3 F0 = Vec3(0.04, 0.04, 0.04);
                F0 = mix_vec3_scalar(F0, pbr_mat->albedo_, pbr_mat->metallic_);

                Vec3 F = fresnel_schlick(fmax(dot(H, V), 0.0), F0); 
                double D_ggx = distribution_ggx(N, H, pbr_mat->roughness_);
                double G_smith = geometry_smith(N, V, L, pbr_mat->roughness_);

                Vec3 specular_numerator = D_ggx * G_smith * F;
                // Ensure denominators are not zero, add epsilon
                double NdotV_safe = fmax(dot(N, V), 0.0001); 
                // NdotL is already calculated and positive here, can use fmax(NdotL, 0.0001) for safety if preferred
                double NdotL_safe = fmax(NdotL, 0.0001); 
                double specular_denominator = 4.0 * NdotV_safe * NdotL_safe + 0.001; 
                Vec3 specular_component = specular_numerator / specular_denominator;

                Vec3 kS = F; 
                Vec3 kD = (Vec3(1.0,1.0,1.0) - kS) * (1.0 - pbr_mat->metallic_);
                Vec3 diffuse_component = pbr_mat->albedo_ / pi; 
                
                // light_dist_sq was already calculated for distance_to_light, reuse if non-unit L was used earlier
                // Here, L is unit, so recalculate or use distance_to_light
                double light_dist_sq_val = distance_to_light * distance_to_light;
                light_dist_sq_val = fmax(light_dist_sq_val, 1.0); 
                Color scene_light_intensity = current_light_color / light_dist_sq_val;
                
                direct_light_contribution_for_pbr = (kD * diffuse_component + specular_component) * scene_light_intensity * NdotL;
            }
        }
        // Assign this to the main direct_light_contribution variable used later.
        direct_light_contribution = direct_light_contribution_for_pbr;

    } else if (rec.mat_ptr) { 
        // Non-PBR materials only contribute via indirect light from scatter.
        // (No changes here, direct_light_contribution remains (0,0,0) for them)
    }

    Color indirect_light_contribution(0,0,0);
    if (can_bounce) {
        // Pass current_light_pos and current_light_color to recursive calls
        indirect_light_contribution = attenuation_for_bounce * ray_color(scattered_bounce_ray, world, depth - 1, current_light_pos, current_light_color);
    }
    
    return emitted_light + direct_light_contribution + indirect_light_contribution;
}

void framebuffer_size_callback(GLFWwindow* window, int width, int height) {
    if (width > 0 && height > 0) {
        glViewport(0, 0, width, height);
        g_image_width = width;
        g_image_height = height;
        g_aspect_ratio = static_cast<double>(width) / height;
        g_image_data.resize(g_image_width * g_image_height * 3); // Resize image buffer
        
        // Reconfigure texture if it exists
        if (g_texture_id != 0) {
            glBindTexture(GL_TEXTURE_2D, g_texture_id);
            // Allocate new texture memory. Content will be updated by ray tracer.
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, g_image_width, g_image_height, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr); 
        }
        g_render_requested = true; // Request re-render due to size change
    }
}

// Ray Tracing Core Function with light parameters
void perform_ray_tracing(std::vector<unsigned char>& image_data_param,
                         int width, int height,
                         const Camera& cam, const HittableList& scene_world, 
                         int spp, int depth_param,
                         const Point3& light_pos_param, const Color& light_color_param) {
    
    std::cerr << "Starting Ray Tracing for " << width << "x" << height 
              << " image (" << spp << " spp, " << depth_param << " depth)...\n";

    for (int j = height - 1; j >= 0; --j) {
        if (glfwWindowShouldClose(glfwGetCurrentContext()) || (g_render_requested && j != height -1) ) { 
             std::cerr << "\nRay tracing cancelled.\n";
             return;
        }
        std::cerr << "\rScanlines remaining: " << j << ' ' << std::flush;
        for (int i = 0; i < width; ++i) {
            Color pixel_color(0, 0, 0);
            for (int s = 0; s < spp; ++s) {
                auto u = (static_cast<double>(i) + random_double()) / (width - 1);
                auto v = (static_cast<double>(j) + random_double()) / (height - 1);
                Ray r = cam.get_ray(u, v);
                // Pass light_pos_param and light_color_param to ray_color
                pixel_color += ray_color(r, scene_world, depth_param, light_pos_param, light_color_param);
            }
            
            double scale = 1.0 / spp;
            double r_val = sqrt(pixel_color.x() * scale);
            double g_val = sqrt(pixel_color.y() * scale);
            double b_val = sqrt(pixel_color.z() * scale);

            // OpenGL texture origin (0,0) is bottom-left. Raytracer calculates from top-left.
            // So, map raytracer's row j to OpenGL's row opengl_j.
            int opengl_j = (height - 1) - j; 
            int index = (opengl_j * width + i) * 3;
            
            if (index + 2 < image_data_param.size()) { // Boundary check
                image_data_param[index + 0] = static_cast<unsigned char>(255.999 * clamp(r_val, 0.0, 0.999));
                image_data_param[index + 1] = static_cast<unsigned char>(255.999 * clamp(g_val, 0.0, 0.999));
                image_data_param[index + 2] = static_cast<unsigned char>(255.999 * clamp(b_val, 0.0, 0.999));
            }
        }
    }
    std::cerr << "\nRay Tracing Complete.\n";
}

void setup_predefined_scenes() {
    // Scene 1: PBR Test Scene
    Scene scene1("PBR Test", Point3(0,1,3), Point3(0,0,-1), 40.0f, Point3(10,10,-5), Color(150,150,150));
    auto pbr_ground_s1 = std::make_shared<PBRMaterial>(Color(0.5, 0.5, 0.5), 0.02, 0.9, 1.0);
    scene1.add(std::make_shared<Sphere>(Point3(0.0, -100.5, -1.0), 100.0, pbr_ground_s1));
    auto pbr_metal_smooth_s1 = std::make_shared<PBRMaterial>(Color(0.7, 0.6, 0.5), 0.95, 0.05, 1.0);
    scene1.add(std::make_shared<Sphere>(Point3(0.0, 0.0, -1.0), 0.5, pbr_metal_smooth_s1));
    auto pbr_plastic_rough_s1 = std::make_shared<PBRMaterial>(Color(0.8, 0.1, 0.1), 0.05, 0.8, 1.0);
    scene1.add(std::make_shared<Sphere>(Point3(-1.2, 0.0, -1.2), 0.5, pbr_plastic_rough_s1));
    auto dielectric_sphere_s1 = std::make_shared<Dielectric>(1.5);
    scene1.add(std::make_shared<Sphere>(Point3(1.2, 0.0, -1.2), 0.5, dielectric_sphere_s1));
    scene1.add(std::make_shared<Sphere>(Point3(1.2, 0.0, -1.2), -0.45, dielectric_sphere_s1)); // Hollow part
    g_scenes.push_back(scene1);

    // Scene 2: Random Spheres
    Scene scene2("Random Spheres", Point3(13,2,3), Point3(0,0,0), 20.0f, Point3(5,15,0), Color(200,200,200));
    auto ground_material_s2 = std::make_shared<Lambertian>(Color(0.5, 0.5, 0.5));
    scene2.add(std::make_shared<Sphere>(Point3(0,-1000,0), 1000, ground_material_s2));
    for (int a = -5; a < 5; a++) { // Reduced from 11 for faster setup/rendering
        for (int b = -5; b < 5; b++) {
            auto choose_mat = random_double(); // from utils.h
            Point3 center(a + 0.9*random_double(), 0.2, b + 0.9*random_double());
            if ((center - Point3(4,0.2,0)).length() > 0.9) {
                std::shared_ptr<Material> sphere_material;
                if (choose_mat < 0.7) { // diffuse
                    auto albedo = Color::random() * Color::random(); // Vec3::random()
                    sphere_material = std::make_shared<Lambertian>(albedo);
                    scene2.add(std::make_shared<Sphere>(center, 0.2, sphere_material));
                } else if (choose_mat < 0.9) { // metal
                    auto albedo = Color::random(0.5, 1); // Vec3::random(min,max)
                    auto fuzz = random_double(0, 0.3);
                    sphere_material = std::make_shared<Metal>(albedo, fuzz);
                    scene2.add(std::make_shared<Sphere>(center, 0.2, sphere_material));
                } else { // glass
                    sphere_material = std::make_shared<Dielectric>(1.5);
                    scene2.add(std::make_shared<Sphere>(center, 0.2, sphere_material));
                }
            }
        }
    }
    auto material1_s2 = std::make_shared<Dielectric>(1.5);
    scene2.add(std::make_shared<Sphere>(Point3(0, 1, 0), 1.0, material1_s2));
    auto material2_s2 = std::make_shared<Lambertian>(Color(0.4, 0.2, 0.1));
    scene2.add(std::make_shared<Sphere>(Point3(-2, 1, 0), 1.0, material2_s2));
    auto material3_s2 = std::make_shared<Metal>(Color(0.7, 0.6, 0.5), 0.0);
    scene2.add(std::make_shared<Sphere>(Point3(2, 1, 0), 1.0, material3_s2));
    g_scenes.push_back(scene2);

    // Initialize global camera settings from the first scene
    if (!g_scenes.empty()) {
        g_lookfrom = g_scenes[g_current_scene_index].default_lookfrom;
        g_lookat = g_scenes[g_current_scene_index].default_lookat;
        g_vfov = g_scenes[g_current_scene_index].default_vfov;
    } else {
        // Fallback if no scenes are defined (should not happen with this setup)
        g_lookfrom = Point3(0,1,3);
        g_lookat = Point3(0,0,-1);
        g_vfov = 40.0f;
    }
}


int main() {
    // Run Unit Tests First
    bool all_tests_passed = run_unit_tests();
    if (!all_tests_passed) {
        std::cerr << "UNIT TEST FAILURES DETECTED. Please review output." << std::endl;
        // Optionally, uncomment to exit if tests fail:
        // return 1; 
    }
    // --- End Unit Test Call ---

    // --- GLFW & GLAD Initialization ---
    if (!glfwInit()) {
        std::cerr << "Failed to initialize GLFW" << std::endl;
        return -1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

    // --- Image Setup (Ray Tracing part) ---
    // Uses global g_image_width, g_image_height, g_aspect_ratio (which is updated by framebuffer_size_callback)
    // g_samples_per_pixel and g_max_depth are used from globals for the render.

    // --- GLFW Window Creation ---
    GLFWwindow* window = glfwCreateWindow(g_image_width, g_image_height, "RayTracer with ImGui", NULL, NULL); // Updated title
    if (window == NULL) {
        std::cerr << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);

    // --- GLAD Load OpenGL function pointers ---
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "Failed to initialize GLAD" << std::endl;
        return -1;
    }
    glViewport(0, 0, g_image_width, g_image_height); // Use global width/height

    // --- OpenGL Setup ---
    glGenTextures(1, &g_texture_id);
    glBindTexture(GL_TEXTURE_2D, g_texture_id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // Initial texture allocation with nullptr, actual data will be uploaded after ray tracing.
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, g_image_width, g_image_height, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
    
    g_image_data.resize(g_image_width * g_image_height * 3); // Resize CPU-side buffer

    // --- Compile Shaders & Link Program ---
    GLuint vertex_shader = compile_shader(GL_VERTEX_SHADER, vertex_shader_source, "VERTEX");
    GLuint fragment_shader = compile_shader(GL_FRAGMENT_SHADER, fragment_shader_source, "FRAGMENT");
    g_shader_program = link_program(vertex_shader, fragment_shader);
    glDeleteShader(vertex_shader); // Clean up shaders after linking
    glDeleteShader(fragment_shader);

    // --- Quad VAO/VBO Setup (for displaying the texture) ---
    float quad_vertices[] = {
        // positions   // texture Coords
        -1.0f,  1.0f, 0.0f,  0.0f, 1.0f, // Top-left
        -1.0f, -1.0f, 0.0f,  0.0f, 0.0f, // Bottom-left
         1.0f, -1.0f, 0.0f,  1.0f, 0.0f, // Bottom-right

        -1.0f,  1.0f, 0.0f,  0.0f, 1.0f, // Top-left
         1.0f, -1.0f, 0.0f,  1.0f, 0.0f, // Bottom-right
         1.0f,  1.0f, 0.0f,  1.0f, 1.0f  // Top-right
    };
    GLuint VBO; // VAO is now global g_VAO
    glGenVertexArrays(1, &g_VAO);
    glGenBuffers(1, &VBO);
    glBindVertexArray(g_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad_vertices), quad_vertices, GL_STATIC_DRAW);
    // Position attribute
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    // Texture coord attribute
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);

    setup_predefined_scenes(); // Call before using g_scenes or camera defaults

    // --- Image Setup (Ray Tracing part) ---
    // Uses global g_image_width, g_image_height, g_aspect_ratio (which is updated by framebuffer_size_callback)
    // g_samples_per_pixel and g_max_depth are used from globals for the render.

    // --- GLFW Window Creation ---
    GLFWwindow* window = glfwCreateWindow(g_image_width, g_image_height, "RayTracer with ImGui", NULL, NULL); // Updated title
    if (window == NULL) {
        std::cerr << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);

    // --- GLAD Load OpenGL function pointers ---
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "Failed to initialize GLAD" << std::endl;
        return -1;
    }
    glViewport(0, 0, g_image_width, g_image_height); // Use global width/height

    // --- OpenGL Setup ---
    glGenTextures(1, &g_texture_id);
    glBindTexture(GL_TEXTURE_2D, g_texture_id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // Initial texture allocation with nullptr, actual data will be uploaded after ray tracing.
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, g_image_width, g_image_height, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
    
    g_image_data.resize(g_image_width * g_image_height * 3); // Resize CPU-side buffer

    // --- Compile Shaders & Link Program ---
    GLuint vertex_shader = compile_shader(GL_VERTEX_SHADER, vertex_shader_source, "VERTEX");
    GLuint fragment_shader = compile_shader(GL_FRAGMENT_SHADER, fragment_shader_source, "FRAGMENT");
    g_shader_program = link_program(vertex_shader, fragment_shader);
    glDeleteShader(vertex_shader); // Clean up shaders after linking
    glDeleteShader(fragment_shader);

    // --- Quad VAO/VBO Setup (for displaying the texture) ---
    float quad_vertices[] = {
        // positions   // texture Coords
        -1.0f,  1.0f, 0.0f,  0.0f, 1.0f, // Top-left
        -1.0f, -1.0f, 0.0f,  0.0f, 0.0f, // Bottom-left
         1.0f, -1.0f, 0.0f,  1.0f, 0.0f, // Bottom-right

        -1.0f,  1.0f, 0.0f,  0.0f, 1.0f, // Top-left
         1.0f, -1.0f, 0.0f,  1.0f, 0.0f, // Bottom-right
         1.0f,  1.0f, 0.0f,  1.0f, 1.0f  // Top-right
    };
    GLuint VBO; // VAO is now global g_VAO
    glGenVertexArrays(1, &g_VAO);
    glGenBuffers(1, &VBO);
    glBindVertexArray(g_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad_vertices), quad_vertices, GL_STATIC_DRAW);
    // Position attribute
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    // Texture coord attribute
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);

    // World setup is now implicitly handled by g_scenes and g_current_scene_index
    // Camera is constructed on-demand using global settings (g_lookfrom, g_lookat, etc.)
    // which are initialized by setup_predefined_scenes and can be changed by ImGui.
    
    // --- ImGui Initialization ---
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard; // Enable Keyboard Controls
    // Optional: io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    // Optional: io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window, true); // true: install callbacks
    ImGui_ImplOpenGL3_Init("#version 330 core");


    // --- Main Render Loop (OpenGL + ImGui) ---
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents(); // Poll for and process events

        // Start the Dear ImGui frame
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // ImGui Window
        ImGui::Begin("Ray Tracer Controls");
        bool camera_params_changed = false;
        bool render_params_changed = false;

        if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen)) {
            // Using temporary float arrays for ImGui::InputFloat3 as it expects float*
            float lookfrom_arr[3] = {static_cast<float>(g_lookfrom.x()), static_cast<float>(g_lookfrom.y()), static_cast<float>(g_lookfrom.z())};
            if (ImGui::InputFloat3("Look From", lookfrom_arr, "%.2f")) {
                g_lookfrom = Point3(lookfrom_arr[0], lookfrom_arr[1], lookfrom_arr[2]);
                camera_params_changed = true;
            }
            float lookat_arr[3] = {static_cast<float>(g_lookat.x()), static_cast<float>(g_lookat.y()), static_cast<float>(g_lookat.z())};
            if (ImGui::InputFloat3("Look At", lookat_arr, "%.2f")) {
                g_lookat = Point3(lookat_arr[0], lookat_arr[1], lookat_arr[2]);
                camera_params_changed = true;
            }
            if (ImGui::SliderFloat("Vert. FOV", &g_vfov, 10.0f, 120.0f)) {
                camera_params_changed = true;
            }
        }
        if (ImGui::CollapsingHeader("Render Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::InputInt("Samples/Pixel", &g_samples_per_pixel)) {
                if (g_samples_per_pixel < 1) g_samples_per_pixel = 1;
                render_params_changed = true;
            }
            if (ImGui::InputInt("Max Depth", &g_max_depth)) {
                if (g_max_depth < 1) g_max_depth = 1;
                render_params_changed = true;
            }
        }
        if (ImGui::Button("Render Scene")) {
            g_render_requested = true;
        }
        if (camera_params_changed || render_params_changed) {
             g_render_requested = true; // Request re-render if relevant settings change
        }
        ImGui::Text("Image Size: %d x %d", g_image_width, g_image_height);
        ImGui::Text("Application average %.3f ms/frame (%.1f FPS)", 1000.0f / ImGui::GetIO().Framerate, ImGui::GetIO().Framerate);
        
        // Scene Selection
        if (ImGui::CollapsingHeader("Scene Selection")) { 
            const char* current_scene_name_label = (g_current_scene_index >= 0 && g_current_scene_index < g_scenes.size()) 
                                                 ? g_scenes[g_current_scene_index].name.c_str() 
                                                 : "Unknown";
            if (ImGui::BeginCombo("Current Scene", current_scene_name_label)) {
                for (int i = 0; i < g_scenes.size(); ++i) {
                    const bool is_selected = (g_current_scene_index == i);
                    if (ImGui::Selectable(g_scenes[i].name.c_str(), is_selected)) {
                        if (g_current_scene_index != i) { // If selection changed
                            g_current_scene_index = i;
                            // Update camera settings from the new scene's defaults
                            g_lookfrom = g_scenes[i].default_lookfrom;
                            g_lookat = g_scenes[i].default_lookat;
                            g_vfov = g_scenes[i].default_vfov;
                            // Light position and color are part of the scene and will be fetched before calling perform_ray_tracing
                            g_render_requested = true;
                        }
                    }
                    if (is_selected) {
                        ImGui::SetItemDefaultFocus(); // Auto-scroll to selected item
                    }
                }
                ImGui::EndCombo();
            }
        }
        ImGui::End(); // End of "Ray Tracer Controls" window

        // Conditional Ray Tracing
        if (g_render_requested && g_image_width > 0 && g_image_height > 0) {
            Camera cam(g_lookfrom, g_lookat, Vec3(0,1,0), g_vfov, g_aspect_ratio, 0.0, (g_lookfrom-g_lookat).length());
            
            perform_ray_tracing(g_image_data, g_image_width, g_image_height, 
                                cam, g_world, // Pass local g_aspect_ratio to perform_ray_tracing if needed, but cam uses it
                                g_samples_per_pixel, g_max_depth); 
            
            if (!g_image_data.empty()) {
                 glBindTexture(GL_TEXTURE_2D, g_texture_id);
                 // glTexImage2D was used in framebuffer_size_callback for allocation/resize.
                 // Here, we only update the content.
                 glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, g_image_width, g_image_height, GL_RGB, GL_UNSIGNED_BYTE, g_image_data.data());
            }
            g_render_requested = false; // Reset flag
        }

        // OpenGL Rendering (draw the quad with the texture)
        int display_w, display_h;
        glfwGetFramebufferSize(window, &display_w, &display_h); // Get current size for viewport
        glViewport(0, 0, display_w, display_h);                 // Set viewport to cover window
        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);                    // Dark background
        glClear(GL_COLOR_BUFFER_BIT);
        
        if(g_texture_id != 0 && !g_image_data.empty()){ // Only draw if texture is valid
            glUseProgram(g_shader_program);
            glActiveTexture(GL_TEXTURE0); // Activate texture unit 0
            glBindTexture(GL_TEXTURE_2D, g_texture_id);
            // The fragment shader's "screenTexture" uniform defaults to 0, no need to set it explicitly
            glBindVertexArray(g_VAO);
            glDrawArrays(GL_TRIANGLES, 0, 6); // Draw the quad
        }

        // ImGui Rendering
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        
        // Multi-viewport handling (optional, requires specific ImGui setup)
        // if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
        //     GLFWwindow* backup_current_context = glfwGetCurrentContext();
        //     ImGui::UpdatePlatformWindows();
        //     ImGui::RenderPlatformWindowsDefault();
        //     glfwMakeContextCurrent(backup_current_context);
        // }

        glfwSwapBuffers(window);
    }

    // --- Cleanup ---
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glDeleteVertexArrays(1, &g_VAO);
    // VBO is local to main's setup block, will be auto-cleaned. If moved to global, delete here.
    glDeleteProgram(g_shader_program);
    glDeleteTextures(1, &g_texture_id);

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
