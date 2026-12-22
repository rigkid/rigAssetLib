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

Model weights: `scanModelLane(cat, rigkit::appPaths::getSharedModelsDir("llm"), {".gguf"})` indexes one
lane of the per-user model store (see the AI lanes contract) and `modelFiles(cat)` lists what is
on disk. The catalog JSON lives in the lane folder, so tags and favorites are shared by every app.

Chrome lives in **rigAssetUi**.

## Style

Format first-party `src/` and `examples/` with clang-format before commit (never `third_party/`).

```bash
./tools/format.sh
./tools/install-hooks.sh    # once per clone - pre-commit formats staged C/C++
```

Hooks only look for `clang-format` on PATH and warn, without formatting, when it is missing. Put it on PATH:

- **Windows:** install [LLVM](https://github.com/llvm/llvm-project/releases) (enable "Add LLVM to the system PATH"), or `winget install LLVM.LLVM`, then open a new shell. Confirm: `clang-format --version`.
- **macOS:** `brew install clang-format`
- **Linux:** `sudo apt install clang-format`

From a RigKit host checkout, `./tools/install-hooks.sh` wires every pack repo. Full policy: [RigKit packs Style](https://github.com/rigkid/RigKit/blob/main/packs/README.md#style).

[API/docs](https://rigkid.github.io/rigAssetLib/)
