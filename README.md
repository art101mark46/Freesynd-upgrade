# FreeSynd 0.9 community modifications

This source snapshot builds on [FreeSynd](https://freesynd.sourceforge.io/), the open-source engine for the original Bullfrog Syndicate. It includes a live Map Designer, campaign terrain previews and duplication, a recon drone, display and camera updates, and replacement corporation artwork.

You need **compatible Syndicate PC data from your own copy**. FreeSynd loads the installed `DATA` directory at runtime. See [INSTALL](INSTALL) for how to set `data_dir` on your platform.

## Build from source

Use CMake 3.28 or newer, a C++20 toolchain with `std::format`, Ninja, and Conan 2. The build uses SDL2 and SDL2_image. SDL2_ttf enables the modern menu font, and SDL2_mixer enables audio. The [installation guide](INSTALL) covers dependencies, presets, and platform paths.

Start by configuring a Conan profile from the compiler environment you want to use.

```sh
conan profile detect
```

| Platform | Configure preset | Build preset |
| --- | --- | --- |
| Windows x64 with MSVC | `ninja-msvc-x64-release` | `build-ninja-msvc-x64-release` |
| Linux x64 | `ninja-linux-x64-release` | `build-gcc-x64-release` |
| macOS on Apple Silicon | `ninja-clang-arm64-release` | `build-ninja-x86-arm64-release` |

Run `cmake --preset <configure-preset>`, then `cmake --build --preset <build-preset>`. The macOS build produces an app bundle. On Windows and Linux, use `cmake --install build/<configure-preset>` to install the executable and its FreeSynd resources. On Windows, pass `-DSDL2_ttf_DIR=<path-to-the-package-cmake-directory>` when configuring if CMake cannot find SDL2_ttf.

This snapshot was tested on Windows x64 with `-DUSE_SDL_MIXER=OFF -DBUILD_TESTING=OFF`. The Linux and macOS configurations still need native build and launch checks.

## Play and edit

- **Ctrl+F6** switches menu fonts. Put `menu-font.ttf` or `menu-font.otf` next to `user.conf` to use your own font.
- **Ctrl+Shift+1–4** on the top number row assigns the current squad selection to a group. **Shift+1–4** or a click on a portrait's group badge recalls it. Recall twice quickly to centre the camera on the group.
- **Main Menu → Map Designer** opens the custom mission editor. Use **Buildings → Campaign maps** to browse campaign terrain, capture buildings, or duplicate terrain into a new draft.
- **Rival Corporation** can be playtested locally against the AI. To try it, copy the [example mission](examples/mission-Rival%20Corporation%20Demo.txt) next to `user.conf` and open it in Map Designer.

See [changes.md](changes.md) for feature details and controls. Upstream credits are in [AUTHORS](AUTHORS), and the upstream documentation is in [README](README).

## Licences

FreeSynd's source is distributed under the GNU General Public License as described in [COPYING](COPYING) and the source file headers. The bundled Barlow font has its own [SIL Open Font License](data/custom/fonts/OFL.txt). See [ARTWORK.md](ARTWORK.md) for the assets used by this snapshot.
