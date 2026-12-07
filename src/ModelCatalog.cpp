#include "ModelCatalog.h"

#include <algorithm>
#include <filesystem>

namespace rigkit {
namespace asset {

bool scanModelLane(Catalog& cat, const std::string& dir,
				   const std::vector<std::string>& extensions) {
	namespace fs = std::filesystem;
	cat.clearRoots();
	std::error_code ec;
	if (dir.empty() || !fs::is_directory(dir, ec)) {
		return false;
	}
	cat.setPath((fs::path(dir) / ".rigkit-catalog.json").string());
	cat.load();
	AssetRoot root;
	root.id = "models";
	root.label = "Models";
	root.directory = dir;
	root.extensions = extensions;
	cat.addRoot(std::move(root));
	cat.reconcile();
	cat.save();
	return true;
}

std::vector<std::string> modelFiles(const Catalog& cat) {
	std::vector<std::string> out;
	for (const auto& rec : cat.assets()) {
		if (cat.present(rec)) {
			out.push_back(cat.absolutePath(rec));
		}
	}
	std::sort(out.begin(), out.end());
	return out;
}

} // namespace asset
} // namespace rigkit
