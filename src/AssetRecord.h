#pragma once

#include <functional>
#include <string>
#include <vector>

namespace rigkit {
namespace asset {

/**
 * @brief One library item. Identity is `id`; the file is `root` + `rel`.
 * @details Presence is computed on scan, not stored. A missing file keeps this
 * record so favorites and tags survive an unplugged drive.
 */
struct AssetRecord {
	std::string id;
	std::string root;
	std::string rel;
	std::string category;
	std::vector<std::string> tags;
	std::string label;
	bool favorite = false;
};

/**
 * @brief A content folder the catalog walks, or a virtual bag (cameras).
 * @details Empty `directory` means virtual: the host upserts records, reconcile
 * does not walk disk. `extensions` empty means every regular file except
 * companions. `companionExts` are renamed and deleted with the same stem, and
 * never become their own records.
 */
struct AssetRoot {
	std::string id;
	std::string label;
	std::string directory;
	std::vector<std::string> extensions;
	std::vector<std::string> companionExts;
	bool virtualRoot = false;
	/// Slash-separated relative paths this root does not walk. A directory hides its children.
	std::vector<std::string> skipRel;
};

/**
 * @brief Browser prefs stored in the same JSON as the records.
 */
struct CatalogPrefs {
	std::string view = "columns";
	int columns = 4;
	float treeWidth = -1.f; ///< < 96 px: browser uses 22% of the pane. A drag stores pixels.
	std::string lastFolder;
	std::string category;
};

using ClassifyFn = std::function<std::string(const AssetRoot& root, const std::string& rel)>;

} // namespace asset
} // namespace rigkit
