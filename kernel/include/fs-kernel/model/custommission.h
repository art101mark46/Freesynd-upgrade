#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace fs_knl {

struct CustomMission {
    static constexpr int minSize = 16;
    static constexpr int maxSize = 128;
    int width = minSize;
    int height = minSize;
    static constexpr int layers = 12;
    using Cell = std::array<int, 3>;
    enum Marker { Agent1, Agent2, Agent3, Agent4, CivilianArea, Hostile, Extraction, RivalStart, CaptureTarget, RivalExtraction, MarkerCount };
    enum Goal { Extract, DefeatHostile, DefeatThenExtract, RivalRace };
    enum GuardPolicy { HostileToAll, Neutral, AlliedWithPlayer, AlliedWithRival, RandomGuards };
    static constexpr int maxPlacements = 24;
    struct Placement { Cell cell; int value; };
    std::vector<Placement> civilianAreas;
    std::vector<Placement> hostiles;

    CustomMission() : tiles(width * height * layers, 0) {
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                tile(x, y, 0) = 13;
        markers.fill(Cell{-1, -1, -1});
    }

    uint8_t &tile(int x, int y, int z) { return tiles[index(x, y, z)]; }
    uint8_t tile(int x, int y, int z) const { return tiles[index(x, y, z)]; }
    bool contains(const Cell &cell) const {
        return cell[0] >= 0 && cell[0] < width && cell[1] >= 0 && cell[1] < height &&
            cell[2] >= 0 && cell[2] < layers - 1;
    }

    void resize(int newWidth, int newHeight) {
        if (newWidth < minSize || newWidth > maxSize || newHeight < minSize || newHeight > maxSize ||
            (newWidth == width && newHeight == height)) return;
        std::vector<uint8_t> resized(newWidth * newHeight * layers, 0);
        for (int y = 0; y < newHeight; ++y)
            for (int x = 0; x < newWidth; ++x) {
                auto target = resized.begin() + (y * newWidth + x) * layers;
                if (x < width && y < height) std::copy_n(tiles.begin() + index(x, y, 0), layers, target);
                else *target = 13;
            }
        tiles = std::move(resized);
        width = newWidth;
        height = newHeight;
        for (auto &marker : markers)
            if (!contains(marker)) marker = {-1, -1, -1};
        auto outside = [&](const Placement &placement) { return !contains(placement.cell); };
        std::erase_if(civilianAreas, outside);
        std::erase_if(hostiles, outside);
    }

    std::array<Cell, MarkerCount> markers;
    std::string title;
    std::string briefing;
    std::string targets;
    Goal goal = Extract;
    GuardPolicy guardPolicy = HostileToAll;
    unsigned guardRandomMask = 15;
    bool protectCivilians = false;
    int hostileType = 0;
    int civilianCount = 3;

private:
    int index(int x, int y, int z) const { return (y * width + x) * layers + z; }
    std::vector<uint8_t> tiles;
};

}
