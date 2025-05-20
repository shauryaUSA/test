// Placeholder for glad.c - Real GLAD source should be here
// This minimal content allows CMake to "build" the glad library
// without the actual GLAD implementation.
// In a real scenario, this would be the full GLAD loader source.

#include <glad/glad.h> // Should be lib/glad/include/glad/glad.h

// Minimal dummy implementation for gladLoadGLLoader to allow linking of main.cpp
// if main.cpp calls it. The real glad.c would have the actual implementation.
int gladLoadGLLoader(GLADloadproc loader) {
    (void)loader; // Suppress unused parameter warning
    // In a real GLAD, this function would load OpenGL function pointers.
    // Returning 1 to indicate success, though no actual loading happens here.
    return 1; 
}
