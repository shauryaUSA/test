# test

Two C++ projects. Each folder is self-contained, with its own build, tests and README.

## [pbr-raytracer/](pbr-raytracer/)

A physically based, multithreaded CPU path tracer in C++17. It has GGX metal, glass,
emissive and metallic/roughness materials, next-event estimation with multiple
importance sampling, a BVH, an OpenGL viewer and a headless PNG mode.

![Materials scene](pbr-raytracer/images/materials.png)

## [code-generator/](code-generator/)

A generator that turns a YAML description of a binary message protocol into C++17
encoder, decoder and message headers. It covers fixed fields, constants, length fields,
optional fields and repeating groups, with bounds-checked decoding.

## Building

Each project builds with CMake from its own folder, for example:

```
cd pbr-raytracer
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
```

See each folder's README for requirements and details.
