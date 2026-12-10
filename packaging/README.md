# Publishing ArgPresets in Qt Creator

Qt Creator installs C++ plugins from the [extension registry](https://github.com/qt-creator/extension-registry). The registry does not build the plugin. It points at `.7z` archives on a GitHub release, each with a sha256.

Read the Qt Extension Publisher Agreement linked from the [Extending Qt Creator manual](https://doc.qt.io/qtcreator-extending/distributing-plugins.html) before opening the registry pull request.

## 1. Put this repository on GitHub

Create an empty repository `lukinalexeyg/ArgPresets` (the `Url` in `src/ArgPresets.json.in` already uses that name). From this directory:

```bat
git remote add origin https://github.com/lukinalexeyg/ArgPresets.git
git push -u origin main
```

## 2. Publish the binaries

The workflow [`.github/workflows/build_cmake.yml`](../.github/workflows/build_cmake.yml) builds against Qt Creator **21.0.0** / Qt **6.12.1**. Archive names and the git tag use the plugin version (`ARGPRESETS_VERSION`, default **21.0.0**), which is the `Version` field in `ArgPresets.json`. Dependency versions in that file stay on the Creator version. `CompatVersion` stays the Creator compatibility version.

Push a tag that matches the plugin version:

```bat
git tag v21.0.0
git push origin v21.0.0
```

The release job (`permissions: contents: write`, so the token can upload) attaches:

- `ArgPresets-21.0.0-Windows-x64.7z`
- `ArgPresets-21.0.0-Windows-arm64.7z`
- `ArgPresets-21.0.0-Linux-x64.7z`
- `ArgPresets-21.0.0-Linux-arm64.7z`
- `ArgPresets-21.0.0-macOS-universal.7z`
- `ArgPresets.json` (plugin metadata; same on every platform)

`21.0.0` in those names is `ARGPRESETS_VERSION`, not a second copy of the Creator version. To ship another plugin version, set `ARGPRESETS_VERSION` to the same value in `CMakeLists.txt` and in the workflow env, then tag `v` plus that value. `make_extension_json.py` reads `Version` from the generated metadata and expects `ArgPresets-<Version>-<platform>.7z` on the release `v<Version>`.

Each `.7z` is an install prefix: `lib/qtcreator/plugins/` holds the plugin library. Qt Creator's **Extensions** mode installs that layout. A missing platform is simply absent from the registry entry; do not invent a hash for an archive that was not built.

## 3. Fill the registry file

Download the release assets into one directory, then:

```bat
python packaging/make_extension_json.py --metadata path\to\ArgPresets.json --archives path\to\the\7z\files
```

This writes `packaging/out/lukinalexeyg.argpresets/extension.json`. Hashes are computed from the local files and must match the GitHub assets. The registry CI rejects a mismatch (`scripts/fixhashes.js` in the registry repo recomputes them).

## 4. Open the registry pull request

1. Fork [qt-creator/extension-registry](https://github.com/qt-creator/extension-registry).
2. Copy the generated file to `registry/lukinalexeyg.argpresets/extension.json` (`<VendorId>.<plugin id>`).
3. Commit, push the fork, and open a pull request. The folder name and `info.id` / `info.vendor_id` must match.

To try the entry before it is merged, add the fork archive under **Preferences → Extensions → Repository URLs**:

`https://github.com/<you>/extension-registry/archive/refs/heads/<branch>.tar.gz`

Then install **Argument Presets** from **Extensions**.

## Local install without the registry

**Extensions → Install Extension** accepts one of the `.7z` files directly. **Help → About Plugins → Install Plugin** accepts the bare plugin library. The library must be built with the same Qt and the same MSVC/GCC/Clang ABI as that Qt Creator.
