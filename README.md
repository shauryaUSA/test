# PBR Path Tracer (CPU) with OpenGL viewer

A physically based, multithreaded CPU path tracer in C++17 with:

- **Materials**: Lambertian diffuse; metal (GGX/Trowbridge-Reitz microfacet,
  Cook-Torrance with height-correlated Smith masking, Schlick Fresnel, VNDF importance
  sampling; roughness 0 = perfect mirror); smooth dielectric (glass, Schlick Fresnel,
  total internal reflection, optional tint); emissive area lights; and a glTF-style
  metallic/roughness "PBR" material (GGX specular + Fresnel-weighted diffuse).
- **Integrator**: unidirectional path tracing with next-event estimation (sphere-cone
  and quad-area light sampling), multiple importance sampling (power heuristic) and
  Russian roulette. Spheres and quads, with a BVH.
- **Progressive rendering** into a floating-point accumulation buffer, all cores,
  deterministic per-pixel random streams (same image for any thread count).
- **Tone mapping**: ACES (Narkowicz fit), Reinhard or clamp, then exact sRGB encoding.
- **OpenGL window** (GLFW) that shows the image while it accumulates, with orbit
  camera controls and scene switching.
- **Headless mode** writing PNG (stb_image_write) or PPM.
- **Scenes**: 5 built-in scenes plus a small text scene format (`scenes/*.scene`).
- **Tests** (CTest): vector math, ray/sphere and ray/quad intersection, reflect/refract,
  Schlick (entering and exiting), camera geometry / image orientation, tone mapping, GGX normalization, BSDF sampling/eval/pdf consistency, white-furnace energy
  tests, NEE/MIS unbiasedness, render sanity (no NaN/Inf, not black), scene files,
  determinism, and an end-to-end CLI render.

## Images

All rendered headlessly by this program (command lines in
[`verification/logs/04_renders.txt`](verification/logs/04_renders.txt)). These are
unfiltered Monte Carlo renders: some residual noise is visible, mostly caustics
(light paths through glass or off mirrors that NEE cannot help with).

| | |
|---|---|
| ![materials](images/materials.png) `materials`: diffuse, PBR plastic, glass, rough gold, mirror | ![roughness](images/roughness.png) `roughness`: GGX gold (top) and PBR plastic (bottom), roughness 0 to 1 |
| ![cornell](images/cornell.png) `cornell`: glass and rough aluminium | ![random](images/random.png) `random`: ~480 spheres, depth of field |
| ![glass_and_gold](images/glass_and_gold.png) `scenes/glass_and_gold.scene` (file scene) | ![nee](images/cornell_nee_vs_bsdf.png) Equal-sample (64 spp) comparison: NEE+MIS (left) vs BSDF sampling only (right) |

## Build

Requirements: CMake >= 3.18, a C++17 compiler, internet access on the first configure
(FetchContent downloads GLFW 3.4 and a pinned stb commit), and OpenGL for the viewer.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release          # add -G "MinGW Makefiles" for MinGW
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Headless-only build (no GLFW/OpenGL needed): `-DRT_BUILD_GUI=OFF`.
Tests can be disabled with `-DRT_BUILD_TESTS=OFF`.

Tested on Windows 11 with MinGW-w64 g++ 16.2 and CMake 4.4. Note: with a CMake whose
bundled curl has no CA certificates, the download fails with an SSL error. Use a
CMake build that uses the system certificate store (e.g. the official Windows installer)
rather than disabling TLS verification.

## Run

```sh
# Window (progressive); default scene "materials"
build/raytracer --scene cornell

# Headless
build/raytracer --headless --scene materials --spp 256 --width 640 --out materials.png
build/raytracer --headless --scene scenes/glass_and_gold.scene --spp 128 --out g.ppm
build/raytracer --list-scenes
build/raytracer --help
```

Options: `--spp N`, `--width W`, `--height H` (default from scene aspect), `--depth D`,
`--threads T`, `--seed S`, `--no-nee`, `--clamp X` (optional, biased firefly clamp;
off by default and not used for the images above), `--tonemap aces|reinhard|clamp`,
`--exposure E`, `--out FILE.png|.ppm`. Arguments are validated before rendering:
`--spp`, `--width` and `--height` must be positive, and `--out` must end in `.png` or `.ppm`.
GUI-only: `--frames N` (exit after N frames), `--capture FILE` (save the OpenGL
framebuffer on exit), `--spp N` (stop accumulating at N; default 4096).

**Viewer controls**: left-drag orbit, mouse wheel zoom, W/A/S/D/Q/E move, `1`-`5`
switch built-in scene, `R` reset view, `[` / `]` exposure, Space pause, `P` save PNG,
Esc quit. The window title shows the samples per pixel and time per pass. The image is
rendered at `--width` (default 640) and scaled to the window.

Built-in scenes: `materials`, `cornell`, `random`, `roughness`, `furnace`.

## Scene files

Line-based text; `#` starts a comment. Example: [`scenes/cornell.scene`](scenes/cornell.scene).

```
name   <name>
aspect <w> <h>                      # default image aspect
depth  <max bounces>
camera lookfrom x y z lookat x y z [vup x y z] [vfov deg] [aperture a] [focus dist]
background constant r g b
background sky  horizon_r g b  zenith_r g b
material <name> lambertian r g b
material <name> metal      r g b roughness          # r g b = F0
material <name> dielectric ior [tint_r g b]
material <name> pbr        r g b metallic roughness
material <name> emissive   r g b [twosided]         # radiance
sphere x y z radius <material>                      # negative radius = inward normals (hollow glass)
quad   qx qy qz  ux uy uz  vx vy vz <material>      # parallelogram; emits towards cross(u,v)
```

Every emissive sphere or quad is automatically used for light sampling.

## Code layout

```
include/math/vector.h, math/ray.h   Vec3 / Ray
include/rng.h, sampling.h           PCG32, ONB, hemisphere/cone sampling, GGX D/G1/G2, VNDF
include/material.h                  Lambertian, Metal (GGX), Dielectric, DiffuseLight, PBRMaterial
include/sphere.h, quad.h, bvh.h     geometry (+ light sampling pdfs), BVH
include/scene.h, camera.h           scene container / environment, thin-lens camera
src/renderer.cpp                    path tracer, progressive multithreaded renderer, tone mapping
src/scene_loader.cpp                built-in scenes and the scene-file parser
src/image_io.cpp                    PNG (stb_image_write) and PPM output
src/main.cpp                        CLI, headless mode, GLFW/OpenGL viewer
tests/test_main.cpp                 test suite (run through CTest)
```

## Verification

Logs of the commands used to check this project are in [`verification/`](verification/):

- `logs/01_configure.txt`, `logs/02_build.txt`: configure + build (GUI included).
- `logs/03_ctest.txt`: full CTest run.
- `logs/04_renders.txt`: headless renders of the images above (time, mean luminance,
  NaN/Inf counts).
- `logs/05_gui_run.txt` + `gui/gui_capture_materials_quarter.png`: the viewer launched with
  `--frames 40 --capture ...`. The capture is a `glReadPixels` read of the window's back
  buffer after 40 progressive frames (40 spp), downscaled 4x (to the render resolution), so it
  shows what the GL path drew. Interactive controls (mouse/keys) were not exercised
  automatically.
- `logs/06_mutation_testing.txt`: all rounds of mutation testing of the test suite (deliberate bugs
  injected into the math/material/integrator code, and which tests caught them).
- `logs/07_nee_bias_experiment.txt`: extra NEE-vs-BSDF and glass-furnace runs with
  more samples.

What the physics tests check:
- **White furnace**: a closed object in a uniform environment `Le = 0.5`. A Lambertian
  albedo-1 sphere, a mirror with F0 = 1, a glass sphere, and a cluster of 7 overlapping
  white spheres (many inter-reflections plus Russian roulette) all reproduce `Le` (within
  about 1e-4). Single-scattering GGX loses some energy to masking (about 10% at
  roughness 0.5) but never exceeds `Le`.
- **BSDF consistency**: for each non-delta material and several view angles, the
  importance-sampled albedo matches the albedo from integrating `eval()` with
  uniform sampling; `pdf()` integrates to the probability that a sample is valid; and
  each sample weight equals `eval/pdf`.
- **NEE + MIS is unbiased**: mean image radiance with light sampling equals that with
  pure BSDF sampling (8 independent seeds each, compared using their standard errors),
  including a scene with three lights of different shapes and power and a large nearby
  light where both pdfs are comparable. The tolerance is purely statistical (4 combined
  standard errors).

Mutation testing (`logs/06_mutation_testing.txt`): 28 deliberate bugs were injected
(for example GGX D/G terms, pdfs, Fresnel, refraction sign, intersection root order, MIS
weights, Russian roulette, light pdfs, camera FOV, sRGB curve, image flip). Round 1 killed
22 of them. The 6 survivors led to new tests (exiting-dielectric Fresnel, a multi-light
NEE scene, camera/orientation and tone-mapping tests, mirror tint). Round 2 re-ran those
6 against the strengthened suite and all 6 were killed. After an independent audit
(whose own mutants exposed gaps: sRGB applied twice, horizontal flip, wrong sampled pdf,
hollow glass, GGX/mirror Fresnel angles, one-sided emitters, tinted reflection, CLI
validation), tests were added for each, and the full suite was re-run with 40 mutants.
Round 3 killed 38; one mutant definition was broken (fixed and re-run) and one subtle MIS
bias survived until a large-area-light scene was added. After round 4 all 40 are killed. (Only the survivors were re-run
in round 2. The mutants were hand-picked, so this shows the tests are sensitive to these
kinds of bugs; it does not prove the code is bug-free.)

## Known limitations / caveats

- Microfacet models are single-scattering, so rough metals get darker than a
  multiple-scattering model would predict (visible in the `roughness` scene).
- Dielectric Fresnel uses Schlick's approximation, not the exact Fresnel equations.
  There is no radiance scaling by eta^2 across interfaces (it cancels for closed objects
  viewed from outside).
- Caustics (light -> specular -> diffuse) are only found by BSDF sampling, so they
  converge slowly and appear as speckle/fireflies at low sample counts.
- The viewer uses legacy OpenGL 1.1 (one textured quad), so no extension loader is
  needed. The previous `lib/glad` directory was a non-functional placeholder and
  has been removed. ImGui (referenced by the old build files but never present) is not used.
- Each frame in the viewer renders one sample per pixel on the main thread (using all
  worker threads), so the UI stays interactive only while one pass is fast. Lower
  `--width` for complex scenes.
- Only spheres and quads, no triangle meshes or textures.
- TODO (viewer): the original ImGui-based design planned numeric editing of the camera
  (look-from / look-at), field of view, max depth and samples per pixel in an on-screen
  panel. The new viewer has no on-screen panel: these are set with command-line flags
  (`--depth`, `--spp`, `--width`, scene files for camera/FOV) and with mouse/keyboard
  orbit, zoom and move. An ImGui panel for numeric editing is not implemented yet.

## License

TODO: no license has been chosen for this project yet. Third-party code keeps its own
license: GLFW (zlib/libpng license) and stb_image_write (MIT or public domain, see the
end of the header). Both are downloaded at configure time and are not checked into
this repository.
