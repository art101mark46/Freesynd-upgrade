/*
 *  FreeSynd - a remake of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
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

#ifndef ENGINE_LOGOMANAGER_H
#define ENGINE_LOGOMANAGER_H

#include <map>
#include <memory>
#include <vector>

#include "fs-utils/common.h"
#include "fs-engine/enginecommon.h"
#include "fs-utils/misc/singleton.h"
#include "fs-engine/gfx/fstexture.h"

namespace fs_eng {

/*!
 * This class manages the logo sprites and proposes a method to display a logo.
 * Supports custom PNGs and original game logos.
 */
class LogoManager : public Singleton<LogoManager>{
public:
    /*! Max number of colors for logos.*/
    static const int kMaxColour;

    //! Initialize logoManager by loading the logos
    void loadLogos(const fs_eng::Palette &palette);

    //! Convert a palette index from a legacy save to a corporation colour ID.
    int colourIdFromLegacyPalette(int paletteIndex) const;
    FSColor corporationColour(int colourId) const;
    int adjacentLogo(int logoId, bool forward) const;
    //! Draws a logo at given position with the given color in big format or not
    void draw(Point2D pos, int logoId, int colourIdx, bool big);

private:
    void loadStockLogos();

    Palette palette_{};
    int stockCount_ = 0;
    std::unique_ptr<FSTexture> stockTexture_;
    struct CustomLogo {
        std::unique_ptr<FSTexture> texture;
        Point2D size;
    };
    std::map<int, CustomLogo> customLogos_;
    std::vector<int> logoChoices_;
};

}

#define g_LogoMgr    fs_eng::LogoManager::singleton()

#endif //ENGINE_LOGOMANAGER_H
