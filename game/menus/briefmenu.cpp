/*
 *  FreeSynd - a remake of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2010  Bohdan Stelmakh <chamel@users.sourceforge.net>
 *   Copyright (C) 2010, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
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

#include "briefmenu.h"

#include <cassert>

#include "fs-engine/menus/menumanager.h"
#include "core/gamecontroller.h"
#include "menus/gamemenuid.h"

using fs_eng::FontManager;

const Point2D BriefMenu::kMiniMapScreenPos = {504, 220};
const int BriefMenu::kMiniMapWidth = 120;
const int BriefMenu::kMaxLinePerPage = 14;
namespace {
constexpr Point2D kLargePreviewPosition{158, 42};
constexpr int kLargePreviewSize = 320;
constexpr int kPreviewControlsX = 502;
constexpr int kPreviewZoomY = 104;
constexpr int kPreviewBackY = 310;
}

#if 0
#define EXECUTION_SPEED_TIME
#endif
BriefMenu::BriefMenu(fs_eng::MenuManager * m)
        : fs_eng::Menu(m, fs_game_menus::kMenuIdBrief, fs_game_menus::kMenuIdMap, true),
          start_line_(0), p_briefing_(NULL), mm_renderer_(kMiniMapScreenPos) {
    cursorOnShow_ = kMenuCursor;
    
    addStatic(85, 35, 545, "#BRIEF_TITLE", FontManager::SIZE_4, false);
    txtTimeId_ = addStatic(500, 9, "", FontManager::SIZE_2, true);       // Time

    // Briefing scroll button
    nextButId_ = addImageOption(461, 316, fs_eng::Sprite::MSPR_RIGHT_ARROW2_D, fs_eng::Sprite::MSPR_RIGHT_ARROW2_L);
    registerHotKey(fs_eng::kKeyCode_Right, nextButId_);
    prevButId_ = addImageOption(427, 316, fs_eng::Sprite::MSPR_LEFT_ARROW2_D, fs_eng::Sprite::MSPR_LEFT_ARROW2_L);
    registerHotKey(fs_eng::kKeyCode_Left, prevButId_);

    // Accept button
    addOption(17, 347, 128, 25, "#MENU_ACC_BUT", FontManager::SIZE_2, fs_game_menus::kMenuIdSelect);
    // Map button
    addOption(148, 347, 99, 25, "#BRIEF_MAP", FontManager::SIZE_2, fs_game_menus::kMenuIdMap);
    previewButId_ = addOption(252, 347, 160, 25, "MAP PREVIEW", FontManager::SIZE_2);
    // Main menu button
    addOption(500, 347,  128, 25, "#MENU_MAIN_BUT", FontManager::SIZE_2, fs_game_menus::kMenuIdMain);

    // Money
    txtMoneyId_ = addStatic(500, 87, 127, "0", FontManager::SIZE_2, true);     // textfield
    // Info
    infosButId_ = addOption(500, 118, 127, 10, "#BRIEF_INFO", FontManager::SIZE_2); // info button
    txtInfoId_ = addStatic(500, 140, 127, "0", FontManager::SIZE_2, true);
    // Enhancement
    enhButId_ = addOption(500, 169, 127, 10, "#BRIEF_ENH", FontManager::SIZE_2);
    txtEnhId_ = addStatic(500, 195, 127, "0", FontManager::SIZE_2, true);

    a_page_ = new std::string[kMaxLinePerPage];
}

BriefMenu::~BriefMenu() {
    delete [] a_page_;
    a_page_ = NULL;

    if (p_briefing_ != nullptr) {
        delete p_briefing_;
        p_briefing_ = NULL;
    }
}

bool BriefMenu::handleTick(uint32_t elapsed)
{
    if (g_gameCtrl.updateTime(elapsed)) {
        updateClock();
    }

    mm_renderer_.handleTick(elapsed);

    return true;
}

/*!
 * Update the game time display
 */
void BriefMenu::updateClock() {
    std::string newTime;

    g_Session.currentTime().getTimeAsStr(newTime);
    getStatic(txtTimeId_)->setText(newTime.c_str());

    // update money
    getStatic(txtMoneyId_)->setTextFormated("%d", g_Session.getMoney());
}

/*!
 * Return the zoom level in the minimap corresponding to the enhancement
 * level.
 * \param enh_lvl Level of enhancement already bought by player
 * \return The zoom level in the minimap
 */
MinimapRenderer::EZoom BriefMenu::toZoomLevel(uint8_t enh_lvl) {
    if (enh_lvl == 0) {
        return MinimapRenderer::ZOOM_X4;
    } else if (enh_lvl == 1) {
        return MinimapRenderer::ZOOM_X3;
    } else if (enh_lvl == 2) {
        return MinimapRenderer::ZOOM_X2;
    } else {
        return MinimapRenderer::ZOOM_X1;
    }
}

bool BriefMenu::handleBeforeShow() {

    // grab mission info
    int cur_miss = g_Session.getSelectedBlock().mis_id;

    // Loads mission briefing
    p_briefing_ = g_gameCtrl.loadBriefing(cur_miss);
    if (p_briefing_ == nullptr) {
        // there was a problem so quit
        return false;
    }

    start_line_ = 0;
    getOption(prevButId_)->setVisible(false);
    getOption(nextButId_)->setVisible(false);
    update_briefing_text();

    // reset minimap renderer with current mission
    uint8_t enh_lvl = g_Session.getSelectedBlock().enhanceLevel;
    MinimapRenderer::EZoom zoom =
        toZoomLevel(enh_lvl);

    bool drawEnemies = enh_lvl == p_briefing_->nb_enhts();

    mm_renderer_.init(p_briefing_, zoom, drawEnemies);

    updateClock();

    // Initialize the informations label with current cost
    if (g_Session.getSelectedBlock().infoLevel < p_briefing_->nb_infos()) {
        getStatic(txtInfoId_)->setTextFormated("%d",
            p_briefing_->infoCost(g_Session.getSelectedBlock().infoLevel));
        getOption(infosButId_)->setWidgetEnabled(true);
    } else {
        getStatic(txtInfoId_)->setText("");
        getOption(infosButId_)->setWidgetEnabled(false);
    }

    // Initialize the enhancements label with current cost
    if (enh_lvl < p_briefing_->nb_enhts()) {
        getStatic(txtEnhId_)->setTextFormated("%d",
            p_briefing_->enhanceCost(enh_lvl));
        getOption(enhButId_)->setWidgetEnabled(true);
    } else {
        getStatic(txtEnhId_)->setText("");
        getOption(enhButId_)->setWidgetEnabled(false);
    }

    return true;
}

/*!
 * Draws the text stored in the a_page field.
 */
void BriefMenu::render_briefing_text() {
    for (int i = 0; i < kMaxLinePerPage; i++) {
        getMenuFont(FontManager::SIZE_2)->
            //drawTextCp437(24, 88 + i * 16, a_page_[i].c_str(), true);
            drawText(24, 88 + i * 16, a_page_[i], true);
    }
}

/*!
 * Reads a word (up to next separator : white space, new line or end of text)
 * and adds the word to the given line if it fits within the limit.
 * \return true if the line is complete
 */
bool BriefMenu::read_next_word(std::string & brief, std::string & line)
{
    std::string new_line(line);
    size_t idx = 0;
    char last_char;

    // reads until a separator is met
    do {
        last_char = brief.at(idx++);
        if (last_char != '\n') {
            new_line.push_back(last_char);
        }
    } while ((idx < brief.size()) && (last_char != ' ' && last_char != '\n'));

    if (getMenuFont(FontManager::SIZE_2)->textWidth(new_line) > 470) {
        // space added to end of word will produce wrong width,
        // we remove it and check again
        if (last_char == ' ') {
            new_line.erase(new_line.size() - 1, 1);
            if (getMenuFont(FontManager::SIZE_2)->textWidth(new_line) > 470)
                // new line is too big so we can add the line as it is
                return true;
        } else
            // new line is too big so we can add the line as it is
            return true;
    }

    // we didn't reached the limit so add the word to the current line
    line.assign(new_line);
    // remove what has been read from briefing text
    brief.erase(0, idx);

    if (brief.size() == 0 || last_char == '\n') {
        // we reach the end of text or a new line so we can add the line
        return true;
    }

    return false;
}

/*!
 * Called when next or previous button was clicked or when info was bought.
 * Updates the array of lines to be displayed.
 */
void BriefMenu::update_briefing_text()
{
    int line_count = 0;

    // first, clear array
    for (int i = 0; i < kMaxLinePerPage; i++) {
        a_page_[i].erase();
    }

    for (uint8_t lvl = 0; lvl <= g_Session.getSelectedBlock().infoLevel; lvl++) {
        std::string brief(p_briefing_->briefing(lvl));
        std::string line;

        while (brief.size() != 0 &&
                line_count <= (start_line_ + kMaxLinePerPage)) {
            bool add = read_next_word(brief, line);

            if (add) {
                // first line should not be empty
                if (line_count % kMaxLinePerPage == 0 && line.size() == 0) {
                    continue;
                }
                if (line_count >= start_line_ && line_count < (start_line_ + kMaxLinePerPage)) {
                    a_page_[line_count - start_line_].assign(line);
                }
                line_count++;
                line.erase();
            }
        }
    }

    // Previous button is visible only if not on the first page
    getOption(prevButId_)->setVisible(start_line_ != 0);
    // Next button is visible only if there are line after the lines currently displayed
    getOption(nextButId_)->setVisible(line_count >= (start_line_ + kMaxLinePerPage));
}

void BriefMenu::handleRender() {
    if (largePreview_) {
        const fs_eng::FSColor panel{17, 26, 32, 255};
        const fs_eng::FSColor button{39, 56, 60, 255};
        g_System.drawFillRect({0, 0}, 640, 400, panel);
        auto *font = getMenuFont(FontManager::SIZE_2);
        font->drawText(18, 16, "MAP PREVIEW", true);
        mm_renderer_.render(getMenuManager()->getMenuPalette());
        g_System.drawFillRect({kPreviewControlsX, kPreviewZoomY}, 44, 25, button);
        g_System.drawFillRect({kPreviewControlsX + 52, kPreviewZoomY}, 44, 25, button);
        font->drawText(kPreviewControlsX + 16, kPreviewZoomY + 5, "-", true);
        font->drawText(kPreviewControlsX + 68, kPreviewZoomY + 5, "+", true);
        font->drawText(kPreviewControlsX, 146, "WHEEL TO ZOOM", false);
        font->drawText(kPreviewControlsX, 171, "CLICK TO PAN", false);
        g_System.drawFillRect({kPreviewControlsX, kPreviewBackY}, 96, 25, button);
        font->drawText(kPreviewControlsX + 10, kPreviewBackY + 5, "BACK", true);
        return;
    }

    g_LogoMgr.draw({18, 14}, g_Session.getLogo(), g_Session.getLogoColour(), true);

    // write briefing
#ifdef EXECUTION_SPEED_TIME
    printf("---------------------------");
    printf("start time %i.%i\n", SDL_GetTicks()/1000, SDL_GetTicks()%1000);
#endif
    render_briefing_text();
    
#ifdef EXECUTION_SPEED_TIME
    printf("+++++++++++++++++++++++++++");
    printf("end time %i.%i\n", SDL_GetTicks()/1000, SDL_GetTicks()%1000);
#endif
    // NOTE: enhance levels: 0 = 10px(5), 1 = 8px(4), 2 = 6px(3), 3 - 4px(2),
    // 4 - 2px(1); x = 502(251), y = 218(109), 124x124(62x62)
    // enemy peds are at maximum enhance lvl
    // 640x400(320x200), (504, 220) = (252, 110)
    // g_Screen.scale2x(10, 100, pMission->mmax_x_, pMission->mmax_y_,
    //     pMission->minimap_overlay_,0, false);

    // draw minimap
    mm_renderer_.render(getMenuManager()->getMenuPalette());
}

void BriefMenu::handleLeave() {
    if (largePreview_) showLargePreview(false);
    delete p_briefing_;
    p_briefing_ = NULL;
}

void BriefMenu::handleAction(const ActionDesc &action) {
    if (largePreview_) {
        if (action.id == prevButId_) mm_renderer_.scrollLeft();
        if (action.id == nextButId_) mm_renderer_.scrollRight();
        return;
    }
    if (action.id == previewButId_) {
        showLargePreview(true);
        return;
    }
    if (action.id == infosButId_) {
        // Buy some informations
        if (g_Session.getSelectedBlock().infoLevel < p_briefing_->nb_infos()) {
            g_Session.decreaseMoney(p_briefing_->infoCost(g_Session.getSelectedBlock().infoLevel));
            g_Session.getSelectedBlock().infoLevel += 1;

            getStatic(txtMoneyId_)->setTextFormated("%d", g_Session.getMoney());
            if (g_Session.getSelectedBlock().infoLevel < p_briefing_->nb_infos()) {
                getStatic(txtInfoId_)->setTextFormated("%d",
                    p_briefing_->infoCost(g_Session.getSelectedBlock().infoLevel));
            } else {
                getOption(infosButId_)->setWidgetEnabled(false);
                getStatic(txtInfoId_)->setText("");
            }
            update_briefing_text();
        }
    }

    if (action.id == enhButId_) {
        // Buy some map enhancement
        if (g_Session.getSelectedBlock().enhanceLevel < p_briefing_->nb_enhts()) {
            g_Session.decreaseMoney(p_briefing_->enhanceCost(g_Session.getSelectedBlock().enhanceLevel));
            g_Session.getSelectedBlock().enhanceLevel += 1;
            if (g_Session.getSelectedBlock().enhanceLevel == p_briefing_->nb_enhts()) {
                mm_renderer_.setDrawEnemies(true);
                getOption(enhButId_)->setWidgetEnabled(false);
            }

            getStatic(txtMoneyId_)->setTextFormated("%d", g_Session.getMoney());
            if (g_Session.getSelectedBlock().enhanceLevel < p_briefing_->nb_enhts()) {
                getStatic(txtEnhId_)->setTextFormated("%d",
                    p_briefing_->enhanceCost(g_Session.getSelectedBlock().enhanceLevel));
            } else
                getStatic(txtEnhId_)->setText("");
        }
    }

    if (action.id == nextButId_) {
        // Next page
        start_line_ += kMaxLinePerPage;
        update_briefing_text();
    }

    if (action.id == prevButId_) {
        // Previous page
        start_line_ -= kMaxLinePerPage;
        update_briefing_text();
    }
}

/*!
 * Handles the mouse click.
 * If the user clicks on the minimap with the left button, the minimap scrolls
 * in the corresponding direction.
 * \return True if the user clicked on the minimap so event is consumed
 */
bool BriefMenu::insidePreview(Point2D point) const {
    const Point2D origin = largePreview_ ? kLargePreviewPosition : kMiniMapScreenPos;
    const int size = largePreview_ ? kLargePreviewSize : kMiniMapWidth;
    return point.x >= origin.x && point.x < origin.x + size &&
        point.y >= origin.y && point.y < origin.y + size;
}

void BriefMenu::showLargePreview(bool show) {
    largePreview_ = show;
    mm_renderer_.setView(show ? kLargePreviewPosition : kMiniMapScreenPos,
                         show ? kLargePreviewSize : kMiniMapWidth);
}

void BriefMenu::mouseWheelEvent(Point2D point, int steps) {
    if (!insidePreview(point)) return;
    for (; steps > 0; --steps) mm_renderer_.zoomIn();
    for (; steps < 0; ++steps) mm_renderer_.zoomOut();
}

bool BriefMenu::handleUnMappedKey(const fs_eng::FS_Key key) {
    if (!largePreview_) return false;
    switch (key.keyCode) {
    case fs_eng::kKeyCode_Escape: showLargePreview(false); break;
    case fs_eng::kKeyCode_Left: mm_renderer_.scrollLeft(); break;
    case fs_eng::kKeyCode_Right: mm_renderer_.scrollRight(); break;
    case fs_eng::kKeyCode_Up: mm_renderer_.scrollUp(); break;
    case fs_eng::kKeyCode_Down: mm_renderer_.scrollDown(); break;
    case fs_eng::kKeyCode_Plus: mm_renderer_.zoomIn(); break;
    case fs_eng::kKeyCode_Minus: mm_renderer_.zoomOut(); break;
    default: break;
    }
    return true;
}

bool BriefMenu::handleMouseDown(Point2D point, int button) {
    if (largePreview_ && button == 1 && point.x >= kPreviewControlsX) {
        const int x = point.x - kPreviewControlsX;
        if (point.y >= kPreviewZoomY && point.y < kPreviewZoomY + 25) {
            if (x < 44) mm_renderer_.zoomOut();
            if (x >= 52 && x < 96) mm_renderer_.zoomIn();
        }
        if (x < 96 && point.y >= kPreviewBackY && point.y < kPreviewBackY + 25)
            showLargePreview(false);
        return true;
    }
    if (button == 1 && insidePreview(point)) {
        const Point2D origin = largePreview_ ? kLargePreviewPosition : kMiniMapScreenPos;
        const int third = (largePreview_ ? kLargePreviewSize : kMiniMapWidth) / 3;
        const int x = point.x - origin.x;
        const int y = point.y - origin.y;
        if (x < third) mm_renderer_.scrollLeft();
        if (x >= 2 * third) mm_renderer_.scrollRight();
        if (y < third) mm_renderer_.scrollUp();
        if (y >= 2 * third) mm_renderer_.scrollDown();
        return true;
    }
    return largePreview_;
}
