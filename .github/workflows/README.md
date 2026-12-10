# GitHub Actions

`build_cmake.yml` is the Qt Creator 21 plugin-wizard workflow, filled in for this repository.

It builds ArgPresets on Windows (x64 and arm64), Linux (x64 and arm64), and macOS (universal) against Qt **6.12.1** and Qt Creator **21.0.0**. It runs on every `push` and `pull_request`. A GitHub release is still created only for a ref under `tags/v`.

## Versions

| Variable | Role |
| --- | --- |
| `QT_VERSION` / `QT_CREATOR_VERSION` | Qt and Qt Creator the plugin is built against. Dependency metadata stays on the Creator version. |
| `ARGPRESETS_VERSION` | Plugin metadata `Version`. Archives are `ArgPresets-<ARGPRESETS_VERSION>-<platform>.7z`. |

`ARGPRESETS_VERSION` defaults to **21.0.0** and is passed to CMake as `-DARGPRESETS_VERSION`. Keep it in sync with the `ARGPRESETS_VERSION` cache default in `CMakeLists.txt`. A plugin built for one Creator version does not load in another. Changing `QT_CREATOR_VERSION` retargets the build; it does not bump the plugin version.

Push a tag `v<ARGPRESETS_VERSION>` (for the default, `v21.0.0`). The release job names the GitHub release from that tag and uploads the archives. It sets `permissions: contents: write` so `GITHUB_TOKEN` can publish the release. The archives are what Qt Creator installs from the [extension registry](https://github.com/qt-creator/extension-registry). See [packaging/README.md](../../packaging/README.md).

## Tests

On the `linux_x64` matrix entry, after the package build, CI configures a separate `build-tests` tree with `-DWITH_TESTS=ON` against the downloaded Qt and Qt Creator dev package, builds `tst_argpresets` and `tst_argquoting`, and runs `ctest`. `tst_argpresets` is `QTEST_APPLESS_MAIN`. `tst_argquoting` links Qt Creator's `Utils` library and checks template quoting against Qt Creator's own argument splitter, with both Windows and Unix rules.

## Notes

`lukka/get-cmake` is pinned to `v4.5.1`; it installs the CMake version in `CMAKE_VERSION`. Older action releases (for example `v3.29.6`) have no `win32-arm64` entry in their catalog, so the Windows arm64 job fails there. `--no-sbom` is passed to Qt Creator's `build_plugin.py`. This plugin does not ship Qt's SBOM license set, and the registry only needs the plugin library inside the `.7z`.
