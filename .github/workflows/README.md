# GitHub Actions

`build_cmake.yml` is the Qt Creator 21 plugin-wizard workflow, filled in for this repository.

It builds ArgPresets on Windows (x64 and arm64), Linux (x64 and arm64), and macOS (universal) against Qt **6.12.1** and Qt Creator **21.0.0**. Each push uploads `.7z` artifacts. A tag `v21.0.0` also publishes those archives on the GitHub release of that tag.

The archives are what Qt Creator installs from the [extension registry](https://github.com/qt-creator/extension-registry). See [packaging/README.md](../../packaging/README.md).

`QT_VERSION` and `QT_CREATOR_VERSION` at the top of the workflow must stay on a pair that Qt ships together. A plugin built for one Creator version does not load in another.

`--no-sbom` is passed to Qt Creator's `build_plugin.py`. This plugin does not ship Qt's SBOM license set, and the registry only needs the plugin library inside the `.7z`.
