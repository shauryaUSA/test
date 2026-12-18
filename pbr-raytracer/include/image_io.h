#ifndef IMAGE_IO_H
#define IMAGE_IO_H

#include <cstdint>
#include <string>
#include <vector>

// Write an 8-bit RGB image (row-major, top row first). Format chosen by
// extension: .png (stb_image_write) or .ppm (binary P6). Returns success.
bool write_image(const std::string& path, int width, int height, const std::vector<uint8_t>& rgb);

// Read a binary P6 PPM (8-bit). Returns success.
bool read_ppm(const std::string& path, int& width, int& height, std::vector<uint8_t>& rgb);

#endif // IMAGE_IO_H
