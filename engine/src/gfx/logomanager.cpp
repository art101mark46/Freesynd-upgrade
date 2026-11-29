/*
 *  FreeSynd - a remake of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2010  Bohdan Stelmakh <chamel@users.sourceforge.net>
 *   Copyright (C) 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as 
 *  published by the Free Software Foundation, either version 3 of the
 *  License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of 
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *  See the GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>. 
 * 
 */

#include "fs-engine/gfx/logomanager.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <string>

#include "fs-utils/log/log.h"
#include "fs-utils/io/file.h"
#include "fs-engine/system/system.h"

namespace fs_eng {

namespace {

constexpr int kStockSlots = 40;
constexpr int kStockSize = 32;
constexpr int kAtlasColumns = 32;

constexpr PaletteMenuColorIndex kLegacyColours[] = {
    kMenuPaletteColorRed, kMenuPaletteColorBlueGrey, kMenuPaletteColorOrange,
    kMenuPaletteColorLightOrange, kMenuPaletteColorYellow, kMenuPaletteColorWhiteBlue,
    kMenuPaletteColorLightBrown, kMenuPaletteColorDarkBlue
};

// IDs are saved by position. Append new colours to preserve existing selections.
constexpr FSColor kExtraColours[] = {
    {29, 182, 171, 255},   // Teal
    {65, 218, 235, 255},   // Cyan
    {65, 128, 242, 255},   // Cobalt
    {128, 104, 245, 255},  // Indigo
    {171, 89, 230, 255},   // Violet
    {239, 87, 185, 255},   // Magenta
    {240, 152, 192, 255},  // Rose
    {137, 39, 73, 255},    // Burgundy
    {63, 192, 102, 255},   // Emerald
    {174, 224, 73, 255},   // Lime
    {111, 153, 80, 255},   // Olive
    {181, 190, 199, 255},  // Silver
};

std::string lowerAscii(std::string name) {
    for (char &c : name) {
        if (c >= 'A' && c <= 'Z') {
            c += 'a' - 'A';
        }
    }
    return name;
}

int logoIdForName(const std::string &name) {
    if (name.size() == 7 && name.starts_with("logo-") &&
        name[5] >= '0' && name[5] <= '3' && name[6] >= '0' && name[6] <= '9') {
        return (name[5] - '0') * 10 + name[6] - '0';
    }

    // Save files store a signed 32-bit ID. Keep custom IDs positive and separate
    // from legacy slots, and derive them from the filename so ordering can change.
    uint32_t hash = 2166136261u;
    for (unsigned char c : name) {
        hash = (hash ^ c) * 16777619u;
    }
    return static_cast<int>(0x40000000u | (hash & 0x3fffffffu));
}

Point2D stockPosition(int id) {
    return {id % kAtlasColumns * kStockSize, id / kAtlasColumns * kStockSize};
}

} // namespace

const int LogoManager::kMaxColour = std::size(kLegacyColours) + std::size(kExtraColours);

void LogoManager::loadLogos(const Palette &palette) {
    palette_ = palette;
    customLogos_.clear();
    logoChoices_.clear();
    stockTexture_.reset();
    stockCount_ = 0;

    std::vector<std::filesystem::path> directories{
        fs_utl::File::getFreesyndDataFullPath("custom/logos")
    };
    if (const char *customDirectory = std::getenv("FREESYND_LOGO_DIR");
        customDirectory && *customDirectory) {
        directories.emplace_back(customDirectory);
    }
    std::filesystem::path configPath;
    fs_utl::File::getUserConfFullPath(configPath);
    if (!configPath.empty()) {
        directories.push_back(configPath.parent_path() / "logos");
    }

    // Sort by normalized filename so the picker and ID collision handling are predictable.
    std::map<std::string, int> customIds;
    for (const auto &directory : directories) {
        std::error_code error;
        std::map<std::string, std::filesystem::path> pngPaths;
        for (std::filesystem::directory_iterator it(directory, error), end;
             !error && it != end; it.increment(error)) {
            std::error_code statusError;
            if (it->is_regular_file(statusError) &&
                lowerAscii(it->path().extension().string()) == ".png") {
                const auto stem = it->path().stem().u8string();
                const auto name = lowerAscii(std::string(stem.begin(), stem.end()));
                const auto [entry, inserted] = pngPaths.emplace(name, it->path());
                if (!inserted && it->path() < entry->second) {
                    entry->second = it->path();
                }
            }
        }
        // Recognize a complete one-based pack without reinterpreting partial
        // zero-based replacements or named extras.
        std::map<std::string, int> oneBasedSlots;
        if (!pngPaths.contains("logo-00") && !pngPaths.contains("logo-0")) {
            for (int slot = 0; slot < kStockSlots; ++slot) {
                const auto name = "logo-" + std::to_string(slot + 1);
                if (!pngPaths.contains(name)) {
                    oneBasedSlots.clear();
                    break;
                }
                oneBasedSlots.emplace(name, slot);
            }
        }

        for (const auto &[name, path] : pngPaths) {
            const auto slot = oneBasedSlots.find(name);
            if (!oneBasedSlots.empty() && slot == oneBasedSlots.end() &&
                logoIdForName(name) < kStockSlots) {
                continue; // Zero-padded duplicates in a one-based pack.
            }
            const int id = slot == oneBasedSlots.end() ? logoIdForName(name) : slot->second;
            if (id >= kStockSlots && customLogos_.contains(id) && !customIds.contains(name)) {
                FSERR(Log::k_FLG_GFX, "LogoManager", "loadLogos",
                      ("Conflicting logo ID for %s", name.c_str()))
                continue;
            }
            auto texture = g_System.createTexture();
            const auto utf8Path = path.u8string();
            Point2D size{};
            if (!texture->loadPng(reinterpret_cast<const char *>(utf8Path.c_str()), size)) {
                FSERR(Log::k_FLG_GFX, "LogoManager", "loadLogos",
                      ("Could not load logo PNG %s", name.c_str()))
                continue;
            }
            if (id >= kStockSlots) {
                customIds[name] = id;
            }
            customLogos_[id] = {std::move(texture), size};
        }
    }

    for (int id = 0; id < kStockSlots; ++id) {
        if (!customLogos_.contains(id)) {
            loadStockLogos();
            break;
        }
    }
    for (int id = 0; id < kStockSlots; ++id) {
        if (id < stockCount_ || customLogos_.contains(id)) {
            logoChoices_.push_back(id);
        }
    }
    for (const auto &[name, id] : customIds) {
        if (id >= kStockSlots) {
            logoChoices_.push_back(id);
        }
    }
    if (logoChoices_.empty()) {
        logoChoices_.push_back(0);
    }
}

void LogoManager::loadStockLogos() {
    size_t fileSize = 0;
    std::unique_ptr<uint8[]> data(fs_utl::File::loadOriginalFile("mlogos.dat", fileSize));
    constexpr int kLogoPixels = kStockSize * kStockSize;
    if (!data || fileSize < kLogoPixels) {
        return;
    }

    const int count = static_cast<int>(std::min<size_t>(fileSize / kLogoPixels, kStockSlots));
    const int width = kAtlasColumns * kStockSize;
    const int height = (count + kAtlasColumns - 1) / kAtlasColumns * kStockSize;
    std::vector<uint8_t> pixels(width * height, 254);
    for (int id = 0; id < count; ++id) {
        const auto position = stockPosition(id);
        for (int y = 0; y < kStockSize; ++y) {
            std::memcpy(pixels.data() + (position.y + y) * width + position.x,
                        data.get() + id * kLogoPixels + y * kStockSize, kStockSize);
        }
    }

    auto texture = g_System.createTexture();
    if (texture->create8bitsSurfaceFromData(pixels.data(), width, height, 254) &&
        texture->setPalette(palette_) && texture->loadTextureFromSurface()) {
        stockTexture_ = std::move(texture);
        stockCount_ = count;
    }
}

int LogoManager::colourIdFromLegacyPalette(int paletteIndex) const {
    const auto colour = std::find(std::begin(kLegacyColours), std::end(kLegacyColours), paletteIndex);
    return colour == std::end(kLegacyColours) ? 0 : static_cast<int>(colour - std::begin(kLegacyColours));
}

FSColor LogoManager::corporationColour(int colourId) const {
    constexpr int legacyCount = std::size(kLegacyColours);
    if (colourId < 0 || colourId >= kMaxColour) {
        colourId = 0;
    }
    if (colourId >= legacyCount) {
        return kExtraColours[colourId - legacyCount];
    }
    FSColor colour = palette_[kLegacyColours[colourId]];
    colour.a = 255;
    return colour;
}

int LogoManager::adjacentLogo(int logoId, bool forward) const {
    if (logoChoices_.empty()) {
        return logoId;
    }
    const auto selection = std::find(logoChoices_.begin(), logoChoices_.end(), logoId);
    if (forward) {
        return selection == logoChoices_.end() || selection + 1 == logoChoices_.end()
            ? logoChoices_.front() : *(selection + 1);
    }
    return selection == logoChoices_.end() || selection == logoChoices_.begin()
        ? logoChoices_.back() : *(selection - 1);
}

void LogoManager::draw(Point2D pos, int logoId, int colorId, bool big) {
    const int size = big ? 2 * kStockSize : kStockSize;
    g_System.drawFillRect(pos, size, size, corporationColour(colorId));

    if (const auto custom = customLogos_.find(logoId); custom != customLogos_.end()) {
        const auto &[texture, source] = custom->second;
        const int longestSide = std::max(source.x, source.y);
        const int width = std::max(1, static_cast<int>(1LL * source.x * size / longestSide));
        const int height = std::max(1, static_cast<int>(1LL * source.y * size / longestSide));
        const Point2D centered{pos.x + (size - width) / 2, pos.y + (size - height) / 2};
        texture->renderRegion({0, 0}, centered, source.x, source.y, width, height);
    } else if (logoId >= 0 && logoId < stockCount_) {
        stockTexture_->renderRegion(stockPosition(logoId), pos, kStockSize, kStockSize, size, size);
    } else {
        const int inset = size / 4;
        g_System.drawRect({pos.x + inset, pos.y + inset}, size / 2, size / 2,
                          palette_[kMenuPaletteColorWhite]);
    }
}

} // namespace fs_eng

