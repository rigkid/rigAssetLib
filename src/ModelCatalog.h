#pragma once

#include <string>
#include <vector>

#include "Catalog.h"

namespace rigkit {
namespace asset {

/**
 * @brief Index one lane folder of the shared model store with a Catalog.
 * @details Usage: `scanModelLane(cat, AppPaths::getSharedModelsDir("llm"), {".gguf"})`, then read
 * `modelFiles(cat)`. The catalog JSON sits in the lane folder (`.rigkit-catalog.json`), so ids,
 * tags, and favorites are shared by every RigKit app that uses the folder. Walks the disk once
 * per call - run it from a Refresh button or setup, never per frame. Does not create the lane
 * folder and does not download anything.
 * @param extensions Lower-case with the dot, e.g. `{".gguf"}`. Empty accepts every file.
 * @return false when @p dir does not exist (the catalog is left empty).
 */
bool scanModelLane(Catalog& cat, const std::string& dir,
				   const std::vector<std::string>& extensions);

/** @brief Absolute paths of the model files the catalog found on disk, sorted by path. */
std::vector<std::string> modelFiles(const Catalog& cat);

} // namespace asset
} // namespace rigkit
