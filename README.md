# ArgPresets

Qt Creator plugin by **lukinalexeyg** that stores **named run-argument presets** per project, plus optional `{placeholder}` templates. Choosing a preset writes it into the **active Run Configuration** `Arguments` field (`ArgumentsAspect::setArguments`). After that, the usual Run / Debug (Ctrl+R) uses the new string.

There is no stock Qt Creator extension for this. Cloning a Run Configuration duplicates the whole config; ArgPresets only switches the argument line.

| | |
| --- | --- |
| Plugin id | `argpresets` |
| Display name | Argument Presets |
| Author / Vendor | **lukinalexeyg** |
| VendorId | `lukinalexeyg` |
| Url | https://github.com/lukinalexeyg/ArgPresets |
| License | [MIT](LICENSE) |
| Menu | **Tools → Argument Presets**: Open Run Settings (Alt+Shift+A), Export Presets…, Import Presets…, Help |
| Settings key | `ArgPresets` |
| Qt Creator | **21.0.0** |
| Plugin version | **21.0.0** (`ARGPRESETS_VERSION`; archive names and the `v*` release tag) |
| Qt | **6.12.1**, same ABI as that Creator build |

An entry in the [Qt Creator extension registry](https://github.com/qt-creator/extension-registry) lives at `registry/lukinalexeyg.argpresets`. How to cut a release and open that pull request is in [packaging/README.md](packaging/README.md).

## What you get

The primary UI sits on **Projects → Run Settings**, next to **Command line arguments**:

- Combo of named presets (shows `(custom)` when Arguments does not match a preset)
- **Save** — store the current Arguments as a named preset (written immediately to the project `.user` file)
- **Edit** — change the selected named preset (name + arguments); disabled for `(custom)`
- **Duplicate** — copy the selected named preset with a unique name
- **Delete** — remove the selected named preset
- **Export** — write this project's named presets to a JSON file (`name` + `arguments` only). The save dialog starts in Documents, not in the project tree, because arguments may contain secrets in plain text
- **Import** — merge a JSON file (up to 1 MB) into this project (fresh ids; duplicate names get a numeric suffix) and report how many presets were added
- **Use template** — unified dialog: browse / create / duplicate / edit a template, fill `{placeholders}`, write the result into Arguments
- **Help** — same text as **Tools → Argument Presets → Help** (also **Help → About Plugins** when ArgPresets is selected)

Named presets also appear as a column in the left-sidebar Project / Kit / Build selector. The list starts with **None** (clears Arguments and selects `(custom)`). Locator filter **`ap`** (Ctrl+K, then `ap` and a space) lists this project's named presets; Enter applies one, **None** clears arguments.

Presets are stored **per project** as a JSON array in `Project::namedSettings("ArgPresets")` and flushed with `Project::saveSettings()` into the `.user` file (usually not in git). Older `presetsJson` / `snippets` payloads are migrated on load. Templates are **global** in `ICore::settings()` under the `ArgPresets` group (`TemplatesJson`; an older `Templates` array is still read).

Passwords in presets are stored in plain text, same as Qt Creator’s Arguments field. v1 does not encrypt them. Secret template fields use password echo mode with an **eye** button to show or hide the value.

### Optional templates

A template is a pattern, not a ready-made argument line. **Use template** opens a single flow: if there are no templates it jumps to Add Template; otherwise Browse (New / Duplicate / Edit / Delete / Use). Use fills placeholders; the result can be applied and optionally saved as a preset.

```
--api-host {host} --api-user {user} --api-password {password} {?--test}
```

- `{name}` — text field
- `{name=default}` — text field with default
- `{?--flag}` — checkbox; inserts `--flag` when checked
- names containing `password` / `passwd` / `secret` / `token` use a password echo mode with an eye toggle
- a name used more than once shows a single field (first occurrence; a later default fills in if the first has none) and every occurrence is replaced
- text values are quoted with the rules of the run configuration's device OS (the OS Qt Creator uses to split the Arguments line), so each value reaches the program unchanged:
  - Windows: values with whitespace, `"` or a cmd operator (`& | < > ( ) ^`) are wrapped in double quotes, with `\"` for embedded quotes (and backslashes before a quote doubled); e.g. `C:\Program Files\x` becomes `"C:\Program Files\x"`.
  - Linux / macOS: values with whitespace, quotes, `\` or shell syntax (`$ ; & | * ? ~` …) are wrapped in single quotes, with `'\''` for an embedded `'`; e.g. `it's me` becomes `'it'\''s me'`.
  - Other values are inserted unchanged. Flags are inserted as-is, so quote them yourself inside the flag if needed.
  - If the pattern already puts a placeholder inside quotes (`"{path}"`, `--out="{dir}/log"`, and on Linux / macOS also `'{path}'`), those quotes are kept and the value is only escaped for them, so the quotes are not doubled.
  - `%` is still expanded by Qt Creator on Windows, as in a manually typed Arguments field.
- invalid names such as `{1abc}` stay literal text

## Prerequisites

1. Qt Creator **21.0.0** with the **Plugin Development** package.
   - Headers: `include/qtcreator/src`, `.../src/libs`, `.../src/plugins`
   - Plugin import libs: `lib/qtcreator/plugins` (`Core`, `ProjectExplorer`)
   - Core import libs next to `qtcreator` (`Utils`, `ExtensionSystem`, `Aggregation`)
2. The **same Qt 6.12.1 and the same compiler** that built that Creator. A MinGW or Debug CRT plugin will not load into the official binary.
3. CMake **3.16+**. qmake is a Windows-only alternative (the import-library step is a PowerShell script).

Do not commit machine-absolute prefixes. Pass them on the CMake command line, or copy `qmake/qtcreator.local.pri.example` to gitignored `qmake/qtcreator.local.pri`.

## Build with CMake

From the repository root. `CMAKE_PREFIX_PATH` is the Qt Creator install (the one that contains `lib/cmake/QtCreator`) and the matching Qt kit.

```bat
cmake -S . -B build -G Ninja ^
  -DCMAKE_BUILD_TYPE=RelWithDebInfo ^
  -DCMAKE_PREFIX_PATH="<QtCreator>;<Qt>"
cmake --build build
```

Without Ninja, use JOM or the Visual Studio generator, still **RelWithDebInfo** or **Release**.

`add_qtc_plugin(ArgPresets)` links `QtCreator::Core` and `QtCreator::ProjectExplorer`. The plugin JSON is generated from `src/ArgPresets.json.in`. `Version` is `${ARGPRESETS_VERSION}` (CMake cache, default **21.0.0**; override with `-DARGPRESETS_VERSION=`). `CompatVersion` stays `${IDE_VERSION_COMPAT}`. Dependency versions stay the Qt Creator `${IDE_VERSION}` via `${IDE_PLUGIN_DEPENDENCIES}`. Source paths use `PROJECT_SOURCE_DIR`, so this tree can be configured as a CMake subproject.

Creator 21's `Utils` library and several ProjectExplorer headers depend on **Qt TaskTree**. The official Creator package ships `Qt6TaskTree` next to the Creator binary. If the Qt kit does not ship the TaskTree CMake package, this project:

- defines an imported `Qt6::TaskTree` target so CMake can configure
- uses the header shims in `third_party/qt-tasktree-compat` and fetches [qt/qttasktree](https://github.com/qt/qttasktree) tag **6.12.1** into gitignored `third_party/qttasktree` (headers only; that project is not added as a subdirectory)

Those upstream sources stay under their own Qt license. They are not part of this MIT tree. The TaskTree library itself is still the one shipped with Qt Creator.

On Windows, CMake generates an import library from `Qt6TaskTree.dll` for the target architecture (`x64` or `arm64`). On other platforms, if compatibility mode is on and no TaskTree library is available, CMake warns that linking may fail with unresolved QtTaskTree symbols. Install the Qt TaskTree module (Qt 6.11+) or point `CMAKE_PREFIX_PATH` at a Qt prefix that provides it.

The plugin library is:

`build/lib/qtcreator/plugins/` (Windows and Linux) or `build/Qt Creator.app/Contents/PlugIns` (macOS).

CMake also defines a **RunQtCreator** target that starts that Creator with `-pluginpath` pointing at the plugin output directory.

Optional unit tests (they do not start Qt Creator). `tst_argpresets` needs only Qt Core. `tst_argquoting` links Qt Creator's `Utils` library and checks that every template value survives Qt Creator's own argument splitting with Windows and Unix rules:

```bat
cmake -S . -B build -DWITH_TESTS=ON ...
cmake --build build
ctest --test-dir build --output-on-failure
```

## Build with qmake (Windows)

There is **no** `qtcreatorplugin.pri` in Qt Creator 7+. `ArgPresets.pro` is standalone and includes `qmake/qtcreator_paths.pri`.

1. Copy `qmake/qtcreator.local.pri.example` to `qmake/qtcreator.local.pri` and set `QTC_INSTALL`, **or** set the `QTC_INSTALL` environment variable, **or** rely on autodetection of `C:/Qt/Tools/QtCreator/lib/cmake/QtCreator/QtCreatorConfig.cmake`.
2. Open `ArgPresets.pro` in Qt Creator, select the **Qt 6.12.1 + MSVC 64-bit** kit that matches Creator, **Release** (or RelWithDebInfo).
3. Build.

Command line (after `vcvars64.bat`):

```bat
set QTC_INSTALL=C:/Qt/Tools/QtCreator
qmake ArgPresets.pro
jom
```

`DESTDIR` is the qmake build directory, so the DLL is ready for `-pluginpath`. JSON is generated from the same `src/ArgPresets.json.in`. `ARGPRESETS_VERSION` defaults to 21.0.0 (`qmake ARGPRESETS_VERSION=1.2.0` overrides it). The Windows import library is built with `-Machine x64` or `-Machine arm64`, taken from `QMAKE_TARGET.arch` or `QT_ARCH`.

qmake also needs the TaskTree headers under `third_party/qttasktree`. Configuring CMake once fetches them; otherwise:

```bat
git clone --depth 1 --branch v6.12.1 https://github.com/qt/qttasktree.git third_party/qttasktree
```

## Load the plugin

Start a second Qt Creator 21 so your daily settings stay untouched (`-tcs` is optional):

```bat
qtcreator -pluginpath <build>/lib/qtcreator/plugins
```

Or build the CMake `RunQtCreator` target.

Check **Help → About Plugins** for **ArgPresets**. Then:

1. Open a project that has a Run Configuration with an Arguments field.
2. Open **Projects → Run Settings**. The presets row sits next to **Command line arguments**.
3. **Save** the current arguments as a preset, create a second preset, switch with the combo, then Run.

If the plugin does not load: kit mismatch (Qt version / MSVC vs MinGW / Debug vs Release), missing Plugin Development headers or libs, or `-pluginpath` pointing at the wrong folder (the directory that contains the plugin library, not the repository root).

## Continuous integration

[`.github/workflows/build_cmake.yml`](.github/workflows/build_cmake.yml) builds the installable `.7z` archives for Windows, Linux, and macOS on every push and pull request. Archive names use the plugin version: `ArgPresets-<ARGPRESETS_VERSION>-<platform>.7z` (default `21.0.0`). The Linux x64 job also configures with `-DWITH_TESTS=ON` and runs `ctest` (both test executables). Tag `v<ARGPRESETS_VERSION>` (default `v21.0.0`) publishes those archives as a GitHub release. They are the files the extension registry links to.
