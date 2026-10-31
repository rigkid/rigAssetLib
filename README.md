# rigAssetLib

Offline asset catalog. Files stay on disk. The catalog holds a stable ULID, one
category, free tags, a label, and a favorite flag. No ImGui and no GPU.

The host names the JSON file, the roots, the skip folders, and how a new file
gets its category. KidVJ uses `<userData>/user/library.json`. A later material
or game app uses the same catalog with different roots.

```cpp
#include "Catalog.h"

rigkit::asset::Catalog cat;
cat.setPath(userData + "/user/library.json");
cat.addRoot({"clips", "Media", clipsDir, {".png", ".plate"}});
cat.setSkipFolders({".cache", ".recovery"});
cat.reconcile();
cat.save();
```

Reconcile walks each root and assigns an id the first time `root` + `rel` is
seen. A missing file stays until delete or relink, so a favorite and its id
survive an unplugged drive.

Rename updates `rel` and any same-stem companion the host listed. The id does
not change. Relink points the same id at a new path. Delete removes the file
and the record. New folder creates a directory under a root.

Search matches name, label, tag, and category. Tags stay free.

Chrome lives in **rigAssetUi**.
