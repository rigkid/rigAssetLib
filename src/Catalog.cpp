#include "Catalog.h"

#include "Ulid.h"

#include "core/json.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <spdlog/spdlog.h>

namespace rigkit {
namespace asset {
namespace {

namespace fs = std::filesystem;

std::string asciiLower(std::string s) {
	std::transform(s.begin(), s.end(), s.begin(),
				   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return s;
}

std::string slashRel(std::string rel) {
	for (char& c : rel) {
		if (c == '\\') {
			c = '/';
		}
	}
	while (rel.size() >= 2 && rel[0] == '.' && rel[1] == '/') {
		rel.erase(0, 2);
	}
	while (!rel.empty() && rel.front() == '/') {
		rel.erase(rel.begin());
	}
	return rel;
}

bool relSkipped(const AssetRoot& root, const std::string& rel) {
	if (root.skipRel.empty() || rel.empty()) {
		return false;
	}
	const std::string key = asciiLower(slashRel(rel));
	for (const auto& raw : root.skipRel) {
		const std::string skip = asciiLower(slashRel(raw));
		if (skip.empty()) {
			continue;
		}
		if (key == skip || key.rfind(skip + "/", 0) == 0) {
			return true;
		}
	}
	return false;
}

std::string parentRel(const std::string& rel) {
	const auto slash = rel.find_last_of('/');
	if (slash == std::string::npos) {
		return {};
	}
	return rel.substr(0, slash);
}

std::string fileName(const std::string& rel) {
	const auto slash = rel.find_last_of('/');
	return slash == std::string::npos ? rel : rel.substr(slash + 1);
}

std::string stemOf(const std::string& name) {
	const auto dot = name.find_last_of('.');
	if (dot == std::string::npos || dot == 0) {
		return name;
	}
	return name.substr(0, dot);
}

std::string extOf(const std::string& name) {
	const auto dot = name.find_last_of('.');
	if (dot == std::string::npos || dot == 0) {
		return {};
	}
	return asciiLower(name.substr(dot));
}

std::string rootRelKey(const std::string& root, const std::string& rel) {
	return root + "\n" + rel;
}

bool containsI(const std::string& hay, const std::string& needleLower) {
	if (needleLower.empty()) {
		return true;
	}
	return asciiLower(hay).find(needleLower) != std::string::npos;
}

bool hasTagI(const std::vector<std::string>& tags, const std::string& needleLower) {
	for (const auto& t : tags) {
		if (containsI(t, needleLower)) {
			return true;
		}
	}
	return false;
}

void appendTag(std::vector<std::string>& tags, std::string t) {
	while (!t.empty() && std::isspace(static_cast<unsigned char>(t.front()))) {
		t.erase(t.begin());
	}
	while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) {
		t.pop_back();
	}
	if (t.empty()) {
		return;
	}
	const std::string low = asciiLower(t);
	for (const auto& have : tags) {
		if (asciiLower(have) == low) {
			return;
		}
	}
	tags.push_back(std::move(t));
}

bool atomicWrite(const std::string& path, const std::string& text, std::string& error) {
	std::error_code ec;
	const fs::path dest(path);
	fs::create_directories(dest.parent_path(), ec);
	const fs::path tmp = dest.string() + ".tmp";
	const fs::path bak = dest.string() + ".bak";
	{
		std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
		if (!out) {
			error = "could not write " + tmp.string();
			return false;
		}
		out << text;
		out.flush();
		if (!out) {
			error = "failed flushing " + tmp.string();
			return false;
		}
	}
	if (fs::exists(dest, ec)) {
		fs::copy_file(dest, bak, fs::copy_options::overwrite_existing, ec);
		if (ec) {
			error = "could not keep bak " + bak.string() + ": " + ec.message();
			return false;
		}
		fs::remove(dest, ec);
	}
	fs::rename(tmp, dest, ec);
	if (ec) {
		error = "could not replace " + dest.string() + ": " + ec.message();
		return false;
	}
	return true;
}

} // namespace

void Catalog::setPath(std::string path) {
	m_path = std::move(path);
}

void Catalog::addRoot(AssetRoot root) {
	for (auto& ext : root.extensions) {
		ext = asciiLower(ext);
		if (!ext.empty() && ext.front() != '.') {
			ext.insert(ext.begin(), '.');
		}
	}
	for (auto& ext : root.companionExts) {
		ext = asciiLower(ext);
		if (!ext.empty() && ext.front() != '.') {
			ext.insert(ext.begin(), '.');
		}
	}
	for (auto& existing : m_roots) {
		if (existing.id == root.id) {
			existing = std::move(root);
			return;
		}
	}
	m_roots.push_back(std::move(root));
}

void Catalog::clearRoots() {
	m_roots.clear();
}

void Catalog::forgetAssets(const std::string& rootId) {
	if (rootId.empty()) {
		return;
	}
	const auto old = m_assets.size();
	m_assets.erase(std::remove_if(m_assets.begin(), m_assets.end(),
								  [&](const AssetRecord& rec) {
									  if (rec.root != rootId) {
										  return false;
									  }
									  m_present.erase(rec.id);
									  return true;
								  }),
				   m_assets.end());
	if (m_assets.size() == old) {
		return;
	}
	rebuildIndex();
	markDirty();
}

const AssetRoot* Catalog::findRoot(const std::string& id) const {
	for (const auto& r : m_roots) {
		if (r.id == id) {
			return &r;
		}
	}
	return nullptr;
}

void Catalog::setSkipFolders(std::vector<std::string> names) {
	m_skipFolders = std::move(names);
}

void Catalog::setCategories(std::vector<std::string> names) {
	m_categories = std::move(names);
}

void Catalog::setClassify(ClassifyFn fn) {
	m_classify = std::move(fn);
}

void Catalog::rebuildIndex() {
	m_byId.clear();
	m_byRootRel.clear();
	for (std::size_t i = 0; i < m_assets.size(); ++i) {
		m_byId[m_assets[i].id] = i;
		m_byRootRel[rootRelKey(m_assets[i].root, m_assets[i].rel)] = i;
	}
}

void Catalog::markDirty() {
	m_dirty = true;
	++m_epoch;
}

bool Catalog::load() {
	m_assets.clear();
	m_present.clear();
	rebuildIndex();
	if (m_path.empty()) {
		return false;
	}
	std::ifstream in(m_path);
	if (!in) {
		return false;
	}
	json j;
	try {
		j = json::parse(in, nullptr, false);
	} catch (const std::exception& e) {
		spdlog::warn("[rigAssetLib] failed to parse {}: {}", m_path, e.what());
		return false;
	}
	if (j.is_discarded() || !j.is_object()) {
		return false;
	}
	if (j.contains("prefs") && j["prefs"].is_object()) {
		const auto& p = j["prefs"];
		m_prefs.view = p.value("view", std::string{"columns"});
		m_prefs.columns = p.value("columns", 4);
		m_prefs.treeWidth = p.value("treeWidth", -1.f);
		m_prefs.lastFolder = p.value("lastFolder", std::string{});
		m_prefs.category = p.value("category", std::string{});
		if (m_prefs.columns < 2) {
			m_prefs.columns = 2;
		}
		if (m_prefs.columns > 12) {
			m_prefs.columns = 12;
		}
		if (m_prefs.view != "list") {
			m_prefs.view = "columns";
		}
	}
	if (j.contains("assets") && j["assets"].is_array()) {
		for (const auto& row : j["assets"]) {
			if (!row.is_object()) {
				continue;
			}
			AssetRecord rec;
			rec.id = row.value("id", std::string{});
			rec.root = row.value("root", std::string{});
			rec.rel = slashRel(row.value("rel", std::string{}));
			rec.category = row.value("category", std::string{});
			rec.label = row.value("label", std::string{});
			rec.favorite = row.value("favorite", false);
			if (row.contains("tags") && row["tags"].is_array()) {
				for (const auto& t : row["tags"]) {
					if (t.is_string()) {
						appendTag(rec.tags, t.get<std::string>());
					}
				}
			}
			if (rec.id.empty() || rec.root.empty()) {
				continue;
			}
			m_assets.push_back(std::move(rec));
		}
	}
	rebuildIndex();
	++m_epoch;
	m_dirty = false;
	spdlog::info("[rigAssetLib] loaded {} assets from {}", m_assets.size(), m_path);
	return true;
}

bool Catalog::save() {
	if (m_path.empty()) {
		return false;
	}
	json j;
	j["version"] = 1;
	j["prefs"] = json{{"view", m_prefs.view},
					  {"columns", m_prefs.columns},
					  {"treeWidth", m_prefs.treeWidth},
					  {"lastFolder", m_prefs.lastFolder},
					  {"category", m_prefs.category}};
	j["assets"] = json::array();
	for (const auto& rec : m_assets) {
		json row;
		row["id"] = rec.id;
		row["root"] = rec.root;
		row["rel"] = rec.rel;
		row["category"] = rec.category;
		row["label"] = rec.label;
		row["favorite"] = rec.favorite;
		row["tags"] = rec.tags;
		j["assets"].push_back(std::move(row));
	}
	std::string err;
	if (!atomicWrite(m_path, j.dump(2) + "\n", err)) {
		spdlog::warn("[rigAssetLib] save failed: {}", err);
		return false;
	}
	m_dirty = false;
	return true;
}

const AssetRecord* Catalog::findById(const std::string& id) const {
	const auto it = m_byId.find(id);
	if (it == m_byId.end()) {
		return nullptr;
	}
	return &m_assets[it->second];
}

AssetRecord* Catalog::findById(const std::string& id) {
	return mutableById(id);
}

AssetRecord* Catalog::mutableById(const std::string& id) {
	const auto it = m_byId.find(id);
	if (it == m_byId.end()) {
		return nullptr;
	}
	return &m_assets[it->second];
}

const AssetRecord* Catalog::findByRootRel(const std::string& root, const std::string& rel) const {
	const auto it = m_byRootRel.find(rootRelKey(root, slashRel(rel)));
	if (it == m_byRootRel.end()) {
		return nullptr;
	}
	return &m_assets[it->second];
}

const AssetRecord* Catalog::findByAbsolute(const std::string& absPath) const {
	std::string rel;
	for (const auto& root : m_roots) {
		if (underRoot(absPath, root, rel)) {
			return findByRootRel(root.id, rel);
		}
	}
	return nullptr;
}

std::string Catalog::absolutePath(const AssetRecord& rec) const {
	const AssetRoot* root = findRoot(rec.root);
	if (!root || root->virtualRoot || root->directory.empty()) {
		return rec.rel;
	}
	return (fs::path(root->directory) / fs::path(rec.rel)).string();
}

bool Catalog::present(const AssetRecord& rec) const {
	return m_present.find(rec.id) != m_present.end();
}

bool Catalog::skipDirName(const std::string& name) const {
	if (name.empty() || name[0] == '.') {
		return true;
	}
	for (const auto& skip : m_skipFolders) {
		if (asciiLower(name) == asciiLower(skip)) {
			return true;
		}
	}
	return false;
}

bool Catalog::isCompanion(const AssetRoot& root, const std::string& ext) const {
	for (const auto& c : root.companionExts) {
		if (ext == c) {
			return true;
		}
	}
	return false;
}

bool Catalog::acceptFile(const AssetRoot& root, const std::string& ext) const {
	if (isCompanion(root, ext)) {
		return false;
	}
	if (root.extensions.empty()) {
		return true;
	}
	for (const auto& e : root.extensions) {
		if (ext == e) {
			return true;
		}
	}
	return false;
}

bool Catalog::underRoot(const std::string& absPath, const AssetRoot& root,
						std::string& relOut) const {
	if (root.virtualRoot || root.directory.empty()) {
		return false;
	}
	std::error_code ec;
	const fs::path file = fs::weakly_canonical(fs::path(absPath), ec);
	const fs::path base = fs::weakly_canonical(fs::path(root.directory), ec);
	if (file.empty() || base.empty()) {
		return false;
	}
	const std::string fileS = slashRel(file.generic_string());
	const std::string baseS = slashRel(base.generic_string());
	if (fileS.size() <= baseS.size()) {
		return false;
	}
#ifdef _WIN32
	if (asciiLower(fileS.substr(0, baseS.size())) != asciiLower(baseS)) {
		return false;
	}
#else
	if (fileS.compare(0, baseS.size(), baseS) != 0) {
		return false;
	}
#endif
	if (fileS[baseS.size()] != '/') {
		return false;
	}
	relOut = fileS.substr(baseS.size() + 1);
	return true;
}

void Catalog::takeFile(const AssetRoot& root, const std::string& rel) {
	const std::string key = rootRelKey(root.id, rel);
	const auto found = m_byRootRel.find(key);
	if (found != m_byRootRel.end()) {
		AssetRecord& rec = m_assets[found->second];
		if (rec.category.empty() && m_classify) {
			rec.category = m_classify(root, rel);
		}
		m_present.insert(rec.id);
		return;
	}
	AssetRecord rec;
	rec.id = makeUlid();
	rec.root = root.id;
	rec.rel = rel;
	if (m_classify) {
		rec.category = m_classify(root, rel);
	}
	m_present.insert(rec.id);
	m_byId[rec.id] = m_assets.size();
	m_byRootRel[key] = m_assets.size();
	m_assets.push_back(std::move(rec));
	m_dirty = true;
}

void Catalog::walkDir(const AssetRoot& root, const std::string& absDir, const std::string& rel) {
	std::error_code ec;
	for (const auto& entry : fs::directory_iterator(absDir, ec)) {
		if (ec) {
			break;
		}
		const std::string name = entry.path().filename().string();
		if (entry.is_directory(ec)) {
			if (skipDirName(name)) {
				continue;
			}
			const std::string childRel = rel.empty() ? name : rel + "/" + name;
			if (relSkipped(root, childRel)) {
				continue;
			}
			walkDir(root, entry.path().string(), slashRel(childRel));
			continue;
		}
		if (!entry.is_regular_file(ec)) {
			continue;
		}
		const std::string ext = asciiLower(entry.path().extension().string());
		if (!acceptFile(root, ext)) {
			continue;
		}
		const std::string childRel = rel.empty() ? name : rel + "/" + name;
		if (relSkipped(root, childRel)) {
			continue;
		}
		takeFile(root, slashRel(childRel));
	}
}

void Catalog::walkRoot(const AssetRoot& root) {
	if (root.virtualRoot || root.directory.empty()) {
		return;
	}
	std::error_code ec;
	if (!fs::exists(root.directory, ec)) {
		return;
	}
	walkDir(root, root.directory, {});
}

void Catalog::reconcile() {
	m_present.clear();
	const std::size_t before = m_assets.size();
	for (const auto& root : m_roots) {
		walkRoot(root);
	}
	if (m_assets.size() != before) {
		rebuildIndex();
		markDirty();
	} else {
		++m_epoch;
	}
}

const AssetRecord* Catalog::upsertVirtual(AssetRecord rec) {
	rec.rel = slashRel(rec.rel);
	if (rec.rel.empty()) {
		return nullptr;
	}
	if (auto* existing = const_cast<AssetRecord*>(findByRootRel(rec.root, rec.rel))) {
		if (existing->label.empty() && !rec.label.empty()) {
			existing->label = rec.label;
		}
		if (existing->category.empty() && !rec.category.empty()) {
			existing->category = rec.category;
		}
		m_present.insert(existing->id);
		return existing;
	}
	if (rec.id.empty()) {
		rec.id = makeUlid();
	}
	if (rec.category.empty() && m_classify) {
		if (const AssetRoot* root = findRoot(rec.root)) {
			rec.category = m_classify(*root, rec.rel);
		}
	}
	m_present.insert(rec.id);
	m_byId[rec.id] = m_assets.size();
	m_byRootRel[rootRelKey(rec.root, rec.rel)] = m_assets.size();
	m_assets.push_back(std::move(rec));
	markDirty();
	return &m_assets.back();
}

void Catalog::syncListingCaches() const {
	if (m_listingEpoch == m_epoch) {
		return;
	}
	m_listingEpoch = m_epoch;
	m_subdirCache.clear();
	m_folderKey.clear();
	m_folderCache.clear();
	m_searchKey.clear();
	m_searchCache.clear();
}

std::vector<std::string> Catalog::listSubdirs(const std::string& rootId,
											  const std::string& folderRel) const {
	syncListingCaches();
	const std::string cacheKey = rootId + '\n' + folderRel;
	if (const auto it = m_subdirCache.find(cacheKey); it != m_subdirCache.end()) {
		return it->second;
	}
	std::vector<std::string> out;
	const AssetRoot* root = findRoot(rootId);
	if (!root || root->virtualRoot || root->directory.empty()) {
		return out;
	}
	const fs::path dir =
		folderRel.empty() ? fs::path(root->directory) : fs::path(root->directory) / folderRel;
	std::error_code ec;
	for (const auto& entry : fs::directory_iterator(dir, ec)) {
		if (ec || !entry.is_directory(ec)) {
			continue;
		}
		const std::string name = entry.path().filename().string();
		if (skipDirName(name)) {
			continue;
		}
		const std::string childRel = folderRel.empty() ? name : slashRel(folderRel) + "/" + name;
		if (relSkipped(*root, childRel)) {
			continue;
		}
		out.push_back(name);
	}
	std::sort(out.begin(), out.end());
	m_subdirCache[cacheKey] = out;
	return out;
}

std::vector<const AssetRecord*> Catalog::listFolder(const std::string& rootId,
													const std::string& folderRel) const {
	syncListingCaches();
	const std::string cacheKey = rootId + '\n' + folderRel;
	if (cacheKey == m_folderKey) {
		return m_folderCache;
	}
	std::vector<const AssetRecord*> out;
	const std::string folder = slashRel(folderRel);
	for (const auto& rec : m_assets) {
		if (rec.root != rootId) {
			continue;
		}
		if (parentRel(rec.rel) != folder) {
			continue;
		}
		out.push_back(&rec);
	}
	std::sort(out.begin(), out.end(), [](const AssetRecord* a, const AssetRecord* b) {
		const std::string na = a->label.empty() ? fileName(a->rel) : a->label;
		const std::string nb = b->label.empty() ? fileName(b->rel) : b->label;
		if (na != nb) {
			return na < nb;
		}
		return a->rel < b->rel;
	});
	m_folderKey = cacheKey;
	m_folderCache = out;
	return out;
}

std::vector<const AssetRecord*> Catalog::search(const std::string& query,
												const std::string& category,
												const std::string& rootId) const {
	syncListingCaches();
	const std::string cacheKey = query + '\n' + category + '\n' + rootId;
	if (cacheKey == m_searchKey) {
		return m_searchCache;
	}
	std::vector<const AssetRecord*> out;
	const std::string q = asciiLower(query);
	for (const auto& rec : m_assets) {
		if (!rootId.empty() && rec.root != rootId) {
			continue;
		}
		if (!category.empty() && rec.category != category) {
			continue;
		}
		const std::string name = rec.label.empty() ? fileName(rec.rel) : rec.label;
		if (!q.empty() && !containsI(name, q) && !containsI(rec.rel, q) &&
			!containsI(rec.category, q) && !hasTagI(rec.tags, q)) {
			continue;
		}
		out.push_back(&rec);
	}
	std::sort(out.begin(), out.end(), [](const AssetRecord* a, const AssetRecord* b) {
		const std::string na = a->label.empty() ? fileName(a->rel) : a->label;
		const std::string nb = b->label.empty() ? fileName(b->rel) : b->label;
		return na < nb;
	});
	m_searchKey = cacheKey;
	m_searchCache = out;
	return out;
}

std::vector<const AssetRecord*> Catalog::favorites() const {
	std::vector<const AssetRecord*> out;
	for (const auto& rec : m_assets) {
		if (rec.favorite) {
			out.push_back(&rec);
		}
	}
	std::sort(out.begin(), out.end(), [](const AssetRecord* a, const AssetRecord* b) {
		const std::string na = a->label.empty() ? fileName(a->rel) : a->label;
		const std::string nb = b->label.empty() ? fileName(b->rel) : b->label;
		return na < nb;
	});
	return out;
}

bool Catalog::setFavorite(const std::string& id, bool on) {
	AssetRecord* rec = mutableById(id);
	if (!rec || rec->favorite == on) {
		return false;
	}
	rec->favorite = on;
	markDirty();
	return true;
}

bool Catalog::setTags(const std::string& id, std::vector<std::string> tags) {
	AssetRecord* rec = mutableById(id);
	if (!rec) {
		return false;
	}
	std::vector<std::string> clean;
	for (auto& t : tags) {
		appendTag(clean, std::move(t));
	}
	if (clean == rec->tags) {
		return true;
	}
	rec->tags = std::move(clean);
	markDirty();
	return true;
}

bool Catalog::setLabel(const std::string& id, std::string label) {
	AssetRecord* rec = mutableById(id);
	if (!rec) {
		return false;
	}
	rec->label = std::move(label);
	markDirty();
	return true;
}

bool Catalog::setCategory(const std::string& id, std::string category) {
	AssetRecord* rec = mutableById(id);
	if (!rec) {
		return false;
	}
	rec->category = std::move(category);
	markDirty();
	return true;
}

void Catalog::moveCompanions(const AssetRoot& root, const std::string& fromAbs,
							 const std::string& toAbs) {
	const fs::path from(fromAbs);
	const fs::path to(toAbs);
	std::error_code ec;
	for (const auto& ext : root.companionExts) {
		fs::path src = from;
		src.replace_extension(ext);
		if (!fs::is_regular_file(src, ec)) {
			continue;
		}
		fs::path dest = to;
		dest.replace_extension(ext);
		fs::rename(src, dest, ec);
	}
}

void Catalog::deleteCompanions(const AssetRoot& root, const std::string& absPath) {
	const fs::path file(absPath);
	std::error_code ec;
	for (const auto& ext : root.companionExts) {
		fs::path src = file;
		src.replace_extension(ext);
		if (fs::is_regular_file(src, ec)) {
			fs::remove(src, ec);
		}
	}
}

bool Catalog::rename(const std::string& id, const std::string& newStem, std::string& err) {
	err.clear();
	AssetRecord* rec = mutableById(id);
	if (!rec) {
		err = "Unknown asset";
		return false;
	}
	std::string stem = newStem;
	while (!stem.empty() && std::isspace(static_cast<unsigned char>(stem.front()))) {
		stem.erase(stem.begin());
	}
	while (!stem.empty() && std::isspace(static_cast<unsigned char>(stem.back()))) {
		stem.pop_back();
	}
	if (stem.empty() || stem.find('/') != std::string::npos ||
		stem.find('\\') != std::string::npos) {
		err = "Need a file name";
		return false;
	}
	const AssetRoot* root = findRoot(rec->root);
	if (root && root->virtualRoot) {
		rec->label = stem;
		markDirty();
		return true;
	}
	const std::string oldName = fileName(rec->rel);
	const std::string ext = extOf(oldName);
	const std::string newName = stem + ext;
	if (newName == oldName) {
		return true;
	}
	const std::string parent = parentRel(rec->rel);
	const std::string newRel = parent.empty() ? newName : parent + "/" + newName;
	if (findByRootRel(rec->root, newRel)) {
		err = "A file with that name is already in the library";
		return false;
	}
	if (root && !root->directory.empty()) {
		const fs::path from = fs::path(root->directory) / rec->rel;
		const fs::path to = fs::path(root->directory) / newRel;
		std::error_code ec;
		if (fs::exists(to, ec)) {
			err = "That name is already used on disk";
			return false;
		}
		fs::rename(from, to, ec);
		if (ec) {
			err = ec.message();
			return false;
		}
		moveCompanions(*root, from.string(), to.string());
	}
	rec->rel = newRel;
	rebuildIndex();
	markDirty();
	return true;
}

bool Catalog::remove(const std::string& id, std::string& err) {
	err.clear();
	const auto it = m_byId.find(id);
	if (it == m_byId.end()) {
		err = "Unknown asset";
		return false;
	}
	AssetRecord rec = m_assets[it->second];
	const AssetRoot* root = findRoot(rec.root);
	if (root && !root->virtualRoot && !root->directory.empty()) {
		const fs::path file = fs::path(root->directory) / rec.rel;
		std::error_code ec;
		if (fs::is_regular_file(file, ec)) {
			fs::remove(file, ec);
			if (ec) {
				err = ec.message();
				return false;
			}
		}
		deleteCompanions(*root, file.string());
	}
	m_assets.erase(m_assets.begin() + static_cast<std::ptrdiff_t>(it->second));
	m_present.erase(id);
	rebuildIndex();
	markDirty();
	return true;
}

bool Catalog::relink(const std::string& id, const std::string& absPath, std::string& err) {
	err.clear();
	AssetRecord* rec = mutableById(id);
	if (!rec) {
		err = "Unknown asset";
		return false;
	}
	std::string rel;
	for (const auto& root : m_roots) {
		if (underRoot(absPath, root, rel)) {
			rec->root = root.id;
			rec->rel = rel;
			if (m_classify && rec->category.empty()) {
				rec->category = m_classify(root, rel);
			}
			m_present.insert(rec->id);
			rebuildIndex();
			markDirty();
			return true;
		}
	}
	err = "File is outside a library folder";
	return false;
}

bool Catalog::mkdir(const std::string& rootId, const std::string& folderRel,
					const std::string& name, std::string& err) {
	err.clear();
	const AssetRoot* root = findRoot(rootId);
	if (!root || root->virtualRoot || root->directory.empty()) {
		err = "Cannot create a folder here";
		return false;
	}
	std::string stem = name;
	while (!stem.empty() && std::isspace(static_cast<unsigned char>(stem.front()))) {
		stem.erase(stem.begin());
	}
	while (!stem.empty() && std::isspace(static_cast<unsigned char>(stem.back()))) {
		stem.pop_back();
	}
	if (stem.empty() || stem.find('/') != std::string::npos ||
		stem.find('\\') != std::string::npos || skipDirName(stem)) {
		err = "Need a folder name";
		return false;
	}
	const std::string rel = folderRel.empty() ? stem : slashRel(folderRel) + "/" + stem;
	std::error_code ec;
	fs::create_directories(fs::path(root->directory) / rel, ec);
	if (ec) {
		err = ec.message();
		return false;
	}
	return true;
}

bool Catalog::removeFolder(const std::string& rootId, const std::string& folderRel,
						   std::string& err) {
	err.clear();
	const AssetRoot* root = findRoot(rootId);
	if (!root || root->virtualRoot || root->directory.empty()) {
		err = "Cannot delete this folder";
		return false;
	}
	const std::string folder = slashRel(folderRel);
	if (folder.empty()) {
		err = "Cannot delete a library root";
		return false;
	}
	if (skipDirName(fileName(folder))) {
		err = "That folder stays";
		return false;
	}
	const fs::path dir = fs::path(root->directory) / folder;
	std::error_code ec;
	if (fs::exists(dir, ec)) {
		fs::remove_all(dir, ec);
		if (ec) {
			err = ec.message();
			return false;
		}
	}
	const std::string prefix = folder + "/";
	m_assets.erase(std::remove_if(m_assets.begin(), m_assets.end(),
								  [&](const AssetRecord& rec) {
									  return rec.root == rootId &&
											 (rec.rel == folder || rec.rel.rfind(prefix, 0) == 0);
								  }),
				   m_assets.end());
	rebuildIndex();
	markDirty();
	return true;
}

void Catalog::applyTagMap(const std::unordered_map<std::string, std::vector<std::string>>& tags) {
	bool any = false;
	for (auto& rec : m_assets) {
		if (!rec.tags.empty()) {
			continue;
		}
		auto it = tags.find(rec.rel);
		if (it == tags.end()) {
			it = tags.find(fileName(rec.rel));
		}
		if (it == tags.end()) {
			continue;
		}
		for (const auto& t : it->second) {
			appendTag(rec.tags, t);
		}
		any = true;
	}
	if (any) {
		markDirty();
	}
}

std::unordered_map<std::string, std::vector<std::string>> Catalog::tagMap() const {
	std::unordered_map<std::string, std::vector<std::string>> out;
	for (const auto& rec : m_assets) {
		if (!rec.tags.empty()) {
			out[rec.rel] = rec.tags;
		}
	}
	return out;
}

} // namespace asset
} // namespace rigkit
