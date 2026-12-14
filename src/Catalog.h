#pragma once

#include "AssetRecord.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace rigkit {
namespace asset {

/**
 * @brief JSON catalog of assets under named roots.
 * @details The host owns the file path. Reconcile walks disk and assigns an id
 * the first time a root + rel is seen. Missing records stay until delete or
 * relink. No ImGui.
 */
class Catalog {
  public:
	void setPath(std::string path);
	const std::string& path() const { return m_path; }

	bool load();
	bool save();

	void addRoot(AssetRoot root);
	void clearRoots();
	/** @brief Drop records for `rootId`. Does not delete files. */
	void forgetAssets(const std::string& rootId);
	const std::vector<AssetRoot>& roots() const { return m_roots; }
	const AssetRoot* findRoot(const std::string& id) const;

	void setSkipFolders(std::vector<std::string> names);
	void setCategories(std::vector<std::string> names);
	const std::vector<std::string>& categories() const { return m_categories; }
	void setClassify(ClassifyFn fn);

	CatalogPrefs& prefs() { return m_prefs; }
	const CatalogPrefs& prefs() const { return m_prefs; }

	void reconcile();

	/** @brief Insert or refresh a virtual-root record (cameras). Marks present. */
	const AssetRecord* upsertVirtual(AssetRecord rec);

	const std::vector<AssetRecord>& assets() const { return m_assets; }
	const AssetRecord* findById(const std::string& id) const;
	AssetRecord* findById(const std::string& id);
	const AssetRecord* findByRootRel(const std::string& root, const std::string& rel) const;
	const AssetRecord* findByAbsolute(const std::string& absPath) const;

	std::string absolutePath(const AssetRecord& rec) const;
	bool present(const AssetRecord& rec) const;

	std::vector<std::string> listSubdirs(const std::string& rootId,
										 const std::string& folderRel) const;
	std::vector<const AssetRecord*> listFolder(const std::string& rootId,
											   const std::string& folderRel) const;
	std::vector<const AssetRecord*> search(const std::string& query, const std::string& category,
										   const std::string& rootId) const;
	std::vector<const AssetRecord*> favorites() const;

	bool setFavorite(const std::string& id, bool on);
	bool setTags(const std::string& id, std::vector<std::string> tags);
	bool setLabel(const std::string& id, std::string label);
	bool setCategory(const std::string& id, std::string category);

	/**
	 * @brief Rename the file stem (extension stays). Companions move with it.
	 * @return false and a reason when the name is empty or already taken.
	 */
	bool rename(const std::string& id, const std::string& newStem, std::string& err);
	bool remove(const std::string& id, std::string& err);
	bool relink(const std::string& id, const std::string& absPath, std::string& err);
	bool mkdir(const std::string& rootId, const std::string& folderRel, const std::string& name,
			   std::string& err);
	bool removeFolder(const std::string& rootId, const std::string& folderRel, std::string& err);

	/** @brief Fill empty tag lists from a filename or relative-path map. */
	void applyTagMap(const std::unordered_map<std::string, std::vector<std::string>>& tags);

	/** @brief Tags keyed by relative path, for a show-bundle sidecar. */
	std::unordered_map<std::string, std::vector<std::string>> tagMap() const;

	int epoch() const { return m_epoch; }

  private:
	void rebuildIndex();
	void markDirty();
	void walkRoot(const AssetRoot& root);
	void walkDir(const AssetRoot& root, const std::string& absDir, const std::string& rel);
	bool skipDirName(const std::string& name) const;
	bool acceptFile(const AssetRoot& root, const std::string& ext) const;
	bool isCompanion(const AssetRoot& root, const std::string& ext) const;
	void takeFile(const AssetRoot& root, const std::string& rel);
	bool underRoot(const std::string& absPath, const AssetRoot& root, std::string& relOut) const;
	void moveCompanions(const AssetRoot& root, const std::string& fromAbs,
						const std::string& toAbs);
	void deleteCompanions(const AssetRoot& root, const std::string& absPath);
	AssetRecord* mutableById(const std::string& id);

	/** @brief Invalidate listing caches when the epoch has moved. */
	void syncListingCaches() const;

	std::string m_path;
	// Listing results are reused until the epoch moves (any mutation bumps it);
	// rescan/reconcile therefore refreshes them, steady frames do no disk I/O.
	mutable int m_listingEpoch = -1;
	mutable std::unordered_map<std::string, std::vector<std::string>> m_subdirCache;
	mutable std::string m_folderKey;
	mutable std::vector<const AssetRecord*> m_folderCache;
	mutable std::string m_searchKey;
	mutable std::vector<const AssetRecord*> m_searchCache;
	std::vector<AssetRoot> m_roots;
	std::vector<std::string> m_skipFolders;
	std::vector<std::string> m_categories;
	ClassifyFn m_classify;
	CatalogPrefs m_prefs;
	std::vector<AssetRecord> m_assets;
	std::unordered_map<std::string, std::size_t> m_byId;
	std::unordered_map<std::string, std::size_t> m_byRootRel;
	std::unordered_set<std::string> m_present;
	int m_epoch = 0;
	bool m_dirty = false;
};

} // namespace asset
} // namespace rigkit
