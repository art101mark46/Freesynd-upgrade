/*
 *  FreeSynd - a remake of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2007  Davor Ocelic <docelic@mail.inet.hr>
 *   Copyright (C) 2010, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
 *   Copyright (C) 2010  Bohdan Stelmakh <chamel@users.sourceforge.net>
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

#include "gameplaymenu.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>
#include <string_view>
#include "fs-utils/io/file.h"

#include "fs-engine/gfx/animationmanager.h"
#include "fs-engine/sound/musicmanager.h"
#include "fs-engine/sound/soundmanager.h"
#include "menus/gamemenuid.h"
#include "fs-engine/menus/fliplayer.h"
#include "fs-kernel/model/vehicle.h"
#include "fs-kernel/mgr/missionmanager.h"
#include "fs-kernel/model/shot.h"
#include "core/gamecontroller.h"
#include "core/gamesession.h"

#ifdef _WIN32
#include <windows.h>
#endif

// The number of pixel of a scroll
const int SCROLL_STEP = 16;
constexpr uint32_t kReferenceFrameTime = 125;

const Point2D GameplayMenu::kMiniMapScreenPos = {0, 46 + 44 + 10 + 46 + 44 + 15 + 2 * 32 + 2};

//#define ANIM_PLUS_FRAME_VIEW

GameplayMenu::GameplayMenu(fs_eng::MenuManager *m, bool standaloneDesigner) :
Menu(m, standaloneDesigner ? fs_game_menus::kMenuIdDesigner : fs_game_menus::kMenuIdGameplay,
     standaloneDesigner ? fs_game_menus::kMenuIdMain : fs_game_menus::kMenuIdDebrief),
tick_count_(0), last_animate_tick_(0),
last_motion_x_(320), last_motion_y_(240), drawHintYellowRect_(false),
hintTimer_(1200, false), hintColorTimer_(200, false), hintSpaceTimer_(500, false),
mission_(nullptr), selection_(), target_(nullptr),
mm_renderer_(kMiniMapScreenPos), warningTimer_(20000), standaloneDesigner_(standaloneDesigner)
{
    cursorOnShow_ = kGameplayCursor;
    displayOriginPt_.x = 0;
    displayOriginPt_.y = 0;
    scroll_x_ = 0;
    scroll_y_ = 0;
    ipa_chng_.ipa_chng = -1;
    canPlayPoliceWarnSound_ = true;
}

/*!
 * Scroll the map horizontally.
 * Each map has a min and max value for the world origin coords and this
 * method moves that point between those limits. If scrolling hits the
 * map border, the scrolling is made along that border.
 * \return True is a scroll is made
 */
bool GameplayMenu::scrollOnX() {
    bool change = false;

    int newOriginX = displayOriginPt_.x + scroll_x_;

    fs_knl::TilePoint mpt = mission_->get_map()->screenToTilePoint(newOriginX, displayOriginPt_.y);

    // Scroll to the right
    if (scroll_x_ > 0) {
        if (mpt.ty < mission_->minY()) {
            // we hit the upper right border of the map
            // so we scroll down until the far right corner
            int newWorldY = displayOriginPt_.y + SCROLL_STEP;
            newOriginX += SCROLL_STEP;
            mpt = mission_->get_map()->screenToTilePoint(newOriginX, newWorldY);

            if (mpt.ty < mission_->minY() || mpt.tx > mission_->maxX()) {
                // We hit the corner so don't scroll
                return false;
            } else {
                displayOriginPt_.x = newOriginX;
                displayOriginPt_.y = newWorldY;
                change = true;
            }
        } else if (mpt.tx > mission_->maxX()) {
            // we hit the lower right border of the map
            // so we scroll up until the far right corner
            int newWorldY = displayOriginPt_.y - SCROLL_STEP;
            newOriginX += SCROLL_STEP;
            mpt = mission_->get_map()->screenToTilePoint(newOriginX, newWorldY);

            if (mpt.ty < mission_->minY() || mpt.tx > mission_->maxX()) {
                return false;
            } else {
                displayOriginPt_.x = newOriginX;
                displayOriginPt_.y = newWorldY;
                change = true;
            }
        } else {
            // This is a regular right scroll
            displayOriginPt_.x = newOriginX;
            change = true;
        }

    } else { // Scroll to the left
        if (mpt.tx < mission_->minX()) {
            // we hit the upper left border of the map
            // so we scroll down until the far left corner
            int newWorldY = displayOriginPt_.y + SCROLL_STEP;
            newOriginX -= SCROLL_STEP;
            mpt = mission_->get_map()->screenToTilePoint(newOriginX, newWorldY);

            if (mpt.tx < mission_->minX() || mpt.ty > mission_->maxY()) {
                return false;
            } else {
                displayOriginPt_.x = newOriginX;
                displayOriginPt_.y = newWorldY;
                change = true;
            }
        } else if (mpt.ty > mission_->maxY()) {
            // we hit the lower left border of the map
            // so we scroll up until the far left corner
            int newWorldY = displayOriginPt_.y - SCROLL_STEP;
            newOriginX -= SCROLL_STEP;
            mpt = mission_->get_map()->screenToTilePoint(newOriginX, newWorldY);

            if (mpt.tx < mission_->minX() || mpt.ty > mission_->maxY()) {
                return false;
            } else {
                displayOriginPt_.x = newOriginX;
                displayOriginPt_.y = newWorldY;
                change = true;
            }
        } else {
            displayOriginPt_.x = newOriginX;
            change = true;
        }
    }

    return change;
}

/*!
 * Scroll the map vertically.
 * Each map has a min and max value for the world origin coords and this
 * method moves that point between those limits. If scrolling hits the
 * map border, the scrolling is made along that border.
 * \return True is a scroll is made
 */
bool GameplayMenu::scrollOnY() {
    bool change = false;

    int newWorldY = displayOriginPt_.y + scroll_y_;

    fs_knl::TilePoint mpt = mission_->get_map()->screenToTilePoint(displayOriginPt_.x, newWorldY);

    // Scroll down
    if (scroll_y_ > 0) {
        if (mpt.tx > mission_->maxX()) {
            // we hit the lower right border of the map
            // so we scroll down until the lower corner
            int newOriginX = displayOriginPt_.x - 2*SCROLL_STEP;
            mpt = mission_->get_map()->screenToTilePoint(newOriginX, newWorldY);

            if (mpt.ty > mission_->maxY() || mpt.tx > mission_->maxX()) {
                return false;
            } else {
                displayOriginPt_.x = newOriginX;
                displayOriginPt_.y = newWorldY;
                change = true;
            }
        } else if (mpt.ty > mission_->maxY()) {
            // we hit the lower left border of the map
            // so we scroll down until the lower corner
            int newOriginX = displayOriginPt_.x + 2*SCROLL_STEP;
            mpt = mission_->get_map()->screenToTilePoint(newOriginX, newWorldY);

            if (mpt.ty > mission_->maxY() || mpt.tx > mission_->maxX()) {
                return false;
            } else {
                displayOriginPt_.x = newOriginX;
                displayOriginPt_.y = newWorldY;
                change = true;
            }
        } else {
            displayOriginPt_.y = newWorldY;
            change = true;
        }

    } else { // Scroll up
        if (mpt.tx < mission_->minX()) {
            // we hit the upper right border of the map
            // so we scroll up until the upper corner
            int newOriginX = displayOriginPt_.x + 2*SCROLL_STEP;
            mpt = mission_->get_map()->screenToTilePoint(newOriginX, newWorldY);

            if (mpt.ty < mission_->minY() || mpt.tx < mission_->minX()) {
                return false;
            } else {
                displayOriginPt_.x = newOriginX;
                displayOriginPt_.y = newWorldY;
                change = true;
            }
        } else if (mpt.ty < mission_->minY()) {
            // we hit the upper left border of the map
            // so we scroll up until the upper corner
            int newOriginX = displayOriginPt_.x - 2*SCROLL_STEP;
            mpt = mission_->get_map()->screenToTilePoint(newOriginX, newWorldY);

            if (mpt.ty < mission_->minY() || mpt.tx < mission_->minX()) {
                return false;
            } else {
                displayOriginPt_.x = newOriginX;
                displayOriginPt_.y = newWorldY;
                change = true;
            }
        } else {
            displayOriginPt_.y = newWorldY;
            change = true;
        }
    }

    return change;
}

/*!
 * Initialize the screen position centered on the squad leader.
 */
void GameplayMenu::initWorldCoords()
{
    // get the leader position on the map
    fs_knl::PedInstance *p_leader = selection_.leader();
    fs_knl::TilePoint leaderPos(p_leader->tileX(),
                                p_leader->tileY(),
                                mission_->mmax_z_ + 1,
                                0, 0);
    Point2D start;
    mission_->get_map()->tileToScreenPoint(leaderPos, &start);
    start.x -= (g_System.canvasSize().x - 129) / 2;
    start.y -= g_System.canvasSize().y / 2;

    if (start.x < 0)
        start.x = 0;

    if (start.y < 0)
        start.y = 0;

    // Check if the position is within map borders
    fs_knl::TilePoint mpt = mission_->get_map()->screenToTilePoint(start.x, start.y);

    if (mpt.tx < mission_->minX())
        mpt.tx = mission_->minX();

    if (mpt.ty < mission_->minY())
        mpt.ty = mission_->minY();

    if (mpt.tx > mission_->maxX())
        mpt.tx = mission_->maxX();

    if (mpt.ty > mission_->maxY())
        mpt.ty = mission_->maxY();

    // recalculating new screen coords
    fs_knl::TilePoint newPoint(mpt.tx,
                                mpt.ty,
                                mission_->mmax_z_ + 1, 
                                0, 0);
    Point2D msp;
    mission_->get_map()->tileToScreenPoint(newPoint, &msp);
    displayOriginPt_.x = msp.x;
    displayOriginPt_.y = msp.y;
}

/*!
 * Called before the menu is first shown.
 * Place to do some initializing.
 */
bool GameplayMenu::handleBeforeShow() {
    if (standaloneDesigner_) {
        mapDesigner_ = true;
        if (!g_missionCtrl.designerTiles()->setPalette(1)) return false;
        g_System.setExpandedCanvas(true);
        loadDesignerFont();
        return true;
    }
    g_System.setExpandedCanvas(true);
    loadCameraBindings();
    mission_ = g_missionCtrl.mission();
    mission_->start(g_gameCtrl.weaponManager());
    // init selection to the first selectable agent
    selection_.setSquad(mission_->getSquad());
    squadGroups_ = {};
    lastRecalledGroup_ = squadGroups_.size();
    squadGroupNotice_.clear();

    // init menu internal state
    isButtonSelectAllPressed_ = false;
    initWorldCoords();

    // set graphic palette
    missionPalette_ = mission_->get_map()->getTileManager()->getPalette();
    g_SpriteMgr.setPalette(missionPalette_);

    highlightLeaderMarker();
    updateMarkersPosition();

    // Init renderers
    map_renderer_.init(mission_, &selection_);
    mm_renderer_.init(mission_, mission_->getSquad()->hasScanner(), missionPalette_);
    centerMinimapOnLeader();
    isPlayerShooting_ = false;
    firingAgentMask_ = 0;

    // Register event handlers
    handleAgentDied_ = EventManager::listen<fs_knl::AgentDiedEvent>(this, &GameplayMenu::onAgentDiedEvent);
    handleWeaponSelected_ = EventManager::listen<fs_knl::ShootingWeaponSelectedEvent>(this, &GameplayMenu::onShootingWeaponSelectedEvent);
    handleAgentWarned_ = EventManager::listen<fs_knl::PoliceWarningEmittedEvent>(this, &GameplayMenu::onPoliceWarningEmittedEvent);
    handleMissionEnded_ = EventManager::listen<fs_knl::MissionEndedEvent>(this, &GameplayMenu::onMissionEndedEvent);

    // play game track
    g_MusicMgr.playSong(fs_eng::MusicManager::kMusicSongAssassinate, true);
    
    menu_manager_->resetSinceMouseDown();

    return true;
}

#ifdef ANIM_PLUS_FRAME_VIEW
int qanim = 1959, qframe = 0;
#endif

bool GameplayMenu::handleTick(uint32_t elapsed)
{
    if (mapDesigner_) return true;
    if (spriteReference_) {
        if (referencePlaying_ && referenceWalk_) {
            referenceTime_ = (referenceTime_ + elapsed) % (referenceFrameCount() * kReferenceFrameTime);
        }
        return true;
    }
    if (paused_)
        return true;
    bool change = false;
    tick_count_ += elapsed;
    if (showFrameTiming_) frameMs_ = frameMs_ * 0.9 + elapsed * 0.1;

    if (mission_->isRunning()) {
        // Update stats
        mission_->stats()->incrMissionDuration(elapsed);
        mission_->checkObjectives();
    }

    if (!canPlayPoliceWarnSound_ && warningTimer_.update(elapsed)) {
        // wait an amount of time before allowing another warning
        canPlayPoliceWarnSound_ = true;
    }

    if (!draggingRadar_ && !g_System.isKeyModStatePressed(fs_eng::KMD_CTRL)) {
        const int dx = g_System.isKeyDown(cameraKeys_[1]) - g_System.isKeyDown(cameraKeys_[0]);
        const int dy = g_System.isKeyDown(cameraKeys_[3]) - g_System.isKeyDown(cameraKeys_[2]);
        const int step = std::clamp(static_cast<int>(elapsed) * 360 / 1000, 1, SCROLL_STEP);
        if (dx) scroll_x_ = dx * step;
        if (dy) scroll_y_ = dy * step;
    }

    // Scroll the map
    if (scroll_x_ != 0) {
        change = scrollOnX();
        scroll_x_ = 0;
    }

    if (scroll_y_ != 0) {
        change = scrollOnY();
        scroll_y_ = 0;
    }

    if (tick_count_ - last_animate_tick_ > 33) {
        uint32_t diff = tick_count_ - last_animate_tick_;
        last_animate_tick_ = tick_count_;

        if (showFrameTiming_) {
            const auto start = std::chrono::steady_clock::now();
            mission_->handleTick(elapsed, diff);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            simulationMs_ = simulationMs_ * 0.85 + ms * 0.15;
        } else {
            mission_->handleTick(elapsed, diff);
        }

        updateMarkersPosition();
    }

    updateDrones(elapsed);
    mm_renderer_.handleTick(elapsed);

    updateIPALevelMeters(elapsed);

    if (change) {
        // force target to update
        handleMouseMotion({last_motion_x_, last_motion_y_}, 0);
    }

    updateMissionHint(elapsed);

    return true;
}

int GameplayMenu::referenceFrameCount() const {
    return 1 + g_AnimMgr.lastFrame(referenceWalk_ ? 9 : 1);
}

void GameplayMenu::drawSpriteReference() {
    const fs_eng::FSColor background{17, 26, 32, 255};
    const fs_eng::FSColor card{31, 45, 51, 255};
    const fs_eng::FSColor guide{110, 171, 155, 255};
    const auto white = menu_manager_->kMenuColorWhite;
    const auto accent = menu_manager_->kMenuColorYellow;
    const char *directions[] = {
        "0 DOWN LEFT", "1 DOWN", "2 DOWN RIGHT", "3 RIGHT",
        "4 UP RIGHT", "5 UP", "6 UP LEFT", "7 LEFT"
    };
    const int frame = referenceTime_ / kReferenceFrameTime;
    const uint16_t base = referenceWalk_ ? 9 : 1;
    g_System.drawFillRect({0, 0}, g_System.canvasSize().x, g_System.canvasSize().y, background);
    gameFont()->drawText(18, 16, "AGENT SPRITE REFERENCE", accent);
    const std::string pose = std::string(referenceWalk_ ? "WALK" : "IDLE") +
        "  FRAME " + std::to_string(frame + 1) + " OF " + std::to_string(referenceFrameCount()) +
        (referenceWalk_ && referencePlaying_ ? "  PLAYING" : "");
    gameFont()->drawText(18, 40, pose.c_str(), white);

    for (uint16_t direction = 0; direction < 8; ++direction) {
        const int x = 18 + (direction % 4) * 153;
        const int y = 66 + (direction / 4) * 135;
        g_System.drawFillRect({x, y}, 145, 126, card);
        gameFont()->drawText(x + 8, y + 8, directions[direction], white);
        const Point2D anchor{x + 72, y + 106};
        g_System.drawHLine({anchor.x - 35, anchor.y}, 70, guide);
        g_System.drawVLine({anchor.x, anchor.y - 8}, 16, guide);
        const uint16_t animation = base + direction;
        g_AnimMgr.drawFrame(animation, frame % (1 + g_AnimMgr.lastFrame(animation)), anchor, true);
    }
    gameFont()->drawText(18, 350, "SPACE IDLE OR WALK    ARROWS STEP FRAME", white);
    gameFont()->drawText(18, 374, "P PLAY OR PAUSE       F11 OR ESC CLOSE", white);
}

namespace {
constexpr int kDesignerCellWidth = 92;
constexpr int kDesignerCellHeight = 58;
constexpr int kDesignerCellTop = 149;
int designerButtonX() { return g_System.canvasSize().x - 128; }
constexpr int kDesignerButtonY = 6;
constexpr int kDesignerButtonWidth = 122;
constexpr int kDesignerButtonHeight = 28;

int liveMapWidth() { return g_System.canvasSize().x - 204; }
constexpr int kLiveMapTop = 72;
constexpr int kCampaignRows = 10;
constexpr int kCampaignPageSize = 2 * kCampaignRows;
const int kCampaignPageCount = (GameSession::NB_MISSION + kCampaignPageSize - 1) / kCampaignPageSize;
int liveMapBottom() { return g_System.canvasSize().y - 32; }
int livePaletteLeft() { return liveMapWidth() + 4; }
constexpr int kLivePaletteColumns = 2;
constexpr int kDesignerFontAdvance = 8;
constexpr fs_eng::FSColor kDesignerBackground{17, 26, 32, 255};
constexpr fs_eng::FSColor kDesignerSurface{30, 44, 52, 255};
constexpr fs_eng::FSColor kDesignerSelected{48, 80, 81, 255};
constexpr fs_eng::FSColor kDesignerAccent{142, 232, 206, 255};
constexpr fs_eng::FSColor kDesignerText{232, 239, 242, 255};
constexpr fs_eng::FSColor kDesignerMuted{175, 198, 201, 255};

constexpr const char *tileGroups[] = {"All tiles", "Ground", "Roads", "Slopes", "Walls", "Roofs", "Other"};
constexpr const char *placementNames[] = {"Agent 1", "Agent 2", "Agent 3", "Agent 4",
    "Civilian area", "Hostile start", "Your extraction", "Rival start", "Capture target", "Rival extraction"};
constexpr const char *guardPolicyNames[] = {
    "Hostile to all", "Neutral", "Allied with you", "Allied with rival", "Random"
};
constexpr const char *goalNames[] = {"Reach extraction", "Defeat all hostiles", "Defeat, then extract", "Rival Corporation"};

int paletteRows() {
    return (liveMapBottom() - kDesignerCellTop) / kDesignerCellHeight;
}

int missionFormWidth() {
    return (std::min)(630, g_System.canvasSize().x - 250);
}

std::vector<std::string> wrappedDesignerText(const std::string &text, int columns) {
    std::vector<std::string> lines;
    size_t begin = 0;
    const size_t width = static_cast<size_t>((std::max)(1, columns));
    while (begin < text.size()) {
        size_t end = (std::min)(begin + width, text.size());
        if (end < text.size()) {
            const size_t space = text.rfind(' ', end);
            if (space != std::string::npos && space > begin) end = space;
        }
        lines.emplace_back(text.substr(begin, end - begin));
        begin = end;
        while (begin < text.size() && text[begin] == ' ') ++begin;
    }
    if (lines.empty()) lines.emplace_back();
    return lines;
}
const int kIsoHalfWidth = fs_eng::Tile::kTileWidth / 2;
const int kIsoHalfHeight = fs_eng::Tile::kTileHeight / 3;

Point2D liveTileCenter(int x, int y, int z, int panX, int panY, int zoom = 100, bool topDown = false) {
    const int projectedX = topDown ? (x - 7) * 24 : (x - y) * kIsoHalfWidth;
    const int projectedY = topDown ? (y - 7) * 24 : (x + y - 14 - z) * kIsoHalfHeight;
    return {liveMapWidth() / 2 + (projectedX - panX) * zoom / 100,
        (liveMapBottom() - kLiveMapTop) / 2 + (projectedY - panY) * zoom / 100};
}

bool inLiveMap(Point2D point) {
    return point.x >= 0 && point.x < liveMapWidth() &&
        point.y >= kLiveMapTop && point.y < liveMapBottom();
}

fs_knl::CustomMission::Cell liveMapCell(Point2D point, int z, int panX, int panY, int zoom, bool topDown) {
    const auto origin = liveTileCenter(0, 0, z, panX, panY, zoom, topDown);
    const double x = (point.x - origin.x) * 100.0 / zoom;
    const double y = (point.y - kLiveMapTop - origin.y) * 100.0 / zoom;
    if (topDown) return {static_cast<int>(std::floor(x / 24 + 0.5)),
        static_cast<int>(std::floor(y / 24 + 0.5)), z};
    return {static_cast<int>(std::floor((y / kIsoHalfHeight + x / kIsoHalfWidth + 1) / 2)),
        static_cast<int>(std::floor((y / kIsoHalfHeight - x / kIsoHalfWidth + 1) / 2)), z};
}

bool designerButtonHit(Point2D point) {
    return point.x >= designerButtonX() && point.x < designerButtonX() + kDesignerButtonWidth &&
        point.y >= kDesignerButtonY && point.y < kDesignerButtonY + kDesignerButtonHeight;
}
}

fs_knl::Map *GameplayMenu::designerMap() const {
    return standaloneDesigner_ ? captureSource_ : mission_->get_map();
}

int GameplayMenu::designerLayerLimit() const {
    auto *map = designerMap();
    return map ? (std::max)(0, map->maxZ() - 2) : fs_knl::CustomMission::layers - 1;
}

void GameplayMenu::toggleMapDesigner() {
    mapDesigner_ = !mapDesigner_;
    designPainting_ = false;
    designPointer_ = {-1, -1};
    if (mapDesigner_) {
        loadDesignerFont();
        auto *map = mission_->get_map();
        auto *leader = selection_.leader();
        const auto canvas = g_System.canvasSize();
        const auto tile = map->screenToTilePoint(
            displayOriginPt_.x + (canvas.x - 129) / 2, displayOriginPt_.y + canvas.y / 2);
        designZ_ = std::clamp(leader ? leader->tileZ() - 1 : 0, 0, designerLayerLimit());
        designerTopDown_ = false;
        designX_ = (tile.tx - tile.ty) * kIsoHalfWidth;
        designY_ = (tile.tx + tile.ty - 14 - designZ_) * kIsoHalfHeight;
        stopShootingEvent();
        ipa_chng_.ipa_chng = -1;
        scroll_x_ = scroll_y_ = 0;
        if (!paused_) g_MusicMgr.pause();
    } else {
        focusDesignerField(-1);
        if (!paused_) g_MusicMgr.resume();
    }
}

void GameplayMenu::drawLiveMap() {
    using Design = fs_knl::CustomMission;
    auto *tiles = g_missionCtrl.designerTiles();
    const auto accent = menu_manager_->kMenuColorYellow;
    const fs_eng::FSColor grid{72, 95, 94, 255};
    auto *map = designerMap();
    const int width = map ? map->maxX() : draft_.width;
    const int height = map ? map->maxY() : draft_.height;
    const bool buildingTab = designerTab_ == 3;
    const auto hover = liveMapCell(designPointer_, designZ_, designX_, designY_, designerZoom_, designerTopDown_);
    const bool preview = buildingTab && !map && inLiveMap(designPointer_) &&
        !buildings_.empty();
    const bool fits = preview && buildingFits(hover);
    const BuildingReference *reference = preview ? &buildings_[buildingIndex_] : nullptr;
    auto prefabTile = [&](int x, int y, int z) {
        if (!fits || x < hover[0] || y < hover[1] || z < hover[2] ||
            x >= hover[0] + reference->width || y >= hover[1] + reference->height ||
            z >= hover[2] + reference->layers) return 0;
        return buildingSource_->tileAt(reference->x + x - hover[0], reference->y + y - hover[1],
            reference->z + z - hover[2]);
    };
    auto tileId = [&](int x, int y, int z) {
        const int previewId = prefabTile(x, y, z);
        if (previewId != 0) return previewId;
        if (!map) return static_cast<int>(draft_.tile(x, y, z));
        const auto edit = designEdits_.find({x, y, z});
        return buildingTab || edit == designEdits_.end() ? map->tileAt(x, y, z) : static_cast<int>(edit->second);
    };
    const int halfWidth = kIsoHalfWidth * designerZoom_ / 100;
    const int halfHeight = kIsoHalfHeight * designerZoom_ / 100;
    const int square = 24 * designerZoom_ / 100;
    auto centerAt = [&](int x, int y, int z) {
        return liveTileCenter(x, y, z, designX_, designY_, designerZoom_, designerTopDown_);
    };
    const int viewWidth = liveMapWidth();
    const int viewHeight = liveMapBottom() - kLiveMapTop;
    auto isVisible = [&](Point2D center) {
        return center.x >= -halfWidth && center.x <= viewWidth + halfWidth &&
            center.y >= -3 * halfHeight && center.y <= viewHeight + halfHeight;
    };
    g_System.setViewport(0, kLiveMapTop, viewWidth, viewHeight);
    g_System.drawFillRect({0, 0}, viewWidth, viewHeight, {8, 15, 19, 255});
    auto diamond = [&](Point2D center, fs_eng::FSColor color) {
        if (designerTopDown_) {
            g_System.drawRect({center.x - square / 2, center.y - square / 2}, square, square, color);
            return;
        }
        const Point2D left{center.x - halfWidth, center.y};
        const Point2D right{center.x + halfWidth, center.y};
        const Point2D top{center.x, center.y - halfHeight};
        const Point2D bottom{center.x, center.y + halfHeight};
        g_System.drawLine(top, left, color);
        g_System.drawLine(left, bottom, color);
        g_System.drawLine(bottom, right, color);
        g_System.drawLine(right, top, color);
    };
    const int topLayer = buildingTab && !designerTopDown_ ? designerLayerLimit() : designZ_;
    for (int depth = 0; depth <= width + height - 2 + topLayer; ++depth) {
        for (int z = topLayer; z >= (designerTopDown_ ? designZ_ : 0); --z) {
            const int diagonal = depth - z;
            if (!designerTopDown_) {
                const int y = centerAt(0, diagonal, z).y;
                if (y < -3 * halfHeight || y > viewHeight + halfHeight) continue;
            }
            const int firstX = (std::max)(0, diagonal - height + 1);
            const int lastX = (std::min)(width - 1, diagonal);
            for (int x = firstX; x <= lastX; ++x) {
                const int y = diagonal - x;
                const auto center = centerAt(x, y, z);
                if (!isVisible(center)) continue;
                const int id = tileId(x, y, z);
                auto *tile = tiles->getTile(id);
                if (designerTopDown_) {
                    const auto type = tile->type();
                    const fs_eng::FSColor color = id == 0 ? fs_eng::FSColor{19, 30, 35, 255} :
                        type == fs_eng::Tile::kGround ? fs_eng::FSColor{102, 110, 74, 255} :
                        type == fs_eng::Tile::kWall || type == fs_eng::Tile::kRoof ?
                            fs_eng::FSColor{107, 97, 115, 255} : fs_eng::FSColor{73, 99, 113, 255};
                    g_System.drawFillRect({center.x - square / 2, center.y - square / 2}, square - 1, square - 1, color);
                } else {
                    if (tile->notTransparent())
                        tiles->drawTile(tile, center.x - halfWidth, center.y - halfHeight, designerZoom_);
                    if (id == 0 && z == designZ_ && !buildingTab) diamond(center, grid);
                }
            }
        }
    }

    auto drawMarker = [&](const Design::Cell &cell, const char *label, bool area) {
        const auto [x, y, z] = cell;
        if (z != designZ_) return;
        const auto center = centerAt(x, y, z);
        if (area) {
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy)
                    if (draft_.contains({x + dx, y + dy, z}))
                        diamond(centerAt(x + dx, y + dy, z), grid);
        }
        g_System.drawFillRect({center.x - 14, center.y - 6}, 28, 14, {8, 15, 19, 255});
        gameFont()->drawText(center.x - 11, center.y - 4, label, accent);
    };
    if (!map) {
        constexpr const char *labels[] = {"A1", "A2", "A3", "A4"};
        for (int i = Design::Agent1; i <= Design::Agent4; ++i)
            drawMarker(draft_.markers[i], labels[i], false);
        drawMarker(draft_.markers[Design::Extraction], "EXIT", false);
        if (draft_.goal == Design::RivalRace) {
            drawMarker(draft_.markers[Design::RivalStart], "R1", false);
            drawMarker(draft_.markers[Design::CaptureTarget], "TGT", false);
            drawMarker(draft_.markers[Design::RivalExtraction], "REX", false);
        }
        for (const auto &area : draft_.civilianAreas) drawMarker(area.cell, "CIV", true);
        for (const auto &hostile : draft_.hostiles) drawMarker(hostile.cell, hostile.value ? "EA" : "GUARD", false);
    }
    if (preview) {
        const fs_eng::FSColor blocked{239, 113, 104, 255};
        for (int dx = 0; dx < reference->width; ++dx)
            for (int dy = 0; dy < reference->height; ++dy)
                diamond(centerAt(hover[0] + dx, hover[1] + dy, designZ_), fits ? kDesignerAccent : blocked);
    } else if (inLiveMap(designPointer_)) {
        const auto [x, y, z] = hover;
        if (x >= 0 && x < width && y >= 0 && y < height)
            diamond(centerAt(x, y, z), accent);
    }
    if (buildingTab && map && buildingCorner_[0] >= 0) {
        const auto end = buildingEnd_[0] >= 0 ? buildingEnd_ : (inLiveMap(designPointer_) ? hover : buildingCorner_);
        const auto volume = captureVolume(end);
        const int bottomLayer = volume.z;
        const int topLayer = volume.z + (std::max)(1, volume.layers);
        const auto outline = [&](int layer) {
            const int right = volume.x + volume.width - 1;
            const int bottom = volume.y + volume.height - 1;
            if (designerTopDown_) return std::array<Point2D, 4>{
                centerAt(volume.x, volume.y, layer).add(-square / 2, -square / 2),
                centerAt(right, volume.y, layer).add(square / 2, -square / 2),
                centerAt(right, bottom, layer).add(square / 2, square / 2),
                centerAt(volume.x, bottom, layer).add(-square / 2, square / 2)};
            return std::array<Point2D, 4>{
                centerAt(volume.x, volume.y, layer).add(0, -halfHeight),
                centerAt(right, volume.y, layer).add(halfWidth, 0),
                centerAt(right, bottom, layer).add(0, halfHeight),
                centerAt(volume.x, bottom, layer).add(-halfWidth, 0)};
        };
        const auto base = outline(bottomLayer);
        const auto cap = outline(topLayer);
        for (int i = 0; i < 4; ++i) {
            g_System.drawLine(base[i], base[(i + 1) % 4], kDesignerAccent);
            if (!designerTopDown_) {
                g_System.drawLine(cap[i], cap[(i + 1) % 4], kDesignerAccent);
                g_System.drawLine(base[i], cap[i], kDesignerAccent);
            }
        }
    }
    g_System.resetViewport();

}

void GameplayMenu::rememberDesignerEdit() {
    if (standaloneDesigner_) {
        if (draftUndo_.size() >= 32) draftUndo_.erase(draftUndo_.begin());
        draftUndo_.push_back(draft_);
    } else {
        if (terrainUndo_.size() >= 32) terrainUndo_.erase(terrainUndo_.begin());
        terrainUndo_.push_back(designEdits_);
    }
}

void GameplayMenu::undoDesignerEdit() {
    if (standaloneDesigner_ && !draftUndo_.empty()) {
        draft_ = std::move(draftUndo_.back());
        draftUndo_.pop_back();
    } else if (!standaloneDesigner_ && !terrainUndo_.empty()) {
        designEdits_ = std::move(terrainUndo_.back());
        terrainUndo_.pop_back();
    } else {
        designStatus_ = "Nothing to undo.";
        return;
    }
    designStatus_ = "Undid last edit.";
}

void GameplayMenu::pickDesignerTile(Point2D point) {
    const auto cell = liveMapCell(point, designZ_, designX_, designY_, designerZoom_, designerTopDown_);
    const auto [x, y, z] = cell;
    auto *map = designerMap();
    const int width = map ? map->maxX() : draft_.width;
    const int height = map ? map->maxY() : draft_.height;
    if (x < 0 || x >= width || y < 0 || y >= height) return;

    int id = 0;
    if (map) {
        const auto edit = designEdits_.find(cell);
        id = edit == designEdits_.end() ? map->tileAt(x, y, z) : edit->second;
    } else {
        id = draft_.tile(x, y, z);
    }
    if (id == 0) {
        designStatus_ = "No tile on this layer.";
        return;
    }

    designTile_ = id;
    const auto visible = visibleDesignerTiles();
    const auto match = std::find(visible.begin(), visible.end(), id);
    int row = 0;
    if (match == visible.end()) {
        designerTileGroup_ = 0;
        designerTileSearch_.clear();
        row = id / kLivePaletteColumns;
    } else {
        row = static_cast<int>(match - visible.begin()) / kLivePaletteColumns;
    }
    if (row < designerTileRow_ || row >= designerTileRow_ + paletteRows()) {
        scrollDesignerPalette(row - designerTileRow_);
    }
    designStatus_ = "Picked tile " + std::to_string(id) + " from layer " + std::to_string(z) + ".";
}

void GameplayMenu::editLiveMap(Point2D point, bool brushOnly, bool erase) {
    using Design = fs_knl::CustomMission;
    if (!inLiveMap(point)) return;
    const auto cell = liveMapCell(point, designZ_, designX_, designY_, designerZoom_, designerTopDown_);
    const auto [x, y, z] = cell;
    if (!standaloneDesigner_) {
        auto *map = mission_->get_map();
        if (x < 0 || x >= map->maxX() || y < 0 || y >= map->maxY()) return;
        designEdits_[cell] = static_cast<uint8_t>(erase ? 0 : designTile_);
        designStatus_ = "Changes ready to save.";
        return;
    }
    if (x < 0 || x >= draft_.width || y < 0 || y >= draft_.height) return;
    if (placementMode_ < 0) {
        draft_.tile(x, y, z) = static_cast<uint8_t>(erase ? 0 : designTile_);
    } else if (!brushOnly && draft_.contains(cell)) {
        if (placementMode_ == Design::CivilianArea || placementMode_ == Design::Hostile) {
            auto &placements = placementMode_ == Design::CivilianArea ? draft_.civilianAreas : draft_.hostiles;
            const auto current = std::find_if(placements.begin(), placements.end(),
                [&](const auto &placement) { return placement.cell == cell; });
            if (erase) {
                if (current != placements.end()) placements.erase(current);
            } else {
                const int value = placementMode_ == Design::CivilianArea ? draft_.civilianCount : draft_.hostileType;
                if (current != placements.end()) current->value = value;
                else if (placements.size() < Design::maxPlacements) placements.push_back({cell, value});
                else {
                    designStatus_ = "Placement limit reached.";
                    return;
                }
            }
        } else {
            auto &marker = draft_.markers[placementMode_];
            if (erase) {
                if (marker == cell) marker = {-1, -1, -1};
            } else {
                marker = cell;
            }
        }
    }
    designStatus_.clear();
}

void GameplayMenu::loadDesignerFont() {
    if (designerFont_) return;
    const auto path = fs_utl::File::getFreesyndDataFullPath("custom/designer-font.png");
    auto texture = g_System.createTexture();
    if (texture->loadPngAtlas(path.c_str(), 192, 120)) designerFont_ = std::move(texture);
}

void GameplayMenu::drawDesignerText(int x, int y, const std::string &text, fs_eng::FSColor color) {
    if (!designerFont_) {
        gameFont()->drawText(x, y + 5, text, color);
        return;
    }
    designerFont_->setColorModulation(color);
    for (const unsigned char ch : text) {
        const int glyph = ch >= 32 && ch <= 126 ? ch - 32 : '?' - 32;
        if (ch != ' ') designerFont_->render({glyph % 16 * 12, glyph / 16 * 20}, {x, y}, 12, 20);
        x += kDesignerFontAdvance;
    }
}

void GameplayMenu::drawDesignerButton(int x, int y, int width, const std::string &label, bool selected) {
    g_System.drawFillRect({x, y}, width, 25, selected ? kDesignerSelected : kDesignerSurface);
    drawDesignerText(x + 8, y + 2, label, selected ? kDesignerAccent : kDesignerText);
}

std::vector<int> GameplayMenu::visibleDesignerTiles() const {
    std::vector<int> ids;
    auto *tiles = g_missionCtrl.designerTiles();
    for (int id = 0; id < fs_eng::TileManager::kNumOfTiles; ++id) {
        using Tile = fs_eng::Tile;
        const auto type = tiles->getTile(static_cast<uint8_t>(id))->type();
        int group = 6;
        if (type == Tile::kGround) group = 1;
        else if ((type >= Tile::kRoadSideEW && type <= Tile::kRoadSideNS) ||
                 type == Tile::kRoadCurve || type == Tile::kRoadPedCross || type == Tile::kRoadMark) group = 2;
        else if (type >= Tile::kSlopeSN && type <= Tile::kSlopeWE) group = 3;
        else if (type == Tile::kWall) group = 4;
        else if (type == Tile::kRoof) group = 5;
        if (designerTileGroup_ != 0 && group != designerTileGroup_) continue;
        if (!designerTileSearch_.empty() && std::to_string(id).find(designerTileSearch_) == std::string::npos) continue;
        ids.push_back(id);
    }
    return ids;
}

void GameplayMenu::scrollDesignerPalette(int rows) {
    const auto count = static_cast<int>(visibleDesignerTiles().size());
    const int maxRow = (std::max)(0, (count + 1) / 2 - paletteRows());
    designerTileRow_ = std::clamp(designerTileRow_ + rows, 0, maxRow);
}

void GameplayMenu::mouseWheelEvent(Point2D point, int steps) {
    if (mapDesigner_ && designerTab_ == 0 && point.x >= livePaletteLeft() && !reviewingBriefing_)
        scrollDesignerPalette(-steps);
}

void GameplayMenu::drawDesignerPalette() {
    auto *tiles = g_missionCtrl.designerTiles();
    const auto ids = visibleDesignerTiles();
    const int sidebar = livePaletteLeft();
    drawDesignerButton(sidebar, 74, 26, "<");
    drawDesignerButton(sidebar + 30, 74, 125, tileGroups[designerTileGroup_], true);
    drawDesignerButton(sidebar + 159, 74, 26, ">");
    drawDesignerButton(sidebar, 106, 121,
        designerTileSearch_.empty() ? "Find tile ID" : "ID " + designerTileSearch_, designerField_ == 0);
    drawDesignerButton(sidebar + 125, 106, 28, "^");
    drawDesignerButton(sidebar + 157, 106, 28, "v");
    const int first = designerTileRow_ * kLivePaletteColumns;
    if (ids.empty()) drawDesignerText(sidebar + 8, 146, "No matching tiles", kDesignerMuted);
    for (int i = 0; i < paletteRows() * kLivePaletteColumns && first + i < static_cast<int>(ids.size()); ++i) {
        const int id = ids[first + i];
        const int x = sidebar + (i % kLivePaletteColumns) * kDesignerCellWidth;
        const int y = kDesignerCellTop + (i / kLivePaletteColumns) * kDesignerCellHeight;
        g_System.drawFillRect({x, y}, 88, 54, id == designTile_ ? kDesignerSelected : kDesignerSurface);
        tiles->drawTile(tiles->getTile(static_cast<uint8_t>(id)), x + 12, y);
        drawDesignerText(x + 4, y + 34, std::to_string(id), id == designTile_ ? kDesignerAccent : kDesignerText);
    }
    drawDesignerText(sidebar, liveMapBottom() + 4, std::to_string(ids.size()) + " tiles  |  " +
        std::to_string(designTile_) + " selected", kDesignerMuted);
}

std::string GameplayMenu::designValidation() const {
    using Design = fs_knl::CustomMission;
    const auto placed = [&](int marker) { return draft_.contains(draft_.markers[marker]); };
    if (!placed(Design::Agent1) && !placed(Design::Agent2) &&
        !placed(Design::Agent3) && !placed(Design::Agent4)) return "Place at least one agent start.";
    if (draft_.goal != Design::Extract && draft_.goal != Design::RivalRace && draft_.hostiles.empty()) return "Place the hostile target.";
    if (draft_.goal != Design::DefeatHostile && !placed(Design::Extraction)) return "Place an extraction point.";
    if (draft_.goal == Design::RivalRace) {
        if (!placed(Design::RivalStart)) return "Place the rival start.";
        if (!placed(Design::CaptureTarget)) return "Place the capture target.";
        if (!placed(Design::RivalExtraction)) return "Place the rival extraction point.";
        if (draft_.markers[Design::Extraction] == draft_.markers[Design::RivalExtraction])
            return "Choose separate extraction points.";
    }
    if (draft_.protectCivilians && draft_.civilianAreas.empty()) return "Place the civilian area.";
    return {};
}

void GameplayMenu::drawMissionPanel() {
    using Design = fs_knl::CustomMission;
    const int formWidth = missionFormWidth();
    const int summaryX = formWidth + 26;
    const std::string *values[] = {&draft_.title, &draft_.targets, &draft_.briefing};
    const char *labels[] = {"Mission title", "Targets", "Briefing"};
    const char *placeholders[] = {"Name this mission", "Who or what is the target?", "Tell the squad what they need to know."};
    constexpr int tops[] = {75, 135, 212};
    constexpr int heights[] = {29, 51, 105};
    for (int i = 0; i < 3; ++i) {
        drawDesignerText(12, tops[i], labels[i], kDesignerMuted);
        g_System.drawFillRect({12, tops[i] + 21}, formWidth, heights[i],
            designerField_ == i + 1 ? kDesignerSelected : kDesignerSurface);
        const bool empty = values[i]->empty();
        std::string display = empty ? (reviewingBriefing_ ? "No " + std::string(i == 0 ? "title" : i == 1 ? "targets" : "briefing") + " written." :
            placeholders[i]) : *values[i];
        if (designerField_ == i + 1 && !empty) display += "_";
        const auto lines = wrappedDesignerText(display, (formWidth - 16) / kDesignerFontAdvance);
        const int maxLines = (heights[i] - 5) / 17;
        const int firstLine = designerField_ == i + 1 ? (std::max)(0, static_cast<int>(lines.size()) - maxLines) : 0;
        for (int line = 0; line < maxLines && firstLine + line < static_cast<int>(lines.size()); ++line)
            drawDesignerText(20, tops[i] + 23 + line * 17, lines[firstLine + line],
                empty ? kDesignerMuted : kDesignerText);
    }
    drawDesignerText(summaryX, 75, reviewingBriefing_ ? "Mission orders" : "Mission summary", kDesignerAccent);
    if (draft_.goal == Design::RivalRace) {
        drawDesignerButton(summaryX, 99, 201, goalNames[Design::RivalRace], true);
        drawDesignerText(summaryX, 129, "Capture on contact.", kDesignerText);
        drawDesignerText(summaryX, 148, "Escort to your exit.", kDesignerText);
        drawDesignerText(summaryX, 167, "Fail if rival extracts", kDesignerMuted);
        if (reviewingBriefing_) drawDesignerText(summaryX, 186, "or the target dies.", kDesignerMuted);
    } else {
        for (int i = 0; i < 3; ++i) {
            if (reviewingBriefing_ && i != draft_.goal) continue;
            drawDesignerButton(summaryX, reviewingBriefing_ ? 99 : 99 + i * 29, 201, goalNames[i], i == draft_.goal);
        }
    }
    if (!reviewingBriefing_)
        drawDesignerButton(12, 342, 234, draft_.goal == Design::RivalRace ?
            "Rival Corporation: On" : "Rival Corporation: Off", draft_.goal == Design::RivalRace);
    const int rulesY = reviewingBriefing_ ? (draft_.goal == Design::RivalRace ? 209 : 135) : 190;
    drawDesignerText(summaryX, rulesY, "Fails if squad is lost", kDesignerText);
    drawDesignerButton(summaryX, rulesY + 24, 201,
        draft_.protectCivilians ? "Protect civilians: On" : "Protect civilians: Off", draft_.protectCivilians);
    int agents = 0;
    for (int i = Design::Agent1; i <= Design::Agent4; ++i) agents += draft_.contains(draft_.markers[i]);
    drawDesignerText(summaryX, rulesY + 59, "Agent starts: " + std::to_string(agents), kDesignerMuted);
    drawDesignerText(summaryX, rulesY + 78, "Hostiles: " + std::to_string(draft_.hostiles.size()), kDesignerMuted);
    drawDesignerText(summaryX, rulesY + 89, "Civilian areas: " + std::to_string(draft_.civilianAreas.size()), kDesignerMuted);
    drawDesignerText(summaryX, rulesY + 105, draft_.contains(draft_.markers[Design::Extraction]) ?
        "Extraction: Placed" : "Extraction: None placed", kDesignerMuted);
    const auto policy = reviewingBriefing_ ? briefingGuardPolicy_ : draft_.guardPolicy;
    const std::string guardLabel = std::string("Guards: ") + guardPolicyNames[policy];
    if (reviewingBriefing_) drawDesignerText(summaryX, rulesY + 133, guardLabel, kDesignerAccent);
    else {
        drawDesignerButton(summaryX, rulesY + 122, 201, guardLabel, true);
        if (policy == Design::RandomGuards) {
            constexpr const char *choices[] = {"All", "Neutral", "You", "Rival"};
            constexpr int offsets[] = {0, 37, 106, 146};
            constexpr int widths[] = {34, 66, 37, 54};
            for (int i = 0; i < 4; ++i)
                drawDesignerButton(summaryX + offsets[i], rulesY + 151, widths[i], choices[i],
                    (draft_.guardRandomMask & (1u << i)) != 0);
        }
    }
}

void GameplayMenu::drawDesignerSize() {
    drawDesignerText(12, 42, "Custom map size", kDesignerAccent);
    drawDesignerText(12, 77, "Width", kDesignerText);
    drawDesignerText(12, 109, "Height", kDesignerText);
    drawDesignerButton(91, 74, 25, "-");
    drawDesignerButton(91, 106, 25, "-");
    drawDesignerText(129, 77, std::to_string(requestedMapWidth_), kDesignerText);
    drawDesignerText(129, 109, std::to_string(requestedMapHeight_), kDesignerText);
    drawDesignerButton(161, 74, 25, "+");
    drawDesignerButton(161, 106, 25, "+");
    drawDesignerButton(12, 149, 80, "Apply", true);
    drawDesignerButton(99, 149, 79, "Cancel");
    drawDesignerText(12, 188, "16 to 64 tiles per side. Each click changes 4 tiles.", kDesignerMuted);
    drawDesignerText(12, 209, "Shrinking trims the right and bottom edges. Undo restores them.", kDesignerMuted);
}

void GameplayMenu::handleDesignerSize(Point2D point) {
    using Design = fs_knl::CustomMission;
    if (point.y >= 149 && point.y < 174 && point.x >= 12 && point.x < 178) {
        if (point.x < 92 && (draft_.width != requestedMapWidth_ || draft_.height != requestedMapHeight_)) {
            rememberDesignerEdit();
            draft_.resize(requestedMapWidth_, requestedMapHeight_);
            designX_ = designY_ = 0;
            designStatus_ = "Map size updated.";
        }
        choosingMapSize_ = false;
        return;
    }
    const bool width = point.y >= 74 && point.y < 99;
    const bool height = point.y >= 106 && point.y < 131;
    if ((!width && !height) || !((point.x >= 91 && point.x < 116) || (point.x >= 161 && point.x < 186))) return;
    auto &value = width ? requestedMapWidth_ : requestedMapHeight_;
    value = std::clamp(value + (point.x >= 161 ? 4 : -4), Design::minSize, Design::maxSize);
}

void GameplayMenu::drawMapDesigner() {
    const auto canvas = g_System.canvasSize();
    g_System.drawFillRect({0, 0}, canvas.x, canvas.y, kDesignerBackground);
    drawDesignerText(12, 10, "Map Designer", kDesignerAccent);
    if (choosingCampaignMap_) {
        drawCampaignMapPicker();
        return;
    }
    if (choosingMapSize_) {
        drawDesignerSize();
        return;
    }
    if (choosingDraftName_) {
        drawDesignerText(12, 48, duplicatingMap_ ? "Name the duplicate" : "Mission filename", kDesignerMuted);
        drawDesignerButton(12, 74, 310,
            (designerFilenameInput_.empty() ? "default draft" : designerFilenameInput_) + "_", true);
        if (duplicatingMap_) {
            drawDesignerButton(12, 108, 140, "Create copy", true);
            drawDesignerButton(160, 108, 81, "Back");
            drawDesignerText(12, 144, captureSource_ ? "Copies the full campaign terrain." :
                "Copies the map and mission setup.", kDesignerMuted);
            drawDesignerText(12, 167, designStatus_, kDesignerAccent);
            return;
        }
        drawDesignerButton(12, 108, 91, "Save as", true);
        drawDesignerButton(111, 108, 75, "Open");
        drawDesignerButton(194, 108, 81, "Back");
        drawDesignerText(12, 144, "Enter a name to save or open that draft.", kDesignerMuted);
        drawDesignerText(12, 167, designStatus_, kDesignerAccent);
        int y = 194;
        for (const auto &name : designerDraftNames_) {
            if (y + 25 >= g_System.canvasSize().y) break;
            drawDesignerButton(12, y, 310, name.empty() ? "Default draft" : name, name == designerFilenameInput_);
            y += 28;
        }
        return;
    }
    if (captureSource_) {
        drawDesignerButton(146, 7, 141, "Campaign maps");
        drawDesignerButton(292, 7, 134, "Back to draft");
        drawDesignerButton(431, 7, 144, "Duplicate map");
        drawDesignerText(12, 41, campaignMapLabel(captureBlock_), kDesignerAccent);
    } else if (standaloneDesigner_) {
        drawDesignerButton(146, 7, 53, "New");
        drawDesignerButton(204, 7, 58, "Open");
        drawDesignerButton(267, 7, 58, "Save");
        drawDesignerButton(330, 7, 92, reviewingBriefing_ ? "Deploy" : "Playtest", true);
        drawDesignerButton(427, 7, 62, reviewingBriefing_ ? "Back" : "Menu");
        if (!reviewingBriefing_) {
            drawDesignerButton(494, 7, 60, "Undo");
            drawDesignerButton(559, 7, 78, "Save as");
            drawDesignerButton(12, 38, 73, "Terrain", designerTab_ == 0);
            drawDesignerButton(89, 38, 90, "Placement", designerTab_ == 1);
            drawDesignerButton(183, 38, 72, "Mission", designerTab_ == 2);
            drawDesignerButton(259, 38, 88, "Buildings", designerTab_ == 3);
            if (designerTab_ == 2) drawDesignerButton(352, 38, 144, "Duplicate map");
        }
    } else {
        drawDesignerButton(12 + 120, 7, 59, "Undo");
        drawDesignerButton(12, 38, 78, "Terrain", designerTab_ == 0);
        drawDesignerButton(94, 38, 88, "Buildings", designerTab_ == 3);
        drawDesignerButton(designerButtonX() - 74, 7, 64, "Close");
        drawDesignerButton(designerButtonX(), 7, 122, "Save map", true);
    }

    if (standaloneDesigner_ && (designerTab_ == 2 || reviewingBriefing_)) {
        drawMissionPanel();
        const std::string warning = designValidation();
        if (!warning.empty())
            drawDesignerText(12, liveMapBottom() + 4, warning, kDesignerAccent);
    } else {
        drawDesignerText(352, 41, "Layer " + std::to_string(designZ_), kDesignerMuted);
        drawDesignerButton(420, 38, 27, "-");
        drawDesignerButton(451, 38, 27, "+");
        drawDesignerButton(483, 38, 45, designerTopDown_ ? "Iso" : "Top");
        drawDesignerButton(533, 38, 25, "-");
        drawDesignerText(560, 41, std::to_string(designerZoom_) + "%", kDesignerMuted);
        drawDesignerButton(604, 38, 25, "+");
        drawLiveMap();
        auto *map = designerMap();
        const int width = map ? map->maxX() : draft_.width;
        const int height = map ? map->maxY() : draft_.height;
        const std::string dimensions = std::to_string(width) + " x " + std::to_string(height);
        const int sizeX = (std::max)(292, liveMapWidth() - 144);
        if (!map) drawDesignerButton(sizeX, liveMapBottom() + 1, 141, "Size " + dimensions);
        else drawDesignerText(sizeX, liveMapBottom() + 4, dimensions + " tiles", kDesignerMuted);
        if (designerTab_ == 0) {
            drawDesignerPalette();
        } else if (designerTab_ == 3) {
            drawBuildingPalette();
        } else {
            const int x = livePaletteLeft();
            using Design = fs_knl::CustomMission;
            const bool racePage = draft_.goal == Design::RivalRace && racePlacementPage_;
            const int first = racePage ? Design::Extraction : Design::Agent1;
            const int end = racePage ? Design::MarkerCount : Design::RivalStart;
            for (int i = first; i < end; ++i)
                drawDesignerButton(x, 74 + 28 * (i - first), 185, placementNames[i], placementMode_ == i);
            if (!racePage) {
                drawDesignerButton(x, 274, 185, draft_.hostileType ? "Type: Enemy agent" : "Type: Guard");
                drawDesignerButton(x, 304, 185, "Civilian count: " + std::to_string(draft_.civilianCount));
            }
            if (draft_.goal == Design::RivalRace)
                drawDesignerButton(x, 335, 185, racePage ? "Actors" : "Race markers");
        }
        drawDesignerText(12, liveMapBottom() + 4, designerTab_ == 3 ?
            (map ? "Select two footprint corners" : "Preview and stamp terrain") :
            (designerTab_ == 1 ? "Place / right-click to remove" :
                "Ctrl+click pick / R-click erase"), kDesignerMuted);
    }
    if (!designStatus_.empty()) drawDesignerText(12, liveMapBottom() + 17, designStatus_, kDesignerAccent);
}

void GameplayMenu::focusDesignerField(int field) {
    if (field == designerField_) return;
    designerField_ = field;
    if (field < 0) g_System.stopReceiveText();
    else g_System.startReceiveText();
}

void GameplayMenu::selectDesignerTab(int tab) {
    focusDesignerField(-1);
    designerTab_ = tab;
    designPainting_ = false;
    buildingCorner_ = buildingEnd_ = {-1, -1, -1};
    captureAutomaticBase_ = true;
    namingCapture_ = false;
    confirmingBuildingDelete_ = false;
    if (tab == 3) loadBuildingLibrary();
    if (tab == 0) placementMode_ = -1;
    if (tab == 1) {
        racePlacementPage_ = draft_.goal == fs_knl::CustomMission::RivalRace;
        placementMode_ = racePlacementPage_ ? fs_knl::CustomMission::Extraction : fs_knl::CustomMission::Agent1;
    }
}

bool GameplayMenu::handleDesignerText(const fs_eng::FS_Key &key) {
    if (designerField_ < 0) return false;
    std::string *fields[] = {&designerTileSearch_, &draft_.title, &draft_.targets, &draft_.briefing, &designerFilenameInput_, &buildingName_};
    constexpr size_t limits[] = {3, 44, 100, 240, 24};
    auto &value = *fields[designerField_];
    auto append = [&](char ch) {
        if (ch < 32 || ch > 126 || value.size() >= limits[designerField_]) return;
        if (designerField_ == 0 && (ch < '0' || ch > '9')) return;
        if (designerField_ == 4 && !((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
            (ch >= '0' && ch <= '9') || ch == ' ' || ch == '_' || ch == '-')) return;
        value += ch;
    };
    if (key.keyCode == fs_eng::kKeyCode_Escape || key.keyCode == fs_eng::kKeyCode_Return) {
        focusDesignerField(-1);
        if (key.keyCode == fs_eng::kKeyCode_Escape) choosingDraftName_ = false;
        return true;
    }
    if (key.keyCode == fs_eng::kKeyCode_Backspace && !value.empty()) value.pop_back();
    if (key.keyCode == fs_eng::kKeyCode_Delete) value.clear();
    if (key.keyCode == fs_eng::kKeyCode_Text && key.codePoint >= 32 && key.codePoint <= 126)
        append(static_cast<char>(key.codePoint));
    if (key.keyCode == fs_eng::kKeyCode_V && g_System.isKeyModStatePressed(fs_eng::KMD_CTRL)) {
        for (const char ch : g_System.clipboardText()) append(ch == '\n' ? ' ' : ch);
    }
    if (designerField_ == 0) designerTileRow_ = 0;
    return true;
}

void GameplayMenu::handleDesignerToolbar(Point2D point) {
    using Design = fs_knl::CustomMission;
    if (!reviewingBriefing_ && designerTab_ == 2 && point.y >= 38 && point.y < 63 &&
        point.x >= 352 && point.x < 496) {
        showDuplicateMapDialog();
        return;
    }
    if (point.y < 35) {
        focusDesignerField(-1);
        if (point.x >= 146 && point.x < 199 && !reviewingBriefing_) {
            rememberDesignerEdit();
            draft_ = Design{};
            designerFilename_.clear();
            designX_ = designY_ = designZ_ = 0;
            selectDesignerTab(0);
            designStatus_ = "New mission created.";
        } else if (point.x >= 204 && point.x < 262 && !reviewingBriefing_) {
            showDesignerDraftChooser();
        } else if (point.x >= 267 && point.x < 325 && !reviewingBriefing_) {
            saveCustomDraft();
        } else if (point.x >= 330 && point.x < 422) {
            if (!reviewingBriefing_) {
                designStatus_.clear();
                briefingGuardPolicy_ = draft_.guardPolicy;
                if (briefingGuardPolicy_ == Design::RandomGuards) {
                    std::mt19937 random(std::random_device{}());
                    std::vector<Design::GuardPolicy> allowed;
                    for (int policy = Design::HostileToAll; policy <= Design::AlliedWithRival; ++policy)
                        if (draft_.guardRandomMask & (1u << policy))
                            allowed.push_back(static_cast<Design::GuardPolicy>(policy));
                    std::uniform_int_distribution<size_t> select(0, allowed.size() - 1);
                    briefingGuardPolicy_ = allowed[select(random)];
                }
                reviewingBriefing_ = true;
            } else if (designValidation().empty()) {
                if (g_missionCtrl.loadCustomMission(draft_, briefingGuardPolicy_)) {
                    reviewingBriefing_ = false;
                    menu_manager_->gotoMenu(fs_game_menus::kMenuIdGameplay);
                } else {
                    designStatus_ = "Check that all start points have clear ground.";
                }
            }
        } else if (point.x >= 559 && point.x < 637 && !reviewingBriefing_) {
            showDesignerDraftChooser();
        } else if (point.x >= 494 && point.x < 554 && !reviewingBriefing_) {
            undoDesignerEdit();
        } else if (point.x >= 427 && point.x < 489) {
            if (reviewingBriefing_) {
                reviewingBriefing_ = false;
                designStatus_.clear();
            } else {
                menu_manager_->gotoMenu(fs_game_menus::kMenuIdMain);
            }
        }
        return;
    }
    if (reviewingBriefing_) return;
    if (point.y >= 38 && point.y < 64) {
        if (point.x >= 12 && point.x < 85) selectDesignerTab(0);
        if (point.x >= 89 && point.x < 179) selectDesignerTab(1);
        if (point.x >= 183 && point.x < 255) selectDesignerTab(2);
        if (point.x >= 259 && point.x < 347) selectDesignerTab(3);
        return;
    }
    if (designerTab_ != 2) return;
    if (point.y >= 342 && point.y < 367 && point.x >= 12 && point.x < 246) {
        focusDesignerField(-1);
        rememberDesignerEdit();
        draft_.goal = draft_.goal == Design::RivalRace ? Design::Extract : Design::RivalRace;
        return;
    }
    focusDesignerField(-1);
    if (point.x >= 12 && point.x < 12 + missionFormWidth()) {
        if (point.y >= 96 && point.y < 125) focusDesignerField(1);
        if (point.y >= 156 && point.y < 207) focusDesignerField(2);
        if (point.y >= 233 && point.y < 338) focusDesignerField(3);
    } else if (point.x >= missionFormWidth() + 26) {
        if (draft_.goal != Design::RivalRace && point.y >= 99 && point.y < 183) draft_.goal = static_cast<Design::Goal>((point.y - 99) / 29);
        if (point.y >= 214 && point.y < 239) draft_.protectCivilians = !draft_.protectCivilians;
        if (point.y >= 312 && point.y < 337) {
            rememberDesignerEdit();
            draft_.guardPolicy = static_cast<Design::GuardPolicy>((draft_.guardPolicy + 1) % (Design::RandomGuards + 1));
        }
        if (draft_.guardPolicy == Design::RandomGuards && point.y >= 341 && point.y < 366) {
            const int x = point.x - missionFormWidth() - 26;
            const int policy = x < 37 ? 0 : x < 106 ? 1 : x < 146 ? 2 : 3;
            const unsigned mask = draft_.guardRandomMask ^ (1u << policy);
            if (x < 200 && mask != 0) {
                rememberDesignerEdit();
                draft_.guardRandomMask = mask;
            }
        }
    }
}

namespace {
std::filesystem::path customDraftPath(const std::string &name) {
    std::filesystem::path config;
    fs_utl::File::getUserConfFullPath(config);
    return config.parent_path() / (name.empty() ? "custom-mission.txt" : "mission-" + name + ".txt");
}
}

namespace {
std::filesystem::path buildingLibraryPath() {
    return customDraftPath({}).parent_path() / "building-library.txt";
}
}

void GameplayMenu::loadBuildingLibrary() {
    buildings_.clear();
    buildingIndex_ = 0;
    buildingSource_ = nullptr;
    std::ifstream file(buildingLibraryPath());
    std::string line;
    while (std::getline(file, line)) {
        BuildingReference item{};
        std::istringstream record(line);
        if (!(record >> item.mapId >> item.x >> item.y >> item.z >> item.width >> item.height >> item.layers)) continue;
        record >> std::quoted(item.name);
        if (item.x >= 0 && item.x <= 255 && item.y >= 0 && item.y <= 255 &&
            item.z >= 0 && item.z < 64 && item.width > 0 && item.width <= fs_knl::CustomMission::maxSize &&
            item.height > 0 && item.height <= fs_knl::CustomMission::maxSize && item.layers > 0 && item.layers <= 12)
            buildings_.push_back(item);
    }
    if (standaloneDesigner_ && !buildings_.empty())
        buildingSource_ = g_missionCtrl.loadPrefabMap(buildings_[0].mapId);
}

std::string GameplayMenu::campaignMapLabel(int blockIndex) {
    const Block &block = g_Session.getBlock(blockIndex);
    return std::to_string(block.mis_id) + "  " + getMessage(block.name + 1);
}

void GameplayMenu::drawCampaignMapPicker() {
    drawDesignerButton(146, 7, 74, "Back");
    drawDesignerButton(226, 7, 32, "<");
    drawDesignerText(268, 10, std::to_string(campaignMapPage_ + 1) + " / " +
        std::to_string(kCampaignPageCount), kDesignerMuted);
    drawDesignerButton(324, 7, 32, ">");
    drawDesignerText(12, 42, "Choose a campaign map to capture buildings", kDesignerAccent);
    for (int slot = 0; slot < kCampaignPageSize; ++slot) {
        const int block = campaignMapPage_ * kCampaignPageSize + slot;
        if (block >= GameSession::NB_MISSION) break;
        drawDesignerButton(12 + slot / kCampaignRows * 308, 69 + slot % kCampaignRows * 28,
            300, campaignMapLabel(block), captureSource_ && captureBlock_ == block);
    }
    if (!designStatus_.empty()) drawDesignerText(12, 354, designStatus_, kDesignerAccent);
}

void GameplayMenu::handleCampaignMapPicker(Point2D point) {
    if (point.y >= 7 && point.y < 32) {
        if (point.x >= 146 && point.x < 220) choosingCampaignMap_ = false;
        if (point.x >= 226 && point.x < 258 && campaignMapPage_ > 0) --campaignMapPage_;
        if (point.x >= 324 && point.x < 356 && campaignMapPage_ + 1 < kCampaignPageCount)
            ++campaignMapPage_;
        return;
    }
    if (point.x < 12 || point.x >= 620 || point.y < 69 || point.y >= 69 + kCampaignRows * 28 ||
        (point.x - 12) % 308 >= 300 || (point.y - 69) % 28 >= 25) return;
    const int block = campaignMapPage_ * kCampaignPageSize +
        (point.x - 12) / 308 * kCampaignRows + (point.y - 69) / 28;
    if (block >= GameSession::NB_MISSION) return;
    auto *map = g_missionCtrl.loadCampaignTerrain(g_Session.getBlock(block).mis_id);
    if (!map) {
        designStatus_ = "Campaign terrain could not be loaded.";
        return;
    }
    if (!captureSource_) draftCamera_ = {designX_, designY_, designZ_, designerZoom_, designerTopDown_};
    captureSource_ = map;
    captureBlock_ = block;
    choosingCampaignMap_ = false;
    selectDesignerTab(3);
    designZ_ = 0;
    const int x = map->maxX() / 2;
    const int y = map->maxY() / 2;
    designX_ = designerTopDown_ ? (x - 7) * 24 : (x - y) * kIsoHalfWidth;
    designY_ = designerTopDown_ ? (y - 7) * 24 : (x + y - 14) * kIsoHalfHeight;
    designStatus_.clear();
}

void GameplayMenu::returnToBuildingLibrary() {
    captureSource_ = nullptr;
    designX_ = draftCamera_.x;
    designY_ = draftCamera_.y;
    designZ_ = draftCamera_.layer;
    designerZoom_ = draftCamera_.zoom;
    designerTopDown_ = draftCamera_.topDown;
    selectDesignerTab(3);
}

void GameplayMenu::drawBuildingPalette() {
    const int x = livePaletteLeft();
    if (designerMap()) {
        drawDesignerText(x, 74, "Capture building", kDesignerAccent);
        drawDesignerButton(x, 102, 184, captureAutomaticBase_ ? "Base: Auto" : "Base: Layer " +
            std::to_string(designZ_), captureAutomaticBase_);
        if (buildingCorner_[0] < 0) {
            drawDesignerText(x, 143, "Click the first corner", kDesignerMuted);
            drawDesignerText(x, 162, "of the footprint.", kDesignerMuted);
        } else {
            const auto end = buildingEnd_[0] >= 0 ? buildingEnd_ :
                (inLiveMap(designPointer_) ? liveMapCell(designPointer_, designZ_, designX_, designY_,
                    designerZoom_, designerTopDown_) : buildingCorner_);
            const auto volume = captureVolume(end);
            drawDesignerText(x, 143, std::to_string(volume.width) + " x " + std::to_string(volume.height) +
                " footprint", kDesignerText);
            drawDesignerText(x, 164, volume.layers > 0 ? "Layers " + std::to_string(volume.z) +
                " to " + std::to_string(volume.z + volume.layers - 1) : "No terrain in volume", kDesignerAccent);
            if (buildingEnd_[0] >= 0) {
                if (namingCapture_) {
                    drawDesignerButton(x, 196, 184, buildingName_.empty() ? "Name this building" :
                        buildingName_.substr(0, 20), designerField_ == 5);
                    drawDesignerButton(x, 226, 184, "Save building", true);
                } else {
                    drawDesignerButton(x, 196, 184, "Name and save", true);
                    drawDesignerButton(x, 226, 184, "Clear selection");
                }
            } else {
                drawDesignerText(x, 196, "Click opposite corner.", kDesignerMuted);
            }
        }
        return;
    }
    drawDesignerButton(x, 72, 184, "Campaign maps");
    if (buildings_.empty()) {
        drawDesignerText(x, 102, "No saved buildings.", kDesignerText);
        return;
    }
    const auto &item = buildings_[buildingIndex_];
    drawDesignerButton(x, 102, 44, "<");
    drawDesignerButton(x + 142, 102, 44, ">");
    drawDesignerText(x + 54, 105, std::to_string(buildingIndex_ + 1) + " / " + std::to_string(buildings_.size()), kDesignerText);
    drawDesignerText(x, 141, item.name.empty() ? "Campaign map " + std::to_string(item.mapId) :
        item.name.substr(0, 22), kDesignerText);
    drawDesignerText(x, 164, std::to_string(item.width) + " x " + std::to_string(item.height) +
        " / " + std::to_string(item.layers) + " layers", kDesignerMuted);
    if (buildingSource_ && item.x + item.width <= buildingSource_->maxX() &&
        item.y + item.height <= buildingSource_->maxY() && item.z + item.layers < buildingSource_->maxZ()) {
        constexpr int width = 184;
        constexpr int height = 115;
        g_System.setViewport(x, 188, width, height);
        g_System.drawFillRect({0, 0}, width, height, kDesignerSurface);
        const int zoom = std::clamp((std::min)(width * 100 / ((item.width + item.height) * 32),
            height * 100 / ((item.width + item.height + item.layers + 2) * 16)), 1, 100);
        const int offsetX = width / 2 - (item.width - item.height) * 16 * zoom / 100;
        const int offsetY = 2 + item.layers * 16 * zoom / 100;
        auto *tiles = buildingSource_->getTileManager();
        for (int depth = 0; depth < item.width + item.height + item.layers - 2; ++depth)
            for (int z = item.layers - 1; z >= 0; --z)
                for (int tx = 0; tx < item.width; ++tx) {
                    const int ty = depth - z - tx;
                    if (ty < 0 || ty >= item.height) continue;
                    auto *tile = tiles->getTile(buildingSource_->tileAt(item.x + tx, item.y + ty, item.z + z));
                    if (tile->notTransparent())
                        tiles->drawTile(tile, offsetX + (tx - ty - 1) * 32 * zoom / 100,
                            offsetY + (tx + ty - z - 1) * 16 * zoom / 100, zoom);
                }
        g_System.resetViewport();
    }
    drawDesignerButton(x, 309, 184, confirmingBuildingDelete_ ? "Confirm removal" : "Remove slot");
    if (confirmingBuildingDelete_) drawDesignerButton(x, 338, 184, "Cancel");
}

bool GameplayMenu::buildingFits(const fs_knl::CustomMission::Cell &cell) const {
    using Design = fs_knl::CustomMission;
    if (!buildingSource_ || buildings_.empty()) return false;
    const auto &item = buildings_[buildingIndex_];
    const auto [x, y, z] = cell;
    if (item.x + item.width > buildingSource_->maxX() || item.y + item.height > buildingSource_->maxY() ||
        item.z + item.layers >= buildingSource_->maxZ() ||
        x < 0 || y < 0 || z < 0 || x + item.width > draft_.width || y + item.height > draft_.height ||
        z + item.layers > Design::layers) return false;
    for (int dy = 0; dy < item.height; ++dy)
        for (int dx = 0; dx < item.width; ++dx)
            for (int dz = 0; dz < item.layers; ++dz) {
                const int tile = buildingSource_->tileAt(item.x + dx, item.y + dy, item.z + dz);
                const int dest = draft_.tile(x + dx, y + dy, z + dz);
                if (tile != 0 && dest != 0 && !(z + dz == 0 && dest == 13) && dest != tile) return false;
            }
    return true;
}

void GameplayMenu::chooseBuildingCell(Point2D point) {
    using Design = fs_knl::CustomMission;
    const auto cell = liveMapCell(point, designZ_, designX_, designY_, designerZoom_, designerTopDown_);
    const auto [x, y, z] = cell;
    auto *map = designerMap();
    if (!map) {
        if (!buildingFits(cell)) {
            designStatus_ = "Building does not fit or overlaps existing terrain.";
            return;
        }
        rememberDesignerEdit();
        const auto &item = buildings_[buildingIndex_];
        for (int dy = 0; dy < item.height; ++dy)
            for (int dx = 0; dx < item.width; ++dx)
                for (int dz = 0; dz < item.layers; ++dz) {
                    const int tile = buildingSource_->tileAt(item.x + dx, item.y + dy, item.z + dz);
                    if (tile != 0) draft_.tile(x + dx, y + dy, z + dz) = static_cast<uint8_t>(tile);
                }
        designStatus_ = "Building placed.";
        return;
    }

    if (x < 0 || x >= map->maxX() || y < 0 || y >= map->maxY()) return;
    if (buildingCorner_[0] < 0 || buildingEnd_[0] >= 0) {
        namingCapture_ = false;
        focusDesignerField(-1);
        buildingCorner_ = cell;
        buildingEnd_ = {-1, -1, -1};
        designStatus_ = "Click the opposite corner.";
    } else {
        buildingEnd_ = cell;
        designStatus_ = "Review the box and save the capture.";
    }
}

GameplayMenu::BuildingReference GameplayMenu::captureVolume(const fs_knl::CustomMission::Cell &end) const {
    auto *map = designerMap();
    const int x = std::clamp(end[0], 0, map->maxX() - 1);
    const int y = std::clamp(end[1], 0, map->maxY() - 1);
    const int left = (std::min)(x, buildingCorner_[0]);
    const int top = (std::min)(y, buildingCorner_[1]);
    const int width = std::abs(x - buildingCorner_[0]) + 1;
    const int height = std::abs(y - buildingCorner_[1]) + 1;
    int low = map->maxZ();
    int high = -1;
    for (int z = captureAutomaticBase_ ? 0 : designZ_; z < map->maxZ() - 1; ++z) {
        bool nonempty = false;
        for (int dy = top; dy < top + height && !nonempty; ++dy)
            for (int dx = left; dx < left + width && !nonempty; ++dx)
                nonempty = map->tileAt(dx, dy, z) != 0;
        if (nonempty) {
            low = (std::min)(low, z);
            high = z;
        }
    }
    const int base = captureAutomaticBase_ && high >= 0 ? low : designZ_;
    return {map->id(), left, top, base, width, height, (std::max)(0, high - base + 1)};
}

void GameplayMenu::saveBuildingCapture() {
    using Design = fs_knl::CustomMission;
    if (buildingEnd_[0] < 0) return;
    const auto item = captureVolume(buildingEnd_);
    if (item.width > Design::maxSize || item.height > Design::maxSize) {
        designStatus_ = "Building footprint exceeds the maximum custom map size.";
        return;
    }
    if (item.layers == 0 || item.layers > Design::layers) {
        designStatus_ = "Choose terrain within the 12-layer limit.";
        return;
    }
    std::ofstream file(buildingLibraryPath(), std::ios::app);
    file << item.mapId << ' ' << item.x << ' ' << item.y << ' ' << item.z << ' ' <<
        item.width << ' ' << item.height << ' ' << item.layers << ' ' << std::quoted(buildingName_) << '\n';
    file.close();
    if (file) {
        buildingCorner_ = buildingEnd_ = {-1, -1, -1};
        namingCapture_ = false;
        focusDesignerField(-1);
    }
    designStatus_ = file ? "Building added to the library." : "Could not save building reference.";
}

void GameplayMenu::deleteBuildingSlot() {
    if (buildings_.empty()) return;
    const auto path = buildingLibraryPath();
    auto temp = path;
    temp += ".tmp";
    std::ofstream file(temp, std::ios::trunc);
    for (size_t i = 0; i < buildings_.size(); ++i) {
        if (i == buildingIndex_) continue;
        const auto &item = buildings_[i];
        file << item.mapId << ' ' << item.x << ' ' << item.y << ' ' << item.z << ' ' <<
            item.width << ' ' << item.height << ' ' << item.layers << ' ' << std::quoted(item.name) << '\n';
    }
    file.close();
    std::error_code error;
    if (file) std::filesystem::rename(temp, path, error);
    if (!file || error) {
        designStatus_ = "Could not remove building slot.";
        return;
    }
    confirmingBuildingDelete_ = false;
    loadBuildingLibrary();
    designStatus_ = "Building slot removed.";
}

void GameplayMenu::showDesignerDraftChooser() {
    duplicatingMap_ = false;
    choosingDraftName_ = true;
    designerFilenameInput_ = designerFilename_;
    designerDraftNames_.clear();
    const auto defaultPath = customDraftPath({});
    std::error_code error;
    if (std::filesystem::is_regular_file(defaultPath, error)) designerDraftNames_.emplace_back();
    error.clear();
    std::filesystem::directory_iterator files(defaultPath.parent_path(), error);
    const std::filesystem::directory_iterator end;
    for (; !error && files != end; files.increment(error)) {
        const auto path = files->path();
        const auto stem = path.stem().string();
        if (path.extension() == ".txt" && stem.starts_with("mission-") && stem.size() > 8 && stem.size() <= 40)
            designerDraftNames_.push_back(stem.substr(8));
    }
    std::sort(designerDraftNames_.begin(), designerDraftNames_.end());
    designStatus_.clear();
    focusDesignerField(4);
}

void GameplayMenu::showDuplicateMapDialog() {
    choosingDraftName_ = duplicatingMap_ = true;
    if (captureSource_) {
        designerFilenameInput_ = "Campaign " + std::to_string(g_Session.getBlock(captureBlock_).mis_id) + " copy";
    } else {
        designerFilenameInput_ = designerFilename_.empty() ? "Mission copy" : designerFilename_.substr(0, 27) + " copy";
    }
    designStatus_.clear();
    focusDesignerField(4);
}

void GameplayMenu::duplicateDesignerMap() {
    using Design = fs_knl::CustomMission;
    const auto &name = designerFilenameInput_;
    if (name.find_first_not_of(' ') == std::string::npos) {
        designStatus_ = "Enter a name for the copy.";
        focusDesignerField(4);
        return;
    }
    std::error_code error;
    if (std::filesystem::exists(customDraftPath(name), error) || error) {
        designStatus_ = "Choose a new name for the copy.";
        focusDesignerField(4);
        return;
    }

    Design copy;
    if (captureSource_) {
        const int width = captureSource_->maxX();
        const int height = captureSource_->maxY();
        const int layers = captureSource_->maxZ() - 1;
        if (width < Design::minSize || width > Design::maxSize ||
            height < Design::minSize || height > Design::maxSize ||
            layers < 1 || layers > Design::layers) {
            designStatus_ = "This map is outside the supported draft dimensions.";
            return;
        }
        copy.resize(width, height);
        copy.title = campaignMapLabel(captureBlock_).substr(0, 44);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                for (int z = 0; z < layers; ++z)
                    copy.tile(x, y, z) = static_cast<uint8_t>(captureSource_->tileAt(x, y, z));
    } else {
        copy = draft_;
    }
    if (!writeCustomDraft(copy, name, true)) {
        designStatus_ = "Could not create the copy. Check the name and try again.";
        focusDesignerField(4);
        return;
    }
    choosingDraftName_ = duplicatingMap_ = false;
    focusDesignerField(-1);
    designStatus_ = "Copy saved. Use Open to edit it.";
}

void GameplayMenu::saveCustomDraft() {
    designStatus_ = writeCustomDraft(draft_, designerFilename_, false) ?
        "Mission saved." : "Could not save the mission.";
}

bool GameplayMenu::writeCustomDraft(const fs_knl::CustomMission &draft, const std::string &name, bool newFile) {
    using Design = fs_knl::CustomMission;
    const auto path = customDraftPath(name);
    auto temp = path;
    temp += newFile ? ".copy.tmp" : ".tmp";
    std::ofstream file(temp);
    file << "FS_MISSION_7 " << draft.goal << ' ' << draft.protectCivilians << ' '
        << draft.hostileType << ' ' << draft.civilianCount << ' ' << draft.guardPolicy << ' ' << draft.guardRandomMask << ' ' << draft.width << ' ' << draft.height << '\n';
    for (const auto &marker : draft.markers)
        file << marker[0] << ' ' << marker[1] << ' ' << marker[2] << '\n';
    for (int y = 0; y < draft.height; ++y) {
        for (int x = 0; x < draft.width; ++x)
            for (int z = 0; z < Design::layers; ++z)
                file << static_cast<int>(draft.tile(x, y, z)) << ' ';
        file << '\n';
    }
    file << std::quoted(draft.title) << '\n' << std::quoted(draft.targets) << '\n'
        << std::quoted(draft.briefing) << '\n';
    for (const auto *placements : {&draft.civilianAreas, &draft.hostiles}) {
        file << placements->size() << '\n';
        for (const auto &item : *placements)
            file << item.cell[0] << ' ' << item.cell[1] << ' ' << item.cell[2] << ' ' << item.value << '\n';
    }
    file.close();
    std::error_code error;
    if (file && !newFile) {
        std::filesystem::rename(temp, path, error);
        return !error;
    }
    if (file) std::filesystem::create_hard_link(temp, path, error);
    std::error_code cleanupError;
    std::filesystem::remove(temp, cleanupError);
    return file && !error;
}

void GameplayMenu::openCustomDraft() {
    using Design = fs_knl::CustomMission;
    std::ifstream file(customDraftPath(designerFilename_));
    Design loaded;
    std::string version;
    int goal = -1;
    file >> version >> goal >> loaded.protectCivilians >> loaded.hostileType >> loaded.civilianCount;
    designStatus_ = "Could not open the mission.";
    if (!file || (version != "FS_MISSION_1" && version != "FS_MISSION_2" && version != "FS_MISSION_3" && version != "FS_MISSION_4" && version != "FS_MISSION_5" && version != "FS_MISSION_6" && version != "FS_MISSION_7") || goal < 0 || goal > (version == "FS_MISSION_7" ? Design::RivalRace : Design::DefeatThenExtract) ||
        loaded.hostileType < 0 || loaded.hostileType > 1 || loaded.civilianCount < 1 ||
        loaded.civilianCount > 9) return;
    loaded.goal = static_cast<Design::Goal>(goal);
    if (version == "FS_MISSION_4" || version == "FS_MISSION_5" || version == "FS_MISSION_6" || version == "FS_MISSION_7") {
        int policy;
        if (!(file >> policy >> loaded.guardRandomMask) || policy < Design::HostileToAll ||
            policy > Design::RandomGuards || loaded.guardRandomMask < 1 || loaded.guardRandomMask > 15) return;
        loaded.guardPolicy = static_cast<Design::GuardPolicy>(policy);
    } else {
        loaded.guardPolicy = Design::AlliedWithRival;
    }
    if (version == "FS_MISSION_6" || version == "FS_MISSION_7") {
        int width, height;
        if (!(file >> width >> height) || width < Design::minSize || width > Design::maxSize ||
            height < Design::minSize || height > Design::maxSize) return;
        loaded.resize(width, height);
    }
    const int savedMarkers = version == "FS_MISSION_7" ? Design::MarkerCount : Design::RivalStart;
    for (int i = 0; i < savedMarkers; ++i) {
        auto &marker = loaded.markers[i];
        if (!(file >> marker[0] >> marker[1] >> marker[2]) ||
            (!loaded.contains(marker) && marker != Design::Cell{-1, -1, -1})) return;
    }
    const int savedLayers = (version == "FS_MISSION_5" || version == "FS_MISSION_6" || version == "FS_MISSION_7") ? Design::layers : 3;
    for (int y = 0; y < loaded.height; ++y)
        for (int x = 0; x < loaded.width; ++x)
            for (int z = 0; z < savedLayers; ++z) {
                int id;
                if (!(file >> id) || id < 0 || id >= fs_eng::TileManager::kNumOfTiles) return;
                loaded.tile(x, y, z) = static_cast<uint8_t>(id);
            }
    if (version != "FS_MISSION_1" &&
        (!(file >> std::quoted(loaded.title) >> std::quoted(loaded.targets) >> std::quoted(loaded.briefing)) ||
         loaded.title.size() > 44 || loaded.targets.size() > 100 || loaded.briefing.size() > 240)) return;
    if (version == "FS_MISSION_3" || version == "FS_MISSION_4" || version == "FS_MISSION_5" || version == "FS_MISSION_6" || version == "FS_MISSION_7") {
        auto readPlacements = [&](std::vector<Design::Placement> &items, int minimum, int maximum) {
            int count;
            if (!(file >> count) || count < 0 || count > Design::maxPlacements) return false;
            for (int i = 0; i < count; ++i) {
                Design::Placement item{};
                if (!(file >> item.cell[0] >> item.cell[1] >> item.cell[2] >> item.value) ||
                    !loaded.contains(item.cell) || item.value < minimum || item.value > maximum) return false;
                items.push_back(item);
            }
            return true;
        };
        if (!readPlacements(loaded.civilianAreas, 1, 9) || !readPlacements(loaded.hostiles, 0, 1)) return;
    } else {
        if (loaded.contains(loaded.markers[Design::CivilianArea]))
            loaded.civilianAreas.push_back({loaded.markers[Design::CivilianArea], loaded.civilianCount});
        if (loaded.contains(loaded.markers[Design::Hostile]))
            loaded.hostiles.push_back({loaded.markers[Design::Hostile], loaded.hostileType});
    }
    loaded.markers[Design::CivilianArea] = loaded.markers[Design::Hostile] = {-1, -1, -1};
    file >> std::ws;
    if (!file.eof()) return;
    rememberDesignerEdit();
    draft_ = std::move(loaded);
    designX_ = designY_ = designZ_ = 0;
    designStatus_ = "Mission opened.";
}

void GameplayMenu::saveMapDesign() {
    if (designEdits_.empty()) return;
    auto *map = mission_->get_map();
    std::vector<uint8_t> originalTiles;
    for (const auto &[key, id] : designEdits_) {
        const auto [x, y, z] = key;
        originalTiles.push_back(static_cast<uint8_t>(map->tileAt(x, y, z)));
        map->patchMap(x, y, z, id);
    }
    const bool saved = map->saveEditedLayout();
    size_t index = 0;
    for (const auto &[key, id] : designEdits_)
        map->patchMap(key[0], key[1], key[2], originalTiles[index++]);
    designStatus_ = saved ? "Saved. Restart FreeSynd to play." : "Could not save the map.";
}

void GameplayMenu::handleRender() {
    if (mapDesigner_) {
        drawMapDesigner();
        return;
    }
    if (spriteReference_) {
        drawSpriteReference();
        return;
    }
    if (showFrameTiming_) {
        const auto start = std::chrono::steady_clock::now();
        map_renderer_.render(displayOriginPt_);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        mapRenderMs_ = mapRenderMs_ * 0.9 + ms * 0.1;
    } else {
        map_renderer_.render(displayOriginPt_);
    }
    drawDrones();
    g_System.drawFillRect({0, 0}, 129, g_System.canvasSize().y, menu_manager_->kMenuColorBlack);
    agt_sel_renderer_.render(selection_, mission_->getSquad(), missionPalette_);
    drawSquadGroups();
    drawSelectAllButton();
    drawMissionHint();
    drawWeaponSelectors();
    const Point2D canvas = g_System.canvasSize();
    mm_renderer_.setCameraTile(mission_->get_map()->screenToTilePoint(
        displayOriginPt_.x + (canvas.x - 129) / 2, displayOriginPt_.y + canvas.y / 2));
    mm_renderer_.render(missionPalette_);
    const auto designerColor = menu_manager_->kMenuColorYellow;
    g_System.drawFillRect({designerButtonX(), kDesignerButtonY}, kDesignerButtonWidth, kDesignerButtonHeight,
        menu_manager_->kMenuColorBlack);
    g_System.drawRect({designerButtonX(), kDesignerButtonY}, kDesignerButtonWidth, kDesignerButtonHeight, designerColor);
    gameFont()->drawText(designerButtonX() + 10, 12,
        g_missionCtrl.isCustomMission() ? "END PLAYTEST" : "MAP DESIGN", designerColor);

    if (showFrameTiming_) {
        std::ostringstream timing;
        timing << std::fixed << std::setprecision(1) << "FRAME " << frameMs_ << "  MAP " << mapRenderMs_
               << "  SIM " << simulationMs_ << " MS";
        g_System.drawFillRect({139, 8}, 293, 18, menu_manager_->kMenuColorBlack);
        gameFont()->drawText(144, 12, timing.str(), menu_manager_->kMenuColorWhite);
    }
    if (paused_) {
        drawPausePanel();
    }

#ifdef _DEBUG
    // drawing of different sprites
//    g_SpriteMgr.sprite(9 * 40 + 1)->draw(0, 0, 0, false, true);
#if 0
    // 1601 == start of weapons icons for sidebar
    // 1621 == start of selected weapons icons for sidebar
    // 1748 == start of agent selectors for sidebar
    // 1772 == start of selected agent selectors for sidebar
    g_Screen.clear(1);
    int x = 0, y = 0, my = 0;
    for (int i = 1756; i < g_SpriteMgr.spriteCount(); i++) {
        Sprite *s = g_SpriteMgr.sprite(i);

        if (y + s->height() > GAME_SCREEN_HEIGHT) {
            printf("last sprite %i\n", i - 1);
            break;
        }

        if (x + s->width() > GAME_SCREEN_WIDTH) {
            x = 0;
            y += my;
            my = 0;
        }

        s->draw(x, y, 0);
        x += s->width();
        if (s->height() > my)
            my = s->height();
    }
#endif
    // this is used in combination with keys
#ifdef ANIM_PLUS_FRAME_VIEW
    g_SpriteMgr.drawFrame(qanim, qframe, 320, 200);
#endif
#endif

#ifdef FS_TRACK_FPS
    std::stringstream fpsText;
    static uint32_t current_time = 0;
    static uint32_t last_time = 0;
    static float fps = 0;
    static int frame = 0;

    current_time = g_System.getTicks();

    uint32_t elapsed = current_time - last_time;
    frame++;

    if (elapsed > 1000) {
        fps = (float) frame / ((float) elapsed / 1000.0f);
        frame = 0;
        last_time = current_time;
    }

    fpsText << "FPS: " << fps; 
    gameFont()->drawText(10, g_System.canvasSize().y - 15, fpsText.str().c_str(), menu_manager_->kMenuColorYellow);
#endif
}

void GameplayMenu::handleLeave()
{
    g_System.setExpandedCanvas(false);
    focusDesignerField(-1);
    reviewingBriefing_ = false;
    choosingDraftName_ = false;
    duplicatingMap_ = false;
    choosingMapSize_ = false;
    choosingCampaignMap_ = false;
    if (standaloneDesigner_) {
        if (captureSource_) returnToBuildingLibrary();
        designPainting_ = false;
        designPointer_ = {-1, -1};
        return;
    }
    const bool wasPlaytest = g_missionCtrl.isCustomMission();
    mapDesigner_ = false;
    designX_ = designY_ = designZ_ = 0;
    designEdits_.clear();
    terrainUndo_.clear();
    designStatus_.clear();
    draggingRadar_ = false;
    g_MusicMgr.stopCurrentSong();

    // Remove handlers to prevent events coming after the end of mission
    EventManager::remove_listener(handleAgentDied_);
    EventManager::remove_listener(handleWeaponSelected_);
    EventManager::remove_listener(handleAgentWarned_);
    EventManager::remove_listener(handleMissionEnded_);

    selection_.clear();
    drones_.clear();
    pilotedDrone_ = pendingDroneClick_ = nullptr;
    droneStatus_.clear();
    droneStatusMs_ = 0;

    tick_count_ = 0;
    last_animate_tick_ = 0;
    last_motion_x_ = 320;
    last_motion_y_ = 240;
    displayOriginPt_.x = 0;
    displayOriginPt_.y = 0;
    target_ = NULL;
    mission_ = NULL;
    mm_renderer_.detach();
    if (wasPlaytest) g_missionCtrl.destroyMission();
    scroll_x_ = 0;
    scroll_y_ = 0;
    paused_ = false;
    cameraControls_ = false;
    editingCameraKey_ = -1;
    spriteReference_ = false;
    referenceWalk_ = false;
    referencePlaying_ = false;
    referenceTime_ = 0;
    ipa_chng_.ipa_chng = -1;
}

void GameplayMenu::handleMouseMotion(Point2D point, [[maybe_unused]] uint32_t state) {
    if (mapDesigner_) {
        designPointer_ = point;
        if (designPainting_ && designerTab_ < 2 && !reviewingBriefing_) editLiveMap(point, true, designErasing_);
        return;
    }
    if (spriteReference_) return;
    if (draggingRadar_) {
        panCameraFromRadar(point);
        return;
    }
    last_motion_x_ = point.x;
    last_motion_y_ = point.y;
    // locking mouse motion on ipa change until mouseup is recieved
    if (ipa_chng_.ipa_chng != -1 && menu_manager_->isMouseDragged()) {
        fs_knl::PedInstance *p = mission_->ped(ipa_chng_.agent_used);
        if (p->isAlive()) {
            uint8_t percent = agt_sel_renderer_.getPercentageAnyX(
                ipa_chng_.agent_used, point.x);

            // if agent is in selected group we will update all groups IPA
            if (selection_.isAgentSelected(ipa_chng_.agent_used)) {
                for (uint8_t i = 0; i < fs_knl::Squad::kMaxSlot; ++i) {
                    if (selection_.isAgentSelected(i)) {
                        setIPAForAgent(i, (IPAStim::IPAType)ipa_chng_.ipa_chng,
                            percent);
                    }
                }
            } else {
                setIPAForAgent(ipa_chng_.agent_used,
                    (IPAStim::IPAType)ipa_chng_.ipa_chng, percent);
            }
            return;
        } else
            ipa_chng_.ipa_chng = -1;
    }

    if (last_motion_x_ < 5) {
        scroll_x_ = - SCROLL_STEP;
    } else if (last_motion_x_ > g_System.canvasSize().x - 5) {
        scroll_x_ = SCROLL_STEP;
    }

    if (last_motion_y_ < 5) {
        scroll_y_ = - SCROLL_STEP;
    } else if (last_motion_y_ > g_System.canvasSize().y - 5) {
        scroll_y_ = SCROLL_STEP;
    }

    bool inrange = false;
    target_ = NULL;

    if (point.x > 128) {
        for (size_t i = mission_->getSquad()->size(); mission_ && i < mission_->numPeds(); ++i) {
            fs_knl::PedInstance *p = mission_->ped(i);
            if (p->isAlive() && p->isDrawable()) {
                Point2D scPt;
                mission_->get_map()->tileToScreenPoint(p->position(), &scPt);
                int px = scPt.x - 10;
                int py = scPt.y - (1 + p->tileZ()) * fs_eng::Tile::kTileHeight/3
                    - (p->offZ() * fs_eng::Tile::kTileHeight/3) / 128;

                if (point.x - 129 + displayOriginPt_.x >= px && point.y + displayOriginPt_.y >= py &&
                    point.x - 129 + displayOriginPt_.x < px + 21 && point.y + displayOriginPt_.y < py + 34)
                {
                    // mouse pointer is on the object, so it's the new target
                    target_ = p;
                    inrange = selection_.isTargetInRange(mission_, target_);
                    break;
                }
            }
        }

        for (size_t i = 0; mission_ && i < mission_->numVehicles(); ++i) {
            fs_knl::Vehicle *v = mission_->vehicle(i);
            // TrainHead cannot be selected to prevent player from putting agents in it
            if (v->isAlive() && v->getType() != fs_knl::Vehicle::kVehicleTypeTrainHead) {
                Point2D scPt;
                mission_->get_map()->tileToScreenPoint(v->position(), &scPt);
                int px = scPt.x - 20;
                int py = scPt.y - 10 - v->tileZ() * fs_eng::Tile::kTileHeight/3;

                if (point.x - 129 + displayOriginPt_.x >= px && point.y + displayOriginPt_.y >= py &&
                    point.x - 129 + displayOriginPt_.x < px + 40 && point.y + displayOriginPt_.y < py + 32)
                {
                    target_ = v;
                    inrange = selection_.isTargetInRange(mission_, target_);
                    break;
                }
            }
        }

        for (size_t i = 0; mission_ && i < mission_->numWeaponsOnGround(); ++i) {
            fs_knl::WeaponInstance *w = mission_->weaponOnGround(i);

            if (w->isDrawable()) {
                Point2D scPt;
                mission_->get_map()->tileToScreenPoint(w->position(), &scPt);
                int px = scPt.x - 10;
                int py = scPt.y + 4 - w->tileZ() * fs_eng::Tile::kTileHeight/3
                    - (w->offZ() * fs_eng::Tile::kTileHeight/3) / 128;

                if (point.x - 129 + displayOriginPt_.x >= px && point.y + displayOriginPt_.y >= py &&
                    point.x - 129 + displayOriginPt_.x < px + 20 && point.y + displayOriginPt_.y < py + 15)
                {
                    target_ = w;
                    break;
                }
            }
        }
#if 0
#ifdef _DEBUG
        for (int i = 0; mission_ && i < mission_->numStatics(); ++i) {
            Static *s = mission_->statics(i);

            if (s->map() != -1) {
                Point2D scPt;
                mission_->get_map()->tileToScreenPoint(w->position(), &scPt);
                int px = scPt.x - 10;
                int py = scPt.y + 4 - s->tileZ() * Tile::kTileHeight/3
                    - (s->offZ() * Tile::kTileHeight/3) / 128;

                if (x - 129 + displayOriginPt_.x >= px && y + displayOriginPt_.y >= py &&
                    x - 129 + displayOriginPt_.x < px + 20 && y + displayOriginPt_.y < py + 15)
                {
                    target_ = s;
                    break;
                }
            }
        }
#endif
#endif
    }

    if (target_) {
        if (target_->is(fs_knl::MapObject::kNaturePed) ||
            target_->is(fs_knl::MapObject::kNatureVehicle)) {
            if (inrange)
                g_System.useTargetRedCursor();
            else
                g_System.useTargetCursor();
        } else if (target_->is(fs_knl::MapObject::kNatureWeapon)) {
            g_System.usePickupCursor();
        }
    } else if (point.x > 128) {
            g_System.usePointerCursor();
    } else {
            g_System.usePointerYellowCursor();
    }

    if (point.x < 129 && isPlayerShooting_) {
        stopShootingEvent();
    }

    if (isPlayerShooting_) {
        // update direction for each shooting player
        fs_knl::WorldPoint aimedAtLocW;
        if (getAimedAt(point.x, point.y, &aimedAtLocW)) {
            for (size_t slot = 0; slot < fs_knl::Squad::kMaxSlot; ++slot) {
                if (!(firingAgentMask_ & (size_t{1} << slot))) continue;
                auto *pAgent = mission_->getSquad()->member(slot);
                if (pAgent && pAgent->isAlive() && pAgent->isUsingWeapon()) {
                    // If ped is currently shooting
                    // then update the action with new shooting target
                    pAgent->updateShootingTarget(aimedAtLocW);
                }
            }
        }
    }
}

bool GameplayMenu::handleMouseDown(Point2D point, int button)
{
    if (mapDesigner_) {
        if (choosingCampaignMap_) {
            if (button == kMouseLeftButton) handleCampaignMapPicker(point);
            return true;
        }
        if (captureSource_ && !choosingDraftName_ && point.y < 35) {
            if (button == kMouseLeftButton && point.x >= 146 && point.x < 287) {
                focusDesignerField(-1);
                choosingCampaignMap_ = true;
            } else if (button == kMouseLeftButton && point.x >= 292 && point.x < 426) {
                returnToBuildingLibrary();
            } else if (button == kMouseLeftButton && point.x >= 431 && point.x < 575) {
                showDuplicateMapDialog();
            }
            return true;
        }
        if (choosingMapSize_) {
            if (button == kMouseLeftButton) handleDesignerSize(point);
            return true;
        }
        if (standaloneDesigner_ && !captureSource_ && !choosingDraftName_ && !reviewingBriefing_ && designerTab_ != 2 &&
            button == kMouseLeftButton && point.y >= liveMapBottom() &&
            point.x >= (std::max)(292, liveMapWidth() - 144) && point.x < liveMapWidth()) {
            focusDesignerField(-1);
            requestedMapWidth_ = draft_.width;
            requestedMapHeight_ = draft_.height;
            choosingMapSize_ = true;
            return true;
        }
        if (choosingDraftName_) {
            if (button != kMouseLeftButton) return true;
            if (point.y >= 74 && point.y < 99 && point.x < 322) focusDesignerField(4);
            if (duplicatingMap_) {
                if (point.y >= 108 && point.y < 133) {
                    if (point.x >= 12 && point.x < 152) duplicateDesignerMap();
                    if (point.x >= 160 && point.x < 241) {
                        choosingDraftName_ = duplicatingMap_ = false;
                        focusDesignerField(-1);
                    }
                }
                return true;
            }
            if (point.y >= 108 && point.y < 133 && point.x >= 12 && point.x < 275) {
                focusDesignerField(-1);
                if (point.x < 186) {
                    const std::string previousName = designerFilename_;
                    designerFilename_ = designerFilenameInput_;
                    if (point.x < 103) {
                        saveCustomDraft();
                        if (designStatus_ == "Mission saved.") choosingDraftName_ = false;
                    } else {
                        openCustomDraft();
                        if (designStatus_ == "Mission opened.") choosingDraftName_ = false;
                    }
                    if (choosingDraftName_) designerFilename_ = previousName;
                } else {
                    choosingDraftName_ = false;
                }
            }
            if (point.y >= 194 && point.x >= 12 && point.x < 322) {
                const size_t index = (point.y - 194) / 28;
                if (index < designerDraftNames_.size()) {
                    designerFilenameInput_ = designerDraftNames_[index];
                    focusDesignerField(4);
                }
            }
            return true;
        }
        if (button == kMouseRightButton && inLiveMap(point) && designerTab_ == 3) {
            buildingCorner_ = buildingEnd_ = {-1, -1, -1};
            confirmingBuildingDelete_ = false;
            namingCapture_ = false;
            focusDesignerField(-1);
            return true;
        }
        if (button == kMouseRightButton && inLiveMap(point) && designerTab_ < 2 && !reviewingBriefing_) {
            focusDesignerField(-1);
            rememberDesignerEdit();
            designErasing_ = true;
            designPainting_ = placementMode_ < 0;
            editLiveMap(point, false, true);
            return true;
        }
        if (button != kMouseLeftButton) return true;
        if (!standaloneDesigner_ && point.y < 35 && point.x >= 132 && point.x < 191) {
            undoDesignerEdit();
            return true;
        }
        if (standaloneDesigner_ && !captureSource_ &&
            (point.y < kLiveMapTop || designerTab_ == 2 || reviewingBriefing_)) {
            handleDesignerToolbar(point);
        } else if (!standaloneDesigner_ && designerButtonHit(point)) {
            focusDesignerField(-1);
            saveMapDesign();
        } else if (!standaloneDesigner_ && point.y < 35 && point.x >= designerButtonX() - 74 &&
                   point.x < designerButtonX() - 10) {
            toggleMapDesigner();
        }
        if ((standaloneDesigner_ && (designerTab_ == 2 || reviewingBriefing_)) || !mapDesigner_) return true;

        if (!standaloneDesigner_ && point.y >= 38 && point.y < 63 && point.x >= 12 && point.x < 182) {
            selectDesignerTab(point.x >= 94 ? 3 : 0);
        } else if (point.y >= 38 && point.y < 63 && point.x >= 420 && point.x < 478) {
            designZ_ = std::clamp(designZ_ + (point.x >= 451 ? 1 : -1), 0, designerLayerLimit());
        } else if (point.y >= 38 && point.y < 63 && point.x >= 483 && point.x < 629) {
            if (point.x < 528) {
                const auto center = liveMapCell({liveMapWidth() / 2, (kLiveMapTop + liveMapBottom()) / 2},
                    designZ_, designX_, designY_, designerZoom_, designerTopDown_);
                designerTopDown_ = !designerTopDown_;
                const auto [x, y, z] = center;
                designX_ = designerTopDown_ ? (x - 7) * 24 : (x - y) * kIsoHalfWidth;
                designY_ = designerTopDown_ ? (y - 7) * 24 : (x + y - 14 - z) * kIsoHalfHeight;
            } else if (point.x < 558 || point.x >= 604) {
                designerZoom_ = std::clamp(designerZoom_ + (point.x >= 604 ? 25 : -25), 50, 200);
            }
        } else if (designerTab_ == 3) {
            if (inLiveMap(point)) {
                chooseBuildingCell(point);
            } else if (point.x >= livePaletteLeft() && point.x < livePaletteLeft() + 187) {
                const int x = point.x - livePaletteLeft();
                if (designerMap()) {
                    if (point.y >= 102 && point.y < 127) captureAutomaticBase_ = !captureAutomaticBase_;
                    if (point.y >= 196 && point.y < 221 && buildingEnd_[0] >= 0) {
                        if (!namingCapture_) buildingName_.clear();
                        namingCapture_ = true;
                        focusDesignerField(5);
                    }
                    if (point.y >= 226 && point.y < 251) {
                        if (namingCapture_) saveBuildingCapture();
                        else buildingCorner_ = buildingEnd_ = {-1, -1, -1};
                    }
                } else if (point.y >= 72 && point.y < 97) {
                    designStatus_.clear();
                    choosingCampaignMap_ = true;
                } else if (!buildings_.empty()) {
                    if (point.y >= 102 && point.y < 127 && (x < 44 || x >= 142)) {
                        const size_t delta = x < 44 ? buildings_.size() - 1 : 1;
                        buildingIndex_ = (buildingIndex_ + delta) % buildings_.size();
                        buildingSource_ = g_missionCtrl.loadPrefabMap(buildings_[buildingIndex_].mapId);
                        confirmingBuildingDelete_ = false;
                    } else if (point.y >= 309 && point.y < 334) {
                        if (confirmingBuildingDelete_) deleteBuildingSlot();
                        else confirmingBuildingDelete_ = true;
                    } else if (point.y >= 338 && point.y < 363) {
                        confirmingBuildingDelete_ = false;
                    }
                }
            }
        } else if (inLiveMap(point)) {
            focusDesignerField(-1);
            if (designerTab_ == 0 && g_System.isKeyModStatePressed(fs_eng::KMD_CTRL)) {
                designPainting_ = false;
                pickDesignerTile(point);
                return true;
            }
            rememberDesignerEdit();
            designErasing_ = false;
            designPainting_ = placementMode_ < 0;
            editLiveMap(point, false);
        } else if (point.x >= livePaletteLeft() && point.y >= 74 && point.y < liveMapBottom()) {
            const int x = point.x - livePaletteLeft();
            if (designerTab_ == 1) {
                using Design = fs_knl::CustomMission;
                const bool race = draft_.goal == Design::RivalRace;
                if (race && point.y >= 335 && point.y < 360) {
                    racePlacementPage_ = !racePlacementPage_;
                    placementMode_ = racePlacementPage_ ? Design::Extraction : Design::Agent1;
                } else if (race && racePlacementPage_) {
                    if (point.y < 186) placementMode_ = Design::Extraction + (point.y - 74) / 28;
                } else {
                    if (point.y < 267) placementMode_ = (point.y - 74) / 28;
                    else if (point.y >= 274 && point.y < 299) draft_.hostileType = 1 - draft_.hostileType;
                    else if (point.y >= 304 && point.y < 329) draft_.civilianCount = draft_.civilianCount % 9 + 1;
                }
            } else if (point.y < 99) {
                focusDesignerField(-1);
                if (x < 26 || x >= 159) {
                    designerTileGroup_ = (designerTileGroup_ + (x >= 159 ? 1 : 6)) % 7;
                    designerTileRow_ = 0;
                }
            } else if (point.y >= 106 && point.y < 131) {
                if (x < 121) focusDesignerField(0);
                else if (x < 185) scrollDesignerPalette(x < 155 ? -1 : 1);
            } else if (point.y >= kDesignerCellTop) {
                focusDesignerField(-1);
                const int column = x / kDesignerCellWidth;
                const int row = (point.y - kDesignerCellTop) / kDesignerCellHeight;
                const auto ids = visibleDesignerTiles();
                const int index = (designerTileRow_ + row) * kLivePaletteColumns + column;
                if (column < kLivePaletteColumns && row < paletteRows() && index < static_cast<int>(ids.size())) {
                    designTile_ = ids[index];
                    placementMode_ = -1;
                }
            }
        }
        return true;
    }
    if (paused_ && !spriteReference_) {
        if (button == kMouseLeftButton) handleCameraControlsClick(point);
        return true;
    }
    if (button == kMouseLeftButton && !spriteReference_ && designerButtonHit(point)) {
        if (g_missionCtrl.isCustomMission()) menu_manager_->gotoMenu(fs_game_menus::kMenuIdDesigner);
        else toggleMapDesigner();
        return true;
    }
    if (paused_ || spriteReference_)
        return true;

    if (point.x < 129) {
        if (button == kMouseLeftButton && mission_->isRunning() && clickSquadGroupBadge(point)) {
            return true;
        }
        // Is control button pressed
        bool ctrl = g_System.isKeyModStatePressed(fs_eng::KMD_CTRL);

        // First check if player has clicked on agent selectors
        SelectorEvent selEvt;
        if (agt_sel_renderer_.hasClickedOnAgentSelector(point.x, point.y, selEvt)) {
            switch (selEvt.eventType) {
            case SelectorEvent::kSelectAgent:
                // Handle agent selection. Click on an agent changes selection
                // to it. If control key is pressed, add or removes agent from
                // current selection.
                selectAgent(selEvt.agentSlot, ctrl);
                break;
            case SelectorEvent::kSelectIpa:
                ipa_chng_.ipa_chng = selEvt.IpaType;
                ipa_chng_.agent_used = selEvt.agentSlot;
                setIPAForAgent(selEvt.agentSlot, selEvt.IpaType, selEvt.percentage);
                break;
            case SelectorEvent::kNone:
                break;
            }
        } else if (point.y >= 42 + 48 && point.y < 42 + 48 + 10) {
            // User clicked on the select all button
            selectAllAgents();
        }
        else if (point.y >= 2 + 46 + 44 + 10 + 46 + 44 + 15
                 && point.y < 2 + 46 + 44 + 10 + 46 + 44 + 15 + 64)
        {
            // user clicked on the weapon selector
            handleClickOnWeaponSelector(point, button);
        } else if (mm_renderer_.contains(point)) {
            if (button == kMouseRightButton) {
                mm_renderer_.toggleOverview();
            } else if (button == kMouseLeftButton && ctrl) {
                handleClickOnMinimap(point);
            } else if (button == kMouseLeftButton) {
                draggingRadar_ = true;
                panCameraFromRadar(point);
            }
        }
    } else {
        // User clicked on the map
        handleClickOnMap(point, button);
    }

    return true;
}

/*!
 * The user has clicked on the weapon selector.
 * \param point Mouse coord
 * \param button Mouse button that was clicked
 */
void GameplayMenu::handleClickOnWeaponSelector(Point2D point, int button) {
    uint8_t w_num = static_cast<uint8_t>(((point.y - (2 + 46 + 44 + 10 + 46 + 44 + 15)) / 32) * 4
            + point.x / 32);
    fs_knl::PedInstance *pLeader = selection_.leader();
    if (pLeader && pLeader->isAlive()) {
        bool is_ctrl = g_System.isKeyModStatePressed(fs_eng::KMD_CTRL);
        if (w_num < pLeader->numWeapons()) {
            auto *item = pLeader->weapon(w_num);
            if (item->isInstanceOf(fs_knl::Weapon::ReconDrone)) {
                if (button == kMouseLeftButton) clickDroneSlot(pLeader, item);
                return;
            }
            if (button == kMouseLeftButton) {
                // Button 1 : selection/deselection of weapon for all selection
                handleWeaponSelection(w_num, is_ctrl);
            } else {
                // Button 3 : drop weapon from selected agent inventory
                pLeader->addActionPutdown(w_num, is_ctrl);
            }
        }
    }
}

void GameplayMenu::setIPAForAgent(size_t slot, IPAStim::IPAType ipa_type, uint8_t percentage) {
    fs_knl::PedInstance *ped = mission_->ped(slot);
    if (ped->isDead())
        return;

    ped->setIPAAmount(ipa_type, percentage);
}

void GameplayMenu::updateIPALevelMeters(uint32_t elapsed) {
    for (auto it = mission_->getSquad()->alive_begin(); it != mission_->getSquad()->alive_end(); ++it) {
        (*it)->updateAllIPA(elapsed);
    }
}

/*!
 * React to a click on the map
 * @param point Where the player clicked in screen coordinates
 * @param button The mouse button he clicked
 */
void GameplayMenu::handleClickOnMap(Point2D point, int button) {
    fs_knl::TilePoint mapPt = mission_->get_map()->screenToTilePoint(displayOriginPt_.x + point.x - 129,
                    displayOriginPt_.y + point.y);
    if (pilotedDrone_) {
        if (button == kMouseLeftButton) setDroneDestination(mapPt);
        return;
    }
#ifdef _DEBUG
    if (g_System.isKeyModStatePressed(fs_eng::KMD_ALT)) {
        printf("Tile x:%d, y:%d, z:%d, ox:%d, oy:%d\n",
            mapPt.tx, mapPt.ty, mapPt.tz, mapPt.ox, mapPt.oy);

        if (target_) {
            printf("   > target(%i) : %s\n",
                target_->id(), target_->natureName());
        }

        int tileid = mission_->get_map()->tileAt(mapPt.tx, mapPt.ty, mapPt.tz);
        printf("Tile id %d\n", tileid);
        return;
    }
#endif //_DEBUG

    bool ctrl = g_System.isKeyModStatePressed(fs_eng::KMD_CTRL);
    if (button == kMouseLeftButton) {
        if (target_) {
            switch (target_->nature()) {
            case fs_knl::MapObject::kNatureWeapon:
                selection_.pickupWeapon(dynamic_cast<fs_knl::WeaponInstance *>(target_), ctrl);
                break;
            case fs_knl::MapObject::kNaturePed:
                selection_.followPed(dynamic_cast<fs_knl::PedInstance *>(target_));
                break;
            case fs_knl::MapObject::kNatureVehicle:
                selection_.enterOrLeaveVehicle(dynamic_cast<fs_knl::Vehicle *>(target_), ctrl);
                break;
            default:
                break;
            }
        } else if (mission_->getWalkable(mapPt)) {
            selection_.moveTo(mapPt, ctrl);
        }
    } else if (button == kMouseRightButton) {
        fs_knl::WorldPoint aimedAtLocW;
        if (getAimedAt(point.x, point.y, &aimedAtLocW)) {
            stopShootingEvent();
            firingAgentMask_ = selection_.selectedMask();
            isPlayerShooting_ = true;
            selection_.shootAt(aimedAtLocW);
        }
    }
}

void GameplayMenu::panCameraFromRadar(Point2D point) {
    const auto tile = mm_renderer_.minimapToMapPoint(point.add(-kMiniMapScreenPos.x, -kMiniMapScreenPos.y));
    centerMissionCamera(tile);
}

void GameplayMenu::centerMissionCamera(const fs_knl::TilePoint &tile, int altitudePixels) {
    auto *map = mission_->get_map();
    const Point2D canvas = g_System.canvasSize();
    Point2D destination;
    map->tileToScreenPoint(tile, &destination);
    const int viewWidth = canvas.x - 129;
    displayOriginPt_.x = std::clamp(destination.x - viewWidth / 2, 0, (std::max)(0, map->width() - viewWidth));
    displayOriginPt_.y = std::clamp(destination.y - altitudePixels - canvas.y / 2,
                                   0, (std::max)(0, map->height() - canvas.y));
    scroll_x_ = scroll_y_ = 0;
    target_ = nullptr;
}

/*!
 * User has clicked on the minimap. All selected agent go to destination.
 * Clicking on the minimap does not allow to shoot or to use objects.
 * \param point minimap coordinate
 */
void GameplayMenu::handleClickOnMinimap(Point2D point) {
    // convert minimap coordinate in map coordinate
    fs_knl::TilePoint pt = mm_renderer_.minimapToMapPoint(point.add(-kMiniMapScreenPos.x, -kMiniMapScreenPos.y));
    if (pilotedDrone_) {
        setDroneDestination(pt);
        return;
    }
    if (!selection_.leader()) return;
    // As minimap is flat, we can't see the height. So take the Z coordinate
    // of the leader as a reference
    pt.tz = selection_.leader()->tileZ();
    if (mission_->getWalkableClosestByZ(pt))
    {
        // Destination is walkable so go
        selection_.moveTo(pt, false);
     }
}

/*!
 * Set the point on the map the player is aiming at.
 * It depends on whether the player has clicked on a shootable target
 * or a point on the ground.
 * \param x mouse X coord on screen
 * \param y mouse Y coord on screen
 * \param pLocWToSet Finale location
 * \return True if location has been set.
 */
bool GameplayMenu::getAimedAt(int x, int y, fs_knl::WorldPoint *pLocWToSet) {
    bool locationSet = false;

    if (target_) {
        //  Player has aimed an object
        pLocWToSet->convertFromTilePoint(target_->position());
        // z is set to half the size of the object
        pLocWToSet->z += target_->sizeZ() >> 1;
        locationSet = true;
    } else {
        // Player is shooting on the ground
        fs_knl::TilePoint mapLocT = mission_->get_map()->screenToTilePoint(displayOriginPt_.x + x - 129,
                    displayOriginPt_.y + y);
        mapLocT.tz = 0;
        if (mission_->getShootableTile(&mapLocT)) {
            locationSet = true;
            pLocWToSet->convertFromTilePoint(mapLocT);
        }
    }

    return locationSet;
}

/*!
 *
 */
void GameplayMenu::stopShootingEvent()
{
    isPlayerShooting_ = false;
    const size_t firing = firingAgentMask_;
    firingAgentMask_ = 0;
    for (size_t slot = 0; slot < fs_knl::Squad::kMaxSlot; ++slot) {
        if (!(firing & (size_t{1} << slot))) continue;
        auto *agent = mission_->getSquad()->member(slot);
        if (agent && agent->isAlive()) agent->stopShooting();
    }
}


void GameplayMenu::handleMouseUp(Point2D point, int button)
{
    if (mapDesigner_) {
        designPainting_ = false;
        return;
    }

    ipa_chng_.ipa_chng = -1;

    if (button == kMouseLeftButton && draggingRadar_) {
        draggingRadar_ = false;
        if (!spriteReference_ && !mapDesigner_) panCameraFromRadar(point);
    }
    if (button == kMouseRightButton && isPlayerShooting_) {
        stopShootingEvent();
    }

}

bool GameplayMenu::handleUnMappedKey(const fs_eng::FS_Key key) {
    bool consumed = true;

    if (mapDesigner_ && handleDesignerText(key)) return true;
    if (choosingCampaignMap_) {
        if (key.keyCode == fs_eng::kKeyCode_Escape) choosingCampaignMap_ = false;
        if (key.keyCode == fs_eng::kKeyCode_PageUp && campaignMapPage_ > 0) --campaignMapPage_;
        if (key.keyCode == fs_eng::kKeyCode_PageDown && campaignMapPage_ + 1 < kCampaignPageCount)
            ++campaignMapPage_;
        return true;
    }
    if (choosingMapSize_) {
        if (key.keyCode == fs_eng::kKeyCode_Escape) choosingMapSize_ = false;
        return true;
    }
    if (choosingDraftName_) {
        if (key.keyCode == fs_eng::kKeyCode_Escape) choosingDraftName_ = false;
        return true;
    }
    if (mapDesigner_ && !reviewingBriefing_) {
        if (key.keyCode == fs_eng::kKeyCode_Z && g_System.isKeyModStatePressed(fs_eng::KMD_CTRL)) {
            undoDesignerEdit();
            return true;
        }
        if (key.keyCode == fs_eng::kKeyCode_Delete && designerTab_ < 2 && inLiveMap(designPointer_)) {
            rememberDesignerEdit();
            editLiveMap(designPointer_, false, true);
            return true;
        }
    }
    if (reviewingBriefing_) {
        if (key.keyCode == fs_eng::kKeyCode_Escape) reviewingBriefing_ = false;
        return true;
    }
    if (!standaloneDesigner_ && !spriteReference_ && key.keyCode == fs_eng::kKeyCode_F10) {
        toggleMapDesigner();
        return true;
    }
    if (mapDesigner_) {
        auto *map = designerMap();
        const int width = map ? map->maxX() : draft_.width;
        const int height = map ? map->maxY() : draft_.height;
        switch (key.keyCode) {
        case fs_eng::kKeyCode_Left: designX_ = (std::max)(-height * kIsoHalfWidth, designX_ - 32); break;
        case fs_eng::kKeyCode_Right: designX_ = (std::min)(width * kIsoHalfWidth, designX_ + 32); break;
        case fs_eng::kKeyCode_Up: designY_ = (std::max)(-(14 + designerLayerLimit()) * kIsoHalfHeight, designY_ - 16); break;
        case fs_eng::kKeyCode_Down: designY_ = (std::min)((width + height - 14) * kIsoHalfHeight, designY_ + 16); break;
        case fs_eng::kKeyCode_Q: designZ_ = (std::max)(0, designZ_ - 1); break;
        case fs_eng::kKeyCode_E:
            designZ_ = (std::min)(designerLayerLimit(), designZ_ + 1);
            break;
        case fs_eng::kKeyCode_PageUp: scrollDesignerPalette(-paletteRows()); break;
        case fs_eng::kKeyCode_PageDown: scrollDesignerPalette(paletteRows()); break;
        case fs_eng::kKeyCode_S:
            if (captureSource_) break;
            if (standaloneDesigner_) saveCustomDraft();
            else saveMapDesign();
            break;
        case fs_eng::kKeyCode_Escape:
            if (captureSource_) returnToBuildingLibrary();
            else if (standaloneDesigner_) menu_manager_->gotoMenu(fs_game_menus::kMenuIdMain);
            else toggleMapDesigner();
            break;
        default: break;
        }
        return true;
    }

#ifndef _DEBUG
    if (key.keyCode == fs_eng::kKeyCode_F11) {
        spriteReference_ = !spriteReference_;
        if (spriteReference_) {
            stopShootingEvent();
            ipa_chng_.ipa_chng = -1;
            scroll_x_ = scroll_y_ = 0;
            if (!paused_) g_MusicMgr.pause();
        } else if (!paused_) {
            g_MusicMgr.resume();
        }
        return true;
    }
#endif
    if (spriteReference_) {
        if (key.keyCode == fs_eng::kKeyCode_Escape) {
            spriteReference_ = false;
            if (!paused_) g_MusicMgr.resume();
        } else if (key.keyCode == fs_eng::kKeyCode_Space) {
            referenceWalk_ = !referenceWalk_;
            referenceTime_ = 0;
        } else if (key.keyCode == fs_eng::kKeyCode_P) {
            referencePlaying_ = !referencePlaying_;
        } else if (key.keyCode == fs_eng::kKeyCode_Left || key.keyCode == fs_eng::kKeyCode_Right) {
            const int count = referenceFrameCount();
            const int step = key.keyCode == fs_eng::kKeyCode_Left ? -1 : 1;
            referenceTime_ = ((static_cast<int>(referenceTime_ / kReferenceFrameTime) + count + step)
                % count) * kReferenceFrameTime;
            referencePlaying_ = false;
        }
        return true;
    }

    if (cameraControls_) {
        if (key.keyCode == fs_eng::kKeyCode_Escape) {
            if (editingCameraKey_ >= 0) editingCameraKey_ = -1;
            else cameraControls_ = false;
        } else if (editingCameraKey_ >= 0 && ((key.keyCode >= fs_eng::kKeyCode_Up &&
                   key.keyCode <= fs_eng::kKeyCode_Left) ||
                   (key.keyCode >= fs_eng::kKeyCode_A && key.keyCode <= fs_eng::kKeyCode_Z &&
                    key.keyCode != fs_eng::kKeyCode_P))) {
            const auto previous = cameraKeys_;
            for (auto &assigned : cameraKeys_)
                if (assigned == key.keyCode) assigned = cameraKeys_[editingCameraKey_];
            cameraKeys_[editingCameraKey_] = key.keyCode;
            if (!saveCameraBindings()) cameraKeys_ = previous;
            editingCameraKey_ = -1;
        }
        return true;
    }
    if (key.keyCode == fs_eng::kKeyCode_F8) {
        showFrameTiming_ = !showFrameTiming_;
        frameMs_ = simulationMs_ = mapRenderMs_ = 0;
        return true;
    }
    // Pause/unpause game
    if (key.keyCode == fs_eng::kKeyCode_P) {
        paused_ = !paused_;
        if (paused_) {
            stopShootingEvent();
            scroll_x_ = scroll_y_ = 0;
            loadDesignerFont();
            g_MusicMgr.pause();
        } else {
            g_MusicMgr.resume();
        }
        return true;
    }

    if (paused_)
        return true;

    bool ctrl = g_System.isKeyModStatePressed(fs_eng::KMD_CTRL);

    if (g_missionCtrl.isCustomMission() &&
        (key.keyCode == fs_eng::kKeyCode_Escape ||
         (key.keyCode == fs_eng::kKeyCode_Space && !mission_->isRunning()))) {
        menu_manager_->gotoMenu(fs_game_menus::kMenuIdDesigner);
        return true;
    }

    // SPACE is pressed when the mission failed or succeeded to return
    // to debrief menu
    if (key.keyCode == fs_eng::kKeyCode_Space) {
        if (mission_->completed() || mission_->failed()) {
            if (mission_->completed()) {
                // Display success animation
                menu_manager_->gotoMenu(fs_game_menus::kMenuIdFliSuccess);
            }
            else if (mission_->failed()) {
                menu_manager_->gotoMenu(fs_game_menus::kMenuIdFliFailedMission);
            }

            return true;
        }
    } else if (key.keyCode == fs_eng::kKeyCode_Escape) {
        if (mission_->isRunning()) {
            // Abort mission
            mission_->endWithStatus(fs_knl::Mission::kMissionStatusAborted);
        }
        // Display only the menu up animation
        menu_manager_->gotoMenu(fs_game_menus::kMenuIdFliMissionAborted);
        return true;
    }

    if (key.keyCode == fs_eng::kKeyCode_0) {
        selectAllAgents();
        return true;
    }
    if (key.keyCode >= fs_eng::kKeyCode_F1 && key.keyCode <= fs_eng::kKeyCode_F4) {
        selectAgent(key.keyCode - fs_eng::kKeyCode_F1,
            g_System.isKeyModStatePressed(fs_eng::KMD_SHIFT));
        return true;
    }
    if ((key.modifiers & fs_eng::KMD_SHIFT) && key.numberRow >= 1 && key.numberRow <= squadGroups_.size()) {
        if (!key.repeat && mission_->isRunning()) {
            handleSquadGroup(key.numberRow - 1, (key.modifiers & fs_eng::KMD_CTRL) != 0);
        }
        return true;
    }
    if (key.keyCode >= fs_eng::kKeyCode_1 && key.keyCode <= fs_eng::kKeyCode_8) {
        handleWeaponSelection(static_cast<uint8_t>(key.keyCode - fs_eng::kKeyCode_1), ctrl);
        return true;
    }
    if (!ctrl) {
        const auto binding = std::find(cameraKeys_.begin(), cameraKeys_.end(), key.keyCode);
        if (binding != cameraKeys_.end()) {
            const auto direction = binding - cameraKeys_.begin();
            if (direction < 2) scroll_x_ = direction == 0 ? -SCROLL_STEP : SCROLL_STEP;
            else scroll_y_ = direction == 2 ? -SCROLL_STEP : SCROLL_STEP;
            return true;
        }
    }

#ifdef _DEBUG
    if (key.keyCode == fs_eng::kKeyCode_F11) {
        mission_->endWithStatus(fs_knl::Mission::kMissionStatusCompleted);
        return true;
    } else if (key.keyCode == fs_eng::kKeyCode_F12) {
        mission_->endWithStatus(fs_knl::Mission::kMissionStatusFailed);
        return true;
    }
#else
    if (key.keyCode == fs_eng::kKeyCode_F12) {
        map_renderer_.toggleAgentArtwork();
        return true;
    }
#endif
    if ((key.keyCode == fs_eng::kKeyCode_D) && ctrl && mission_->isRunning()) {
        // save current selection as it will be modified when agents die
        std::vector<fs_knl::PedInstance *> agents_suicide;
        for (SquadSelection::Iterator it = selection_.begin();
                        it != selection_.end(); ++it) {
                agents_suicide.push_back(*it);
        }

        for (size_t i=0; i < agents_suicide.size(); i++) {
            agents_suicide[i]->commitSuicide();
        }
    } else {
        consumed = false;
    }

#ifdef _DEBUG
#if 0
    static int sound_num = 20;
    if (key.unicode == 'i') {
     g_SoundMgr.play((snd::InGameSample)sound_num);
     printf("sn %i\n", sound_num);
     sound_num++;
     if (sound_num == 33)
         sound_num = 20;
    }
#endif

#if 0
    if (key == KEY_i)
        mission_->ped(0)->setTileY(mission_->ped(0)->tileY() - 1);

    if (key == KEY_k)
        mission_->ped(0)->setTileY(mission_->ped(0)->tileY() + 1);

    if (key == KEY_j)
        mission_->ped(0)->setTileX(mission_->ped(0)->tileX() - 1);

    if (key == KEY_l)
        mission_->ped(0)->setTileX(mission_->ped(0)->tileX() + 1);

    if (key == KEY_PAGEUP) {
        if (mission_->ped(0)->tileZ() < mission_->mmax_z_)
            mission_->ped(0)->setTileZ(mission_->ped(0)->tileZ() + 1);
    }

    if (key == KEY_PAGEDOWN) {
        if (mission_->ped(0)->tileZ() > 0)
            mission_->ped(0)->setTileZ(mission_->ped(0)->tileZ() - 1);
    }

    if (key == KEY_o) {
        mission_->ped(0)->setOffZ(mission_->ped(0)->offZ() + 8);
        if (mission_->ped(0)->tileZ() >= mission_->mmax_z_) {
            mission_->ped(0)->setTileZ(mission_->mmax_z_ - 1);
            mission_->ped(0)->setOffZ(127);
        }
    }

    if (key == KEY_p) {
        mission_->ped(0)->setOffZ(mission_->ped(0)->offZ() - 8);
        if (mission_->ped(0)->tileZ() < 0) {
            mission_->ped(0)->setTileZ(0);
            mission_->ped(0)->setOffZ(0);
        }
    }
    if (mission_->ped(0)->offZ() != 0)
        mission_->ped(0)->setVisZ(mission_->ped(0)->tileZ() - 1);
    else
        mission_->ped(0)->setVisZ(mission_->ped(0)->tileZ());

    printf("%i %i %i\n", mission_->ped(0)->tileX(), mission_->ped(0)->tileY(),
        mission_->ped(0)->tileZ());
#endif

#ifdef ANIM_PLUS_FRAME_VIEW
    // used to see animations by number + frame
    if (key.unicode == 'a') {
        qanim--;
        if (qanim < 0)
            qanim = 0;
    }

    if (key.unicode == 's') {
        qanim++;
        if (qanim > 1969)
            qanim = 1969;
    }

    if (key.unicode == 'q') {
        qanim -= 8;
        if (qanim < 0)
            qanim = 0;
    }

    if (key.unicode == 'w') {
        qanim += 8;
        if (qanim > 1969)
            qanim = 1969;
    }

    if (key.unicode == 'x') {
        qframe++;
        if (qframe > 30)
            qframe = 0;
    }

    if (key.unicode == 'z') {
        qframe--;
        if (qframe < 0)
            qframe = 0;
    }

    if (key.unicode == ' ')
        printf("qanim %i qframe %i\n", qanim, qframe);
#endif

#if 0
    // when directional pathfinding will be implemented this will be used
    // for tests
    if (key == KEY_t) {
        mission_->vehicle(0)->setDirection(
                mission_->vehicle(0)->direction() + 1);
    }

    if (key == KEY_y) {
        mission_->vehicle(0)->setDirection(
                mission_->vehicle(0)->direction() - 1);
    }
#endif

#endif //_DEBUG

    return consumed;
}


void GameplayMenu::drawSelectAllButton() {
    // 64x10
    if(isButtonSelectAllPressed_) {
        g_SpriteMgr.drawSprite(1792, {0, 46 + 44});
        g_SpriteMgr.drawSprite(1793, {64, 46 + 44});
    } else {
        g_SpriteMgr.drawSprite(1796, {0, 46 + 44});
        g_SpriteMgr.drawSprite(1797, {64, 46 + 44});
    }
}

/*!
 * Manage the animation of the hint display.
 * We either display the current action of the squad leader or
 * the mission's objective if mission is ongoing or a status
 * if mission has failed.
 * For objective/status, the font is blinking and there is 
 * a yellow box to accentuate the display
 * @param elapsed 
 */
void GameplayMenu::updateMissionHint(uint32_t elapsed) {
    drawHintYellowRect_ = false;
    hintTimer_.update(elapsed);

    if (hintTimer_.state()) {
        fs_knl::PedInstance *pLeader = selection_.leader();
        if (pLeader->hasDestination()) {
            hint_ = getMessage("HINT_GOING");
        } else {
            hint_ = getMessage("HINT_OBSERVING");
        }
        if (pLeader->wePickupWeapon()) {
            hint_ = getMessage("HINT_PICKUP_WEAPON");
        }
        if (pLeader->isState(fs_knl::PedInstance::pa_smHit)) {
            hint_ = getMessage("HINT_HIT_BY_BULLET");
        }
        hintColor_ = 14;
    } else {
        hintColorTimer_.update(elapsed);
        hintColor_ = hintColorTimer_.state() ? 0 : 11;

        if (mission_->isRunning()) {
            if (target_ && 
                    target_->nature() == fs_knl::MapObject::kNatureWeapon && 
                    target_->isDrawable()) {
                // The player is pointing to a weapon on ground -> display the name of weapon
                hint_ = static_cast<fs_knl::WeaponInstance *>(target_)->name();
                hintColor_ = hintColorTimer_.state() ? 14 : 11;
            } else {
                mission_->objectiveMsg(hint_);
                drawHintYellowRect_ = hintColorTimer_.state();
            }
        } else {
            hintSpaceTimer_.update(elapsed);
            if (hintSpaceTimer_.state()) { // When true, we display the press space message
                hint_ = getMessage("HINT_PRESS_SPACE");
            } else {
                if (mission_->failed()) {
                    hint_ = getMessage("HINT_MISSION_FAILED");
                } else {
                    hint_ = getMessage("HINT_MISSION_COMPLETE");
                }
            }
        }
    }
}

/*!
 * @brief 
 */
void GameplayMenu::drawMissionHint() {
    g_SpriteMgr.drawSprite(1798, {0, 46 + 44 + 10 + 46 + 44 - 1});
    g_SpriteMgr.drawSprite(1799, {64, 46 + 44 + 10 + 46 + 44 - 1});

    if (drawHintYellowRect_) {
        g_System.drawFillRect({0, 46 + 44 + 10 + 46 + 44}, 128, 12, menu_manager_->kMenuColorYellow);
    }

    int width = gameFont()->textWidth(hint_, false);
    int x = 64 - width / 2;
    fs_eng::FSColor aColor;
    menu_manager_->getColorFromMenuPalette(hintColor_, aColor);
    gameFont()->drawText(x, 46 + 44 + 10 + 46 + 44 + 2 - 1, hint_, aColor);
}

namespace {
std::filesystem::path cameraBindingsPath() {
    return customDraftPath({}).parent_path() / "camera-keys.txt";
}
std::string cameraKeyName(fs_eng::FS_KeyCode key) {
    switch (key) {
    case fs_eng::kKeyCode_Left: return "Left arrow";
    case fs_eng::kKeyCode_Right: return "Right arrow";
    case fs_eng::kKeyCode_Up: return "Up arrow";
    case fs_eng::kKeyCode_Down: return "Down arrow";
    default: return std::string(1, static_cast<char>('A' + key - fs_eng::kKeyCode_A));
    }
}
}

void GameplayMenu::loadCameraBindings() {
    std::ifstream file(cameraBindingsPath());
    auto loaded = cameraKeys_;
    for (size_t i = 0; i < loaded.size(); ++i) {
        int key;
        if (!(file >> key) || !((key >= fs_eng::kKeyCode_Up && key <= fs_eng::kKeyCode_Left) ||
            (key >= fs_eng::kKeyCode_A && key <= fs_eng::kKeyCode_Z && key != fs_eng::kKeyCode_P))) return;
        const auto value = static_cast<fs_eng::FS_KeyCode>(key);
        if (std::find(loaded.begin(), loaded.begin() + i, value) != loaded.begin() + i) return;
        loaded[i] = value;
    }
    cameraKeys_ = loaded;
}

bool GameplayMenu::saveCameraBindings() const {
    const auto path = cameraBindingsPath();
    auto temp = path;
    temp += ".tmp";
    std::ofstream file(temp);
    for (auto key : cameraKeys_) file << static_cast<int>(key) << '\n';
    file.close();
    if (!file) return false;
    std::error_code error;
    std::filesystem::rename(temp, path, error);
    return !error;
}

void GameplayMenu::handleCameraControlsClick(Point2D point) {
    const auto canvas = g_System.canvasSize();
    const int x = canvas.x / 2 - 132;
    const int y = canvas.y / 2 - 100;
    if (point.x < x + 14 || point.x >= x + 250) return;
    if (!cameraControls_) {
        if (point.y >= y + 54 && point.y < y + 79) cameraControls_ = true;
        if (point.y >= y + 88 && point.y < y + 113) {
            paused_ = false;
            g_MusicMgr.resume();
        }
        return;
    }
    if (point.y >= y + 37 && point.y < y + 149) {
        const int row = (point.y - y - 37) / 28;
        editingCameraKey_ = row;
    } else if (point.y >= y + 157 && point.y < y + 182) {
        editingCameraKey_ = -1;
        cameraControls_ = false;
    }
}

void GameplayMenu::drawPausePanel() {
    const auto canvas = g_System.canvasSize();
    const int x = canvas.x / 2 - 132;
    const int y = canvas.y / 2 - 100;
    g_System.drawFillRect({x, y}, 264, cameraControls_ ? 194 : 124, kDesignerBackground);
    drawDesignerText(x + 14, y + 10, cameraControls_ ? "Camera bindings" : "Mission paused", kDesignerAccent);
    if (!cameraControls_) {
        drawDesignerButton(x + 14, y + 54, 236, "Camera controls");
        drawDesignerButton(x + 14, y + 88, 236, "Resume");
        return;
    }
    constexpr const char *directions[] = {"Left", "Right", "Up", "Down"};
    for (int i = 0; i < 4; ++i) {
        const int rowY = y + 37 + i * 28;
        drawDesignerText(x + 14, rowY + 3, directions[i], kDesignerText);
        drawDesignerButton(x + 86, rowY, 164, editingCameraKey_ == i ?
            "Press a key" : cameraKeyName(cameraKeys_[i]), editingCameraKey_ == i);
    }
    drawDesignerButton(x + 14, y + 157, 236, "Back");
}

void GameplayMenu::drawWeaponSelectors() {
    fs_knl::PedInstance *p = NULL;

    p = selection_.leader();

    if (p) {
        bool draw_pw = true;
        for (uint8_t j = 0; j < 2; j++) {
            for (uint8_t i = 0; i < 4; i++) {
                fs_knl::WeaponInstance *wi = NULL;
                int s = 1601;
                // NOTE: weapon selectors can be drawn by drawFrame instead
                // of using current draw(), animations are folowing:
                // 285,286 empty selector :: 287 persuadatron 289
                // 291 pistol 293 :: 295 gauss gun 297 :: 299 shotgun 301
                // 303 uzi 305 :: 307 minigun 309 :: 311 laser gun 313
                // 315 flamer 317 :: 319 long range 321 :: 323 scanner 325
                // 327 medikit 329 :: 331 time bomb 333 :: 343 access card 345
                // 351 energy shield 353

                if (i + j * 4u < p->numWeapons()) {
                    wi = p->weapon(i + j * 4u);
                    s = wi->getClass()->selector();
                    if (p->selectedWeapon() && p->selectedWeapon() == wi)
                        s += 40;
                } else if (draw_pw) {
                    if (target_ && target_->nature() == fs_knl::MapObject::kNatureWeapon
                        && target_->isDrawable())
                    {
                        // player is pointing a weapon on the ground and there's space
                        // in the inventory to display its icon
                        wi = (fs_knl::WeaponInstance *)target_;
                        draw_pw = false;
                        s = wi->getClass()->selector() + 40;
                    }
                }

                const Point2D slot{32 * i, 2 + 46 + 44 + 10 + 46 + 44 + 15 + j * 32};
                if (wi && wi->isInstanceOf(fs_knl::Weapon::ReconDrone)) {
                    const auto found = drones_.find(wi);
                    const int charge = wi->droneCharge();
                    const bool airborne = found != drones_.end() && found->second.state != DroneFlight::State::Stowed;
                    const fs_eng::FSColor status = airborne ? fs_eng::FSColor{244, 197, 82, 255} :
                        fs_eng::FSColor{82, 224, 209, 255};
                    g_SpriteMgr.drawSprite(1601, slot);
                    g_System.drawLine(slot.add(7, 10), slot.add(24, 10), status);
                    g_System.drawLine(slot.add(7, 15), slot.add(24, 15), status);
                    g_System.drawFillRect(slot.add(12, 9), 7, 8, status);
                    g_System.drawFillRect(slot.add(3, 23),
                        25 * charge / fs_knl::WeaponInstance::kDroneFullCharge, 4, status);
                    if (pilotedDrone_ == wi) g_System.drawRect(slot.add(1, 1), 29, 29, status);
                    continue;
                }
                g_SpriteMgr.drawSprite(s, slot);

                // draw ammo bars
                if (wi) {
                    int n;

                    if (!wi->usesAmmo())
                        continue;
                    if (wi->ammoCapacity() == 0)
                        n = 25;
                    else
                        n = 25 * wi->ammoRemaining() / wi->ammoCapacity();

                    g_System.drawFillRect({32 * i + 3, 46 + 44 + 10 + 46 + 44 + 15 + j * 32 + 23 + 2},
                        n, 5, menu_manager_->kMenuColorWhiteBlue);
                }
            }
        }
    } else {
        for (int j = 0; j < 2; j++)
            for (int i = 0; i < 4; i++) {
                int s = 1601;

                g_SpriteMgr.drawSprite(s, {32 * i, 2 + 46 + 44 + 10 + 46 + 44 + 15 + j * 32});
            }

    }
}

/*!
 * Select the given agent.
 * \param agentNo Agent id
 * \param addToGroup If true, agent is added to the current selection.
 * If not, the selection is emptied and filled with the new agent.
 */
void GameplayMenu::selectAgent(size_t agentNo, bool addToGroup) {
    // TODO: when agent deselected and he was shooting, he should stop
    if (selection_.selectAgent(agentNo, addToGroup)) {
        lastRecalledGroup_ = squadGroups_.size();
        pendingDroneClick_ = nullptr;
        releaseDroneControl(false);
        updateSelectAll();
        centerMinimapOnLeader();
        highlightLeaderMarker();
        g_SoundMgr.play(fs_eng::SPEECH_SELECTED);
    }
}

void GameplayMenu::handleSquadGroup(size_t index, bool assign) {
    auto &group = squadGroups_[index];
    const auto now = std::chrono::steady_clock::now();
    const std::string label = "GROUP " + std::to_string(index + 1);
    squadGroupNoticeUntil_ = now + std::chrono::seconds(2);
    if (assign) {
        lastRecalledGroup_ = squadGroups_.size();
        if (selection_.selectedMask() == 0) {
            squadGroupNotice_ = "SELECT AGENTS FIRST";
            return;
        }
        group = {selection_.selectedMask(), selection_.getLeaderSlot()};
        squadGroupNotice_ = label + " SAVED";
        g_SoundMgr.play(fs_eng::SPEECH_SELECTED);
        return;
    }

    if (!selection_.selectGroup(group.mask, group.leader)) {
        lastRecalledGroup_ = squadGroups_.size();
        squadGroupNotice_ = group.mask ? label + " HAS NO SURVIVORS" : label + " EMPTY";
        return;
    }

    pendingDroneClick_ = nullptr;
    releaseDroneControl(false);
    updateSelectAll();
    centerMinimapOnLeader();
    highlightLeaderMarker();
    g_SoundMgr.play(fs_eng::SPEECH_SELECTED);
    squadGroupNotice_ = label + " SELECTED";

    if (lastRecalledGroup_ == index && now - lastGroupRecall_ <= std::chrono::milliseconds(400)) {
        fs_knl::WorldPoint center;
        int count = 0;
        for (auto *agent : selection_) {
            const fs_knl::WorldPoint position(agent->position());
            center.x += position.x;
            center.y += position.y;
            center.z += position.z;
            ++count;
        }
        center.x /= count;
        center.y /= count;
        center.z /= count;
        fs_knl::TilePoint tile;
        center.convertToTilePoint(&tile);
        centerMissionCamera(tile, center.z * (fs_eng::Tile::kTileHeight / 3) / 128);
        lastRecalledGroup_ = squadGroups_.size();
    } else {
        lastRecalledGroup_ = index;
        lastGroupRecall_ = now;
    }
}

namespace {
constexpr int kGroupBadgeWidth = 10;
constexpr int kGroupBadgeHeight = 11;

Point2D groupBadgePosition(size_t slot, size_t group) {
    return {static_cast<int>(slot % 2) * 64 + 5 + static_cast<int>(group) * (kGroupBadgeWidth + 1),
            static_cast<int>(slot / 2) * 100 + 5};
}
}

bool GameplayMenu::clickSquadGroupBadge(Point2D point) {
    for (size_t slot = 0; slot < fs_knl::Squad::kMaxSlot; ++slot) {
        auto *agent = mission_->getSquad()->member(slot);
        if (!agent || !agent->isAlive()) continue;
        for (size_t group = 0; group < squadGroups_.size(); ++group) {
            if (!(squadGroups_[group].mask & (size_t{1} << slot))) continue;
            const auto pos = groupBadgePosition(slot, group);
            if (point.x >= pos.x && point.x < pos.x + kGroupBadgeWidth &&
                point.y >= pos.y && point.y < pos.y + kGroupBadgeHeight) {
                handleSquadGroup(group, false);
                return true;
            }
        }
    }
    return false;
}

void GameplayMenu::drawSquadGroups() {
    constexpr fs_eng::FSColor background{17, 26, 32, 255};
    constexpr fs_eng::FSColor text{146, 255, 116, 255};
    constexpr const char *numbers[] = {"1", "2", "3", "4"};
    for (size_t slot = 0; slot < fs_knl::Squad::kMaxSlot; ++slot) {
        auto *agent = mission_->getSquad()->member(slot);
        if (!agent || !agent->isAlive()) continue;
        for (size_t group = 0; group < squadGroups_.size(); ++group) {
            if (!(squadGroups_[group].mask & (size_t{1} << slot))) continue;
            const auto pos = groupBadgePosition(slot, group);
            g_System.drawFillRect(pos, kGroupBadgeWidth, kGroupBadgeHeight, background);
            gameFont()->drawText(pos.x + 2, pos.y + 2, numbers[group], text);
        }
    }
    if (!squadGroupNotice_.empty() && std::chrono::steady_clock::now() < squadGroupNoticeUntil_) {
        g_System.drawFillRect({135, 31}, 202, 16, background);
        gameFont()->drawText(139, 35, squadGroupNotice_, text);
    }
}

/*!
 * Selects all agents.
 * \param invert If true, selects only the agents that were not already
 * selected.
 */
void GameplayMenu::selectAllAgents() {
    lastRecalledGroup_ = squadGroups_.size();
    pendingDroneClick_ = nullptr;
    releaseDroneControl(false);
    bool prv_state = isButtonSelectAllPressed_;
    isButtonSelectAllPressed_ = !isButtonSelectAllPressed_;
    selection_.selectAllAgents(isButtonSelectAllPressed_);
    updateSelectAll();
    centerMinimapOnLeader();
    if (isButtonSelectAllPressed_ != prv_state) {
        g_SoundMgr.play(fs_eng::SPEECH_SELECTED);
    }
}

/*!
 * Make the current leader marker blinks.
 * All other agents not.
 */
void GameplayMenu::highlightLeaderMarker()
{
    for (size_t i = fs_knl::Squad::kSlot1; i < fs_knl::Squad::kMaxSlot; i++) {
        // draw animation only for leader
        //mission_->sfxObjects(4 + i)->setDrawAllFrames(selection_.getLeaderSlot() == i);
        //mission_->sfxObjects(4 + i)->playMainAnimation();
        if (selection_.getLeaderSlot() == i) {
            mission_->sfxObjects(4 + i)->playMainAnimation();
        } else {
            mission_->sfxObjects(4 + i)->resetAnimation();
        }
    }
}

/**
 * Updating position for visual markers for all agents.
 * \return void
 *
 */
void GameplayMenu::updateMarkersPosition() {
    for (size_t i = 0; i < fs_knl::Squad::kMaxSlot; i++) {
        if (mission_->sfxObjects(i + 4)->isDrawable()) {
            fs_knl::PedInstance *pAgent = mission_->getSquad()->member(i);
            if (pAgent != NULL && pAgent->isAlive()) {
                fs_knl::TilePoint agentPos = pAgent->position();
                agentPos.ox -= 16;
                agentPos.oz += 256;

                mission_->sfxObjects(i + 4)->setPosition(agentPos);
            }
        }
    }
}

/*!
 * This method checks among the squad to see if an agent died and deselects him.
 */
void GameplayMenu::updateSelectionForDeadAgent(fs_knl::PedInstance *pPed) {
    // Deselects dead agent
    selection_.deselectAgent(pPed);
    // hide dead agent's marker
    mission_->sfxObjects(pPed->id() + 4)->setDrawable(false);

    // if selection is empty after agent's death
    // selects the first selectable agent
    if (selection_.size() == 0) {
        for (size_t i = fs_knl::Squad::kSlot1; i < fs_knl::Squad::kMaxSlot; i++) {
            if (selection_.selectAgent(i, false)) {
                // Agent has been selected -> quit
                break;
            }
        }
    }

    // anyway updates markers
    highlightLeaderMarker();
    updateSelectAll();
    centerMinimapOnLeader();
}

/*!
 * Updates the minimap.
 */
void GameplayMenu::centerMinimapOnLeader() {
    // Centers the minimap on the selection leader
    mm_renderer_.centerOn(selection_.size() > 0 ? selection_.leader() : nullptr);
}

/*!
 * Update the select all button's state
 */
void GameplayMenu::updateSelectAll() {
    uint8_t nbAgentAlive = 0;
    // count the number of remaining agents
    for (size_t indx = 0; indx < fs_knl::Squad::kMaxSlot; indx++) {
        fs_knl::PedInstance *pAgent = mission_->getSquad()->member(indx);
        if (pAgent && pAgent->isAlive()) {
            nbAgentAlive++;
        }
    }

    // if number of agents alive is the same as number of selected agents
    // then button is pressed.
    isButtonSelectAllPressed_ = ((nbAgentAlive == selection_.size()
        && nbAgentAlive != 0) || nbAgentAlive == 1);
}

/*!
 *
 */
fs_knl::TilePoint GameplayMenu::DroneFlight::tilePosition() const {
    fs_knl::WorldPoint world;
    world.x = static_cast<int>(position[0]);
    world.y = static_cast<int>(position[1]);
    world.z = static_cast<int>(position[2]);
    fs_knl::TilePoint tile;
    world.convertToTilePoint(&tile);
    return tile;
}

int GameplayMenu::DroneFlight::altitudePixels() const {
    return static_cast<int>(position[2] * (fs_eng::Tile::kTileHeight / 3) / 128.0);
}

void GameplayMenu::clickDroneSlot(fs_knl::PedInstance *carrier, fs_knl::WeaponInstance *item) {
    if (!mission_->isRunning()) return;
    auto &drone = drones_[item];
    drone.carrier = carrier;
    const auto now = std::chrono::steady_clock::now();
    if (pendingDroneClick_ == item && now <= droneClickDeadline_) {
        pendingDroneClick_ = nullptr;
        toggleDroneFlight(drone);
        return;
    }
    if (pendingDroneClick_) toggleDroneControl(pendingDroneClick_);
    pendingDroneClick_ = item;
    droneClickDeadline_ = now + std::chrono::milliseconds(300);
}

void GameplayMenu::toggleDroneFlight(DroneFlight &drone) {
    using State = DroneFlight::State;
    if (drone.state == State::Stowed) {
        const fs_knl::WorldPoint carrier(drone.carrier->position());
        drone.position = {double(carrier.x), double(carrier.y), double(carrier.z)};
        drone.destination = drone.position;
        drone.destination[2] = (std::max)(carrier.z + 128, mission_->get_map()->maxZ() * 128);
        drone.state = State::Airborne;
        droneStatus_ = "Drone deployed. Click its slot to pilot.";
    } else if (drone.state == State::Airborne) {
        const auto pilot = drones_.find(pilotedDrone_);
        if (pilot != drones_.end() && &pilot->second == &drone) releaseDroneControl(true);
        drone.state = State::Returning;
        droneStatus_ = "Drone returning.";
    } else {
        return;
    }
    droneStatusMs_ = 3000;
}

void GameplayMenu::toggleDroneControl(fs_knl::WeaponInstance *item) {
    if (!mission_->isRunning()) return;
    const auto found = drones_.find(item);
    if (found == drones_.end() || found->second.state != DroneFlight::State::Airborne ||
        found->second.carrier != selection_.leader() || !found->second.carrier->isAlive()) return;
    if (pilotedDrone_ == item) {
        releaseDroneControl(true);
    } else {
        releaseDroneControl(false);
        stopShootingEvent();
        pilotedDrone_ = item;
        mm_renderer_.setDroneCenter(found->second.tilePosition());
        centerMissionCamera(found->second.tilePosition(), found->second.altitudePixels());
    }
}

void GameplayMenu::releaseDroneControl(bool centerOnCarrier) {
    const auto found = drones_.find(pilotedDrone_);
    if (pilotedDrone_) mm_renderer_.setDroneCenter(std::nullopt);
    pilotedDrone_ = nullptr;
    if (found == drones_.end()) return;
    auto &drone = found->second;
    drone.destination[0] = drone.position[0];
    drone.destination[1] = drone.position[1];
    if (centerOnCarrier && drone.carrier->isAlive()) {
        centerMissionCamera(drone.carrier->position());
        centerMinimapOnLeader();
    }
}

void GameplayMenu::setDroneDestination(const fs_knl::TilePoint &tile) {
    auto &drone = drones_.at(pilotedDrone_);
    auto *map = mission_->get_map();
    const fs_knl::WorldPoint target(tile);
    drone.destination[0] = std::clamp(target.x, 0, map->maxX() * 256 - 1);
    drone.destination[1] = std::clamp(target.y, 0, map->maxY() * 256 - 1);
}

void GameplayMenu::updateDrones(uint32_t elapsed) {
    using State = DroneFlight::State;
    droneStatusMs_ = elapsed < droneStatusMs_ ? droneStatusMs_ - elapsed : 0;
    if (!mission_->isRunning()) {
        pendingDroneClick_ = nullptr;
        releaseDroneControl(false);
        return;
    }

    // Three units per millisecond in flight and four while stowed give a 3:4
    // recharge time without rounding away charge at high frame rates.
    const int ms = static_cast<int>((std::min)(elapsed, 120000u));
    constexpr int fullCharge = fs_knl::WeaponInstance::kDroneFullCharge;
    auto *squad = mission_->getSquad();
    for (auto member = squad->alive_begin(); member != squad->alive_end(); ++member) {
        auto *agent = *member;
        for (size_t slot = 0; slot < agent->numWeapons(); ++slot) {
            auto *item = agent->weapon(slot);
            const int charge = item->droneCharge();
            if (charge == fullCharge) continue;
            const auto flight = drones_.find(item);
            if (flight == drones_.end() || flight->second.state == State::Stowed) {
                item->setDroneCharge((std::min)(fullCharge, charge + ms * 4));
            }
        }
    }
    for (auto it = drones_.begin(); it != drones_.end();) {
        auto *item = it->first;
        auto &drone = it->second;
        auto *carrier = drone.carrier;
        bool carried = false;
        for (size_t slot = 0; slot < carrier->numWeapons(); ++slot) {
            if (carrier->weapon(slot) == item) {
                carried = true;
                break;
            }
        }
        if (!carrier->isAlive() || !carried) {
            if (pendingDroneClick_ == item) pendingDroneClick_ = nullptr;
            if (pilotedDrone_ == item) releaseDroneControl(false);
            it = drones_.erase(it);
            continue;
        }
        if (drone.state == State::Stowed) {
            ++it;
            continue;
        }

        if (drone.state == State::Returning) {
            const fs_knl::WorldPoint home(carrier->position());
            drone.destination = {double(home.x), double(home.y), double(home.z + 128)};
        }
        const double dx = drone.destination[0] - drone.position[0];
        const double dy = drone.destination[1] - drone.position[1];
        const double dz = drone.destination[2] - drone.position[2];
        const double distance = (dx == 0 && dy == 0 && dz == 0) ? 0.0 : std::hypot(dx, dy, dz);
        const double speed = drone.state == State::Returning ? 1.536 : 1.024;
        const int charge = item->droneCharge();
        const double flightMs = (std::min)(double(ms), charge / 3.0);
        const double step = speed * flightMs;
        if (drone.state == State::Returning && distance <= step) {
            const int dockingMs = (std::min)(ms, static_cast<int>(std::ceil(distance / speed)));
            item->setDroneCharge(std::clamp(charge - dockingMs * 3 + (ms - dockingMs) * 4, 0, fullCharge));
            drone.state = State::Stowed;
            droneStatus_ = "Drone stowed and recharging.";
            droneStatusMs_ = 3000;
            it = drones_.erase(it);
            continue;
        } else {
            item->setDroneCharge((std::max)(0, charge - ms * 3));
            if (item->droneCharge() == 0) {
                if (pendingDroneClick_ == item) pendingDroneClick_ = nullptr;
                if (pilotedDrone_ == item) releaseDroneControl(true);
                carrier->removeWeapon(item);
                delete item;
                it = drones_.erase(it);
                droneStatus_ = "Drone lost. Battery depleted.";
                droneStatusMs_ = 4000;
                continue;
            }
            if (distance > 0) {
                const double fraction = (std::min)(1.0, step / distance);
                drone.position[0] += dx * fraction;
                drone.position[1] += dy * fraction;
                drone.position[2] += dz * fraction;
                if (pilotedDrone_ == item) {
                    const auto tile = drone.tilePosition();
                    mm_renderer_.setDroneCenter(tile);
                    centerMissionCamera(tile, drone.altitudePixels());
                }
            }
        }
        ++it;
    }

    if (pendingDroneClick_ && std::chrono::steady_clock::now() >= droneClickDeadline_) {
        toggleDroneControl(pendingDroneClick_);
        pendingDroneClick_ = nullptr;
    }
}

void GameplayMenu::drawDrones() {
    constexpr fs_eng::FSColor teal{82, 224, 209, 255};
    for (const auto &[item, drone] : drones_) {
        if (drone.state == DroneFlight::State::Stowed) continue;
        Point2D screen;
        mission_->get_map()->tileToScreenPoint(drone.tilePosition(), &screen);
        screen = screen.add(129 - displayOriginPt_.x, -displayOriginPt_.y - drone.altitudePixels());
        g_System.drawLine(screen.add(-9, -2), screen.add(9, -2), teal);
        g_System.drawLine(screen.add(-9, 2), screen.add(9, 2), teal);
        g_System.drawFillRect(screen.add(-3, -3), 7, 7, teal);
        if (pilotedDrone_ == item) g_System.drawRect(screen.add(-12, -8), 25, 17, teal);
    }
    if (const auto active = drones_.find(pilotedDrone_); active != drones_.end()) {
        gameFont()->drawText(139, 12, "DRONE " +
            std::to_string((active->first->droneCharge() * 100 + fs_knl::WeaponInstance::kDroneFullCharge - 1) /
                fs_knl::WeaponInstance::kDroneFullCharge) + "%  CLICK TO FLY", teal);
    } else if (droneStatusMs_ > 0) {
        gameFont()->drawText(139, 12, droneStatus_, teal);
    }
}

void GameplayMenu::handleWeaponSelection(uint8_t selectorIndex, bool ctrl) {
    fs_knl::PedInstance *pLeader = selection_.leader();

    if (pLeader && selectorIndex < pLeader->numWeapons()) {
        fs_knl::WeaponInstance *wi = pLeader->weapon(selectorIndex);
        if (wi->isInstanceOf(fs_knl::Weapon::ReconDrone)) {
            pendingDroneClick_ = nullptr;
            toggleDroneControl(wi);
            return;
        }
        pendingDroneClick_ = nullptr;
        releaseDroneControl(true);
        if (pLeader->selectedWeapon() == wi) {
            // Player clicked on an already selected weapon -> deselect
            selection_.deselectWeaponOfSameCategory(wi->getClass());
        } else {
            selection_.selectWeaponFromLeader(selectorIndex, ctrl);
        }
    }
    g_SoundMgr.play(fs_eng::SPEECH_SELECTED);
}

/**
 * Method to intercept game events.
 */
void GameplayMenu::onPoliceWarningEmittedEvent([[maybe_unused]] fs_knl::PoliceWarningEmittedEvent *pEvt) {
    if (canPlayPoliceWarnSound_) {
        // warn
        g_SoundMgr.play(fs_eng::PUTDOWN_WEAPON);
        canPlayPoliceWarnSound_ = false;
    }
}

void GameplayMenu::onAgentDiedEvent(fs_knl::AgentDiedEvent *pEvt) {
    LOG(Log::k_FLG_GAME, "GameplayMenu", "onAgentDiedEvent", ("AgentDiedEvent received"))
    // checking agents, if all are dead -> mission failed
    if (mission_->getSquad()->isAllDead()) {
        mission_->endWithStatus(fs_knl::Mission::kMissionStatusFailed);
    }

    // Anyway update selection
    updateSelectionForDeadAgent(pEvt->pPed);
}

void GameplayMenu::onShootingWeaponSelectedEvent(fs_knl::ShootingWeaponSelectedEvent *pEvt) {
    if (pEvt->isSelected) {
        LOG(Log::k_FLG_GAME, "GameplayMenu", "onShootingWeaponSelectedEvent", ("shooting weapon was selected"))
        fs_knl::PedInstance *pPedSource = pEvt->pPed;
        mission_->addArmedPed(pPedSource);
        for (size_t i = 0; i < mission_->numPeds(); i++) {
            fs_knl::PedInstance *pPed = mission_->ped(i);
            if (pPed != pPedSource) {
                pPed->behaviour().handleBehaviourEvent(fs_knl::Behaviour::kBehvEvtWeaponOut, pPedSource);
            }
        }
    } else {
        LOG(Log::k_FLG_GAME, "GameplayMenu", "onShootingWeaponSelectedEvent", ("shooting weapon was deselected"))
        fs_knl::PedInstance *pPedSource = pEvt->pPed;
        mission_->removeArmedPed(pPedSource);
        for (size_t i = 0; i < mission_->numPeds(); i++) {
            fs_knl::PedInstance *pPed = mission_->ped(i);
            if (pPed != pPedSource) {
                pPed->behaviour().handleBehaviourEvent(fs_knl::Behaviour::kBehvEvtWeaponCleared, pPedSource);
            }
        }
    }
}

/*!
 * Call when receiving the event that tells the mission has ended.
 * @param pEvt MissionEndedEvent
 */
void GameplayMenu::onMissionEndedEvent(fs_knl::MissionEndedEvent *pEvt) {
    if (pEvt->status == fs_knl::Mission::kMissionStatusCompleted) {
        LOG(Log::k_FLG_GAME, "Mission", "endWithStatus()", ("Mission succeeded"));
        g_SoundMgr.play(fs_eng::SPEECH_MISSION_COMPLETED);
        g_MusicMgr.playSong(fs_eng::MusicManager::kMusicSongMissionCompleted);
    } else if (pEvt->status == fs_knl::Mission::kMissionStatusFailed) {
        LOG(Log::k_FLG_GAME, "Mission", "endWithStatus()", ("Mission failed"));
        g_SoundMgr.play(fs_eng::SPEECH_MISSION_FAILED);
        g_MusicMgr.playSong(fs_eng::MusicManager::kMusicSongMissionFailed);
    }
}
