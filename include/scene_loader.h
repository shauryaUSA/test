#ifndef SCENE_LOADER_H
#define SCENE_LOADER_H

#include <string>
#include <vector>

#include "scene.h"

// Names of the built-in scenes, in GUI hot-key order (keys 1..N).
std::vector<std::string> builtin_scene_names();

// Build a built-in scene by name. Returns false if the name is unknown.
bool make_builtin_scene(const std::string& name, Scene& out);

// Parse a text scene description (see scenes/README in the repo / README.md).
// On failure returns false and writes a message (with line number) to `error`.
bool parse_scene_text(const std::string& text, Scene& out, std::string& error);
bool load_scene_file(const std::string& path, Scene& out, std::string& error);

// Built-in name or path to a .scene file.
bool load_scene(const std::string& name_or_path, Scene& out, std::string& error);

#endif // SCENE_LOADER_H
