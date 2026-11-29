/*
 *  FreeSynd - a remake of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2012, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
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

#include "menus/minimaprenderer.h"

#include "fs-utils/log/log.h"
#include "core/gamecontroller.h"
#include "fs-engine/system/system.h"
#include "fs-engine/events/event.h"
#include "fs-engine/sound/soundmanager.h"
#include "fs-kernel/model/missionbriefing.h"
#include "fs-kernel/model/vehicle.h"
#include "fs-kernel/model/ped.h"

const int MinimapRenderer::kMiniMapSizePx = 128;
const int GamePlayMinimapRenderer::kEvacuationRadius = 15;
const int GamePlayMinimapRenderer::kMinimapTextureSize = 512;
const int GamePlayMinimapRenderer::kCircleTextureWidth = 32;
const int GamePlayMinimapRenderer::kCircleTextureHeight = 16;
const int GamePlayMinimapRenderer::kCircleSpriteSize = 7;

void MinimapRenderer::setZoom(EZoom zoom) {
    zoom_ = zoom;
    pixpertile_ = 10 - zoom_;
    updateRenderingInfos();
}

BriefMinimapRenderer::BriefMinimapRenderer(const Point2D &screenPos) : MinimapRenderer(screenPos), timerMiniMapBlink_(500, false) {
    scroll_step_ = 0;
}

/*!
 * Init the renderer with a new mission, zoom level and draw_enemies params.
 */
void BriefMinimapRenderer::init(fs_knl::MissionBriefing *p_briefing, EZoom zoom, bool draw_enemies) {
    pBriefing_ = p_briefing;
    setZoom(zoom);
    drawEnemies_ = draw_enemies;
    timerMiniMapBlink_.reset();
    world_.reset();
    const int width = p_briefing->minimap()->max_x();
    const int height = p_briefing->minimap()->max_y();
    pixels_.resize(width * height);
    texture_ = g_System.createTexture();
    if (!texture_->createStreamingTexture(width, height)) texture_.reset();
    textureDirty_ = true;

    // Initialize minimap origin by looking for the position
    // of the first found agent on the map
    initMinimapLocation();
}

/*!
 * Centers the minimap on the starting position of agents
 */
void BriefMinimapRenderer::initMinimapLocation() {
    bool found = false;
    int maxx = pBriefing_->minimap()->max_x();
    int maxy = pBriefing_->minimap()->max_y();

    for (int x = 0; x < maxx && (!found); x++) {
        for (int y = 0; y < maxy && (!found); y++) {
            if (pBriefing_->getMinimapOverlay(x, y) == fs_knl::MiniMap::kOverlayOurAgent) {
                // We found a tile with an agent on it
                // stop searching and memorize position
                world_.tx = x;
                world_.ty = y;
                found = true;
            }
        }
    }

    int halftiles = mm_maxtile_ / 2;
    world_.tx = (world_.tx < halftiles) ? 0 : (world_.tx - halftiles + 1);
    world_.ty = (world_.ty < halftiles) ? 0 : (world_.ty - halftiles + 1);

    clipMinimapToRightAndDown();
}

/*!
 *
 */
void BriefMinimapRenderer::clipMinimapToRightAndDown() {
    world_.tx = std::clamp(world_.tx, 0, (std::max)(0, pBriefing_->minimap()->max_x() - mm_maxtile_));
    world_.ty = std::clamp(world_.ty, 0, (std::max)(0, pBriefing_->minimap()->max_y() - mm_maxtile_));
}

void BriefMinimapRenderer::updateRenderingInfos() {
    scroll_step_ = 30 / pixpertile_;
    mm_maxtile_ = viewSize_ / pixpertile_;
}

void BriefMinimapRenderer::zoomOut() {
    if (zoom_ == ZOOM_OVERVIEW) return;
    const int previous = mm_maxtile_;
    setZoom(zoom_ == ZOOM_WIDE ? ZOOM_OVERVIEW : static_cast<EZoom>(zoom_ + 2));
    recenterView(previous);
}

void BriefMinimapRenderer::zoomIn() {
    if (zoom_ == ZOOM_X4) return;
    const int previous = mm_maxtile_;
    setZoom(zoom_ == ZOOM_OVERVIEW ? ZOOM_WIDE : static_cast<EZoom>(zoom_ - 2));
    recenterView(previous);
}

void BriefMinimapRenderer::setView(Point2D position, int size) {
    const int previous = mm_maxtile_;
    topLeftCornerPos_ = position;
    viewSize_ = size;
    updateRenderingInfos();
    recenterView(previous);
}

void BriefMinimapRenderer::recenterView(int previousTileCount) {
    const int width = pBriefing_->minimap()->max_x();
    const int height = pBriefing_->minimap()->max_y();
    world_.tx += ((std::min)(previousTileCount, width) - (std::min)(mm_maxtile_, width)) / 2;
    world_.ty += ((std::min)(previousTileCount, height) - (std::min)(mm_maxtile_, height)) / 2;
    clipMinimapToRightAndDown();
}

/*!
 * Update the timer.
 * @param elapsed 
 * @return True if the timer has reached its limit
 */
bool BriefMinimapRenderer::handleTick(uint32_t elapsed) {
    const bool changed = timerMiniMapBlink_.update(elapsed);
    textureDirty_ |= changed;
    return changed;
}

/*!
 * Scrolls right using current scroll step. If scroll is too far,
 * clips scrolling to the map's right border.
 */
void BriefMinimapRenderer::scrollRight() {
    world_.tx += scroll_step_;
    clipMinimapToRightAndDown();
}

/*!
 * Scrolls left using current scroll step. If scroll is too far,
 * clips scrolling to the map's left border.
 */
void BriefMinimapRenderer::scrollLeft() {
    // if scroll_step is bigger than world_.tx
    // then world_.tx -= scroll_step_ would be negative
    // but world_.tx is usigned so it would be an error
    if (world_.tx < scroll_step_) {
        world_.tx = 0;
    } else {
        // we know that world_.tx >= scroll_step_
        world_.tx -= scroll_step_;
    }
}

/*!
 * Scrolls up using current scroll step. If scroll is too far,
 * clips scrolling to the map's top border.
 */
void BriefMinimapRenderer::scrollUp() {
    if (world_.ty < scroll_step_) {
        world_.ty = 0;
    } else {
        // we know that world_.ty >= scroll_step_
        world_.ty -= scroll_step_;
    }
}

/*!
 * Scrolls down using current scroll step. If scroll is too far,
 * clips scrolling to the map's bottom border.
 */
void BriefMinimapRenderer::scrollDown() {
    world_.ty += scroll_step_;
    clipMinimapToRightAndDown();
}

/*!
 * Renders the minimap.
 * \param palette the palette for colors
 */
void BriefMinimapRenderer::render(const fs_eng::Palette & palette) {
    auto *map = pBriefing_->minimap();
    const int width = map->max_x();
    const int height = map->max_y();
    g_System.drawFillRect(topLeftCornerPos_, viewSize_, viewSize_, {16, 24, 27, 255});
    if (!texture_) return;
    if (textureDirty_) {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const auto overlay = pBriefing_->getMinimapOverlay(x, y);
                int color = map->getColourAt(x, y);
                if (overlay == fs_knl::MiniMap::kOverlayOurAgent) {
                    color = timerMiniMapBlink_.state() ? fs_eng::kMenuPaletteColorOrange :
                        fs_eng::kMenuPaletteColorWhiteBlue;
                } else if (overlay == fs_knl::MiniMap::kOverlayEnemyAgent && drawEnemies_) {
                    color = timerMiniMapBlink_.state() ? fs_eng::kMenuPaletteColorOrange :
                        fs_eng::kMenuPaletteColorBrown;
                }
                pixels_[y * width + x] = static_cast<uint8_t>(color);
            }
        }
        if (!texture_->updateStreamingTexture(pixels_.data(), palette)) return;
        textureDirty_ = false;
    }
    const int tilesX = (std::min)(width, mm_maxtile_);
    const int tilesY = (std::min)(height, mm_maxtile_);
    const int drawWidth = tilesX * pixpertile_;
    const int drawHeight = tilesY * pixpertile_;
    texture_->renderRegion({world_.tx, world_.ty},
        topLeftCornerPos_.add((viewSize_ - drawWidth) / 2, (viewSize_ - drawHeight) / 2),
        tilesX, tilesY, drawWidth, drawHeight);
}

/*!
 * Default constructor.
 */
GamePlayMinimapRenderer::GamePlayMinimapRenderer(const Point2D &screenPos) : MinimapRenderer(screenPos),
    mm_timer_weap(300, false), mm_timer_ped(260, false),
    mm_timer_signal(250), minimapTexture_(g_System.createTexture()),
    circleTexture_(g_System.createTexture()) {
    p_mission_ = NULL;
    handleClearSignal();


}

/*!
 * Sets a new mission for rendering the minimap.
 * \param pMission A mission.
 * \param b_scannerEnabled True if scanner is enabled -> changes zoom level.
 */
void GamePlayMinimapRenderer::init(fs_knl::Mission *pMission, bool b_scannerEnabled, const fs_eng::Palette & palette) {
    missionListeners_[0] = EventManager::listen<fs_knl::ObjectiveEndedEvent>(this, &GamePlayMinimapRenderer::onObjectiveEndedEvent);
    missionListeners_[1] = EventManager::listen<fs_knl::MissionEndedEvent>(this, &GamePlayMinimapRenderer::onMissionEndedEvent);
    missionListeners_[2] = EventManager::listen<fs_knl::EvacuateObjectiveStartedEvent>(this, &GamePlayMinimapRenderer::onEvacuateObjectiveStartedEvent);
    missionListeners_[3] = EventManager::listen<fs_knl::TargetObjectiveStartedEvent>(this, &GamePlayMinimapRenderer::onTargetObjectiveStartedEvent);
    p_mission_ = pMission;
    p_minimap_ = pMission->getMiniMap();
    overview_ = true;
    setScannerEnabled(b_scannerEnabled);
    initMinimapTexture(palette);
    initCircleTexture(palette);
    world_.reset();
    crossPos_ = topLeftCornerPos_.add(kMiniMapSizePx / 2, kMiniMapSizePx / 2);
    mm_timer_weap.reset();
    mm_timer_signal.reset();
    handleClearSignal();
}

void GamePlayMinimapRenderer::detach() {
    for (const auto &listener : missionListeners_) EventManager::remove_listener(listener);
    p_mission_ = nullptr;
    p_minimap_ = nullptr;
    droneCenter_.reset();
}

void GamePlayMinimapRenderer::updateRenderingInfos() {
    // mm_maxtile_ can be 17 or 33
    mm_maxtile_ = kMiniMapSizePx / pixpertile_;
}

/*!
 * Setting the scanner on or off will play on the zooming level.
 * \param b_enabled True will set a zoom of X1, else X3.
 */
void GamePlayMinimapRenderer::setScannerEnabled(bool b_enabled) {
    setZoom(b_enabled ? ZOOM_X1 : ZOOM_X3);
}

/*!
 * Create a texture with the representation of the minimap where 
 * each tile is a pixel on the texture. The texture should be larger
 * than the map and remaining pixels are transparent.
 * @param palette 
 */
void GamePlayMinimapRenderer::initMinimapTexture(const fs_eng::Palette & palette) {
    overviewTexture_ = g_System.createTexture();
    std::vector<uint8_t> overviewPixels(kMiniMapSizePx * kMiniMapSizePx);
    auto *map = p_mission_->get_map();
    for (int y = 0; y < kMiniMapSizePx; ++y) {
        for (int x = 0; x < kMiniMapSizePx; ++x) {
            const int tx = x * map->maxX() / kMiniMapSizePx;
            const int ty = y * map->maxY() / kMiniMapSizePx;
            uint8_t color = p_minimap_->getColourAt(tx, ty);
            for (int z = map->maxZ() - 1; z >= 0; --z) {
                const auto type = map->getTileAt(tx, ty, z)->type();
                if (type == fs_eng::Tile::kNone || type == fs_eng::Tile::kUnknown) continue;
                if (type == fs_eng::Tile::kGround) color = z > 1 ? 15 : 7;
                else if (type == fs_eng::Tile::kRoof || type == fs_eng::Tile::kWall) color = 15;
                else color = 10;
                break;
            }
            overviewPixels[y * kMiniMapSizePx + x] = color;
        }
    }
    if (overviewTexture_->create8bitsSurfaceFromData(overviewPixels.data(),
        kMiniMapSizePx, kMiniMapSizePx, 255) && overviewTexture_->setPalette(palette)) {
        overviewTexture_->loadTextureFromSurface();
    }

    uint8_t minimapBuffer[kMinimapTextureSize*kMinimapTextureSize];

    memset(minimapBuffer, 255, kMinimapTextureSize*kMinimapTextureSize);

    if (p_minimap_->max_x() > kMinimapTextureSize || p_minimap_->max_y() > kMinimapTextureSize) {
        FSERR(Log::k_FLG_GFX, "GamePlayMinimapRenderer", "initMinimapTexture", ("Map size is bigger than texture size : %d, %d", p_minimap_->max_x(), p_minimap_->max_y()));
    }

    for (int y = 0; y < p_minimap_->max_y(); ++y) {
        // pointer to beginning of row
        int yOffset = y * kMinimapTextureSize;
        for (int x = 0; x < p_minimap_->max_x(); x++) {
            uint8_t tileColor = p_mission_->getMiniMap()->getColourAt(x, y);
            minimapBuffer[x + yOffset] = tileColor;
        }
        
    }

    // Then init texture with the buffer
    bool res = minimapTexture_->create8bitsSurfaceFromData(minimapBuffer, 
                                            kMinimapTextureSize, 
                                            kMinimapTextureSize,
                                            255);
    
    if (res) {
        if (minimapTexture_->setPalette(palette)) {
            minimapTexture_->loadTextureFromSurface();
        }
    }
}

/*!
 * This array is used as a mask to draw circle for peds.
 * Values of the mask are :
 * - 0 : use the color of the buffer
 * - 1 : use border color if buffer color is not the fillColor
 * - 2 : use the fillColor
 */
uint8_t g_ped_circle_mask_[] = {
    0,  0,  1,  1,  1,  0,  0,
    0,  1,  2,  2,  2,  1,  0,
    1,  2,  2,  2,  2,  2,  1,
    1,  2,  2,  2,  2,  2,  1,
    1,  2,  2,  2,  2,  2,  1,
    0,  1,  2,  2,  2,  1,  0,
    0,  0,  1,  1,  1,  0,  0
};

/*!
 * This methode creates a texture to store a spritesheet of the different
 * circles used to represent ped on the minimap.
 * For each type of Ped, there are specific colors for the circle. Plus,
 * as the circle is blinking, we store 2 sprites for each circle: one on the
 * first line and the second just below on a second line.
 * There are 4 types of circles.
 * @param palette The palette of colors
 */
void GamePlayMinimapRenderer::initCircleTexture(const fs_eng::Palette & palette) {
    uint8_t circleBuffer[kCircleTextureWidth*kCircleTextureHeight];
    memset(circleBuffer, 255, kCircleTextureWidth*kCircleTextureHeight);
    // This array contains the colors used for each type of circle
    uint8_t colors[] {
        // First is the circle main color, second and third are use for blinking
        fs_eng::kPaletteGameColorYellow, fs_eng::kPaletteGameColorBlack, fs_eng::kPaletteGameColorLightGreen,     // 0 - our agent or persuaded
        fs_eng::kPaletteGameColorLightRed, fs_eng::kPaletteGameColorBlack, fs_eng::kPaletteGameColorDarkRed,      // 1 - enemy agent
        fs_eng::kPaletteGameColorBlue, fs_eng::kPaletteGameColorBlack, fs_eng::kPaletteGameColorBlueGrey,         // 2 - Police
        fs_eng::kPaletteGameColorLightGrey, fs_eng::kPaletteGameColorWhite, fs_eng::kPaletteGameColorBlack        // 3 - Guard
    };
    const int kNumOfCirclePerRow = 4;

    for (int circle=0; circle < kNumOfCirclePerRow; circle++) {
        // start of the sprite pixels in the destination surface (upper left corner of logo)
        int offsetDest1 = circle * (kCircleSpriteSize +1);
        // start of the sprite for the second version of the circle
        int offsetDest2 = circle * (kCircleSpriteSize + 1) + (kCircleTextureWidth*kCircleSpriteSize) + kCircleTextureWidth;

        // Copy pixels
        for (int j=0; j < kCircleSpriteSize; j++) {
            int lineOffsetDest = j * kCircleTextureWidth;
            for (int i=0; i < kCircleSpriteSize; i++) {
                int srcPixel = i + j * kCircleSpriteSize;

                switch(g_ped_circle_mask_[srcPixel]) {
                case 2:
                    circleBuffer[offsetDest1 + lineOffsetDest + i] = colors[circle*3];
                    circleBuffer[offsetDest2 + lineOffsetDest + i] =colors[circle*3];
                    break;
                case 1:
                    circleBuffer[offsetDest1 + lineOffsetDest + i] =colors[circle*3 + 1];
                    circleBuffer[offsetDest2 + lineOffsetDest + i] =colors[circle*3 + 2];
                    break;
                default:
                    circleBuffer[offsetDest1 + lineOffsetDest + i] = 255;
                    circleBuffer[offsetDest2 + lineOffsetDest + i] = 255;
                    break;
                }
                
            }
        }
    }

    // Then init texture with the buffer
    bool res = circleTexture_->create8bitsSurfaceFromData(circleBuffer, 
                                            kCircleTextureWidth, 
                                            kCircleTextureHeight,
                                            255);
    
    if (res) {
        if (circleTexture_->setPalette(palette)) {
            circleTexture_->loadTextureFromSurface();
        }
    }
}

/*!
 * Update the origin of the minimap based on the center position.
 * If the agent is too close from the border, the minimap
 * does not move anymore.
 */
void GamePlayMinimapRenderer::updateWorldPosition() {
    int halfSize = mm_maxtile_ / 2;
    if (!droneCenter_ && !pCenter_) return;
    const auto tp = droneCenter_ ? *droneCenter_ : pCenter_->position();

    if (tp.tx < halfSize) {
        // we're too close of the top border -> stop moving along X axis
        world_.tx = 0;
        world_.ox = 0;
    } else if ((tp.tx + halfSize) >= p_mission_->mmax_x_) {
        // we're too close of the bottom border -> stop moving along X axis
        world_.tx = (std::max)(0, p_mission_->mmax_x_ - mm_maxtile_);
        world_.ox = 0;
    } else {
        world_.tx = tp.tx - halfSize;
        world_.ox = tp.ox;
    }

    if (tp.ty < halfSize) {
        world_.ty = 0;
        world_.oy = 0;
    } else if ((tp.ty + halfSize) >= p_mission_->mmax_y_) {
        world_.ty = (std::max)(0, p_mission_->mmax_y_ - mm_maxtile_);
        world_.oy = 0;
    } else {
        world_.ty = tp.ty - halfSize;
        world_.oy = tp.oy;
    }
    crossPos_ = mapToScreenPosition(tp);
}

void GamePlayMinimapRenderer::onObjectiveEndedEvent([[maybe_unused]] fs_knl::ObjectiveEndedEvent *pEvt) {
    p_minimap_->clearTarget();
    handleClearSignal();
}

void GamePlayMinimapRenderer::onMissionEndedEvent([[maybe_unused]] fs_knl::MissionEndedEvent *pEvt) {
    p_minimap_->clearTarget();
    handleClearSignal();
}

/*!
 * @brief React to the Evacuate objective being started.
 * On this event, start the signal centered on the evacuation point
 * @param pEvt The event containing the position where to evacuate
 */
void GamePlayMinimapRenderer::onEvacuateObjectiveStartedEvent(fs_knl::EvacuateObjectiveStartedEvent *pEvt) {
    handleClearSignal();
    pEvt->evacuationPoint.convertToTilePoint(&signalSourceLoc_);

    signalType_ = kEvacuation;

    // Check if the evacuation point is already visible
    // in this case, we draw the circle in red
    Point2D signalPos = signalLocToMiniMap();
    if (isEvacuationCircleOnMinimap(signalPos.x, signalPos.y)) {
        signalColor_ = fs_eng::kPaletteGameColorDarkRed;
        signalRadius_ = kEvacuationRadius;
    }
}

void GamePlayMinimapRenderer::handleClearSignal() {
    signalRadius_ = 0;
    signalColor_ = fs_eng::kPaletteGameColorWhite;
    signalType_ = kNone;
    signalSourceLoc_.reset();
}

/*!
 * Defines a signal position on the map.
 */
void GamePlayMinimapRenderer::onTargetObjectiveStartedEvent(fs_knl::TargetObjectiveStartedEvent *pEvt) {
    handleClearSignal();
    // get the target current position
    p_minimap_->setTarget(pEvt->pTarget);
    signalSourceLoc_.initFrom(pEvt->pTarget->position());
    signalType_ = kTarget;
}

bool GamePlayMinimapRenderer::handleTick(uint32_t elapsed) {
    mm_timer_ped.update(elapsed);
    mm_timer_weap.update(elapsed);

    updateWorldPosition();

    if (signalType_ != kNone &&mm_timer_signal.update(elapsed)) {
        // Time hit max -> update radar circle size
        signalRadius_ += 16;
        Point2D signalPos = signalLocToMiniMap();

        if (signalType_ == kEvacuation && isEvacuationCircleOnMinimap(signalPos.x, signalPos.y)) {
            // the evacuation circle is completely on the map, so it's a red circle with fixed size
            signalColor_ = fs_eng::kPaletteGameColorDarkRed;
            signalRadius_ = kEvacuationRadius;
        } else {
            int maxPx = mm_maxtile_ * pixpertile_;
            int signalRadius2 = signalRadius_ * signalRadius_;
            // Distance to the top right corner
            int dist1 = (maxPx - signalPos.x )* (maxPx - signalPos.x ) + (signalPos.y )* (signalPos.y );
            // Distance to the top left corner
            int dist2 = (signalPos.x )* (signalPos.x ) + (signalPos.y )* (signalPos.y );
            // Distance to the bottom left corner
            int dist3 = (signalPos.x )* (signalPos.x ) + (maxPx - signalPos.y )* (maxPx - signalPos.y );
            // Distance to the bottom left corner
            int dist4 = (maxPx - signalPos.x )* (maxPx - signalPos.x ) + (maxPx - signalPos.y )* (maxPx - signalPos.y );
            // All four corners of the minimap must be inside the circle to stop growing
            if (signalRadius2 > dist1 && signalRadius2 > dist2 &&
                signalRadius2 > dist3 && signalRadius2 > dist4) {
                signalRadius_ = 0;
                // Update signal position in case of a moving target
                if (signalType_ == kTarget) {
                    signalSourceLoc_.initFrom(p_minimap_->target()->position());
                }
                g_SoundMgr.play(fs_eng::TRACKING_PONG);
            }
            // reset color to white in case the red circle was displayed
            signalColor_ = fs_eng::kPaletteGameColorWhite;
        }
    }

    return true;
}

Point2D GamePlayMinimapRenderer::mapToScreenPosition(const fs_knl::TilePoint &mapPosition) {
    if (overview_) return overviewPosition(mapPosition);
    return 
        {
             ((mapPosition.tx - world_.tx) * pixpertile_) + ((mapPosition.ox - world_.ox) / (256 / pixpertile_)),
             ((mapPosition.ty - world_.ty) * pixpertile_) + ((mapPosition.oy - world_.oy) / (256 / pixpertile_))};
}

/*!
 * \param mm_x coord on the minimap in pixels
 * \param mm_y coord on the minimap in pixels
 */
bool GamePlayMinimapRenderer::contains(Point2D point) const {
    return point.x >= topLeftCornerPos_.x && point.x < topLeftCornerPos_.x + kMiniMapSizePx &&
        point.y >= topLeftCornerPos_.y && point.y < topLeftCornerPos_.y + kMiniMapSizePx;
}

fs_knl::TilePoint GamePlayMinimapRenderer::minimapToMapPoint(const Point2D &minimapPt) {
    const int x = std::clamp(minimapPt.x, 0, kMiniMapSizePx - 1);
    const int y = std::clamp(minimapPt.y, 0, kMiniMapSizePx - 1);
    const int worldX = overview_ ? x * p_minimap_->max_x() * 256 / kMiniMapSizePx :
        world_.tx * 256 + world_.ox + x * 256 / pixpertile_;
    const int worldY = overview_ ? y * p_minimap_->max_y() * 256 / kMiniMapSizePx :
        world_.ty * 256 + world_.oy + y * 256 / pixpertile_;
    return fs_knl::TilePoint(worldX / 256, worldY / 256, 0, worldX % 256, worldY % 256);
}

Point2D GamePlayMinimapRenderer::overviewPosition(const fs_knl::TilePoint &tile) const {
    return {(tile.tx * 256 + tile.ox) * kMiniMapSizePx / (p_minimap_->max_x() * 256),
        (tile.ty * 256 + tile.oy) * kMiniMapSizePx / (p_minimap_->max_y() * 256)};
}

void GamePlayMinimapRenderer::renderOverview(const fs_eng::Palette &palette) {
    overviewTexture_->render({0, 0}, {0, 0}, kMiniMapSizePx, kMiniMapSizePx);
    const bool scannerEnabled = p_mission_->getSquad()->hasScanner();
    if (scannerEnabled) {
        drawPedestrians(palette);
        drawVehicles(palette);
    }
    drawWeapons(palette, scannerEnabled);
    if (signalType_ != kNone) {
        const auto point = overviewPosition(signalSourceLoc_);
        g_System.drawRect({point.x - 3, point.y - 3}, 7, 7, palette[fs_eng::kPaletteGameColorLightRed]);
    }
    const auto point = overviewPosition(cameraTile_);
    const auto color = palette[fs_eng::kPaletteGameColorWhite];
    g_System.drawHLine({point.x - 4, point.y}, 9, color);
    g_System.drawVLine({point.x, point.y - 4}, 9, color);
}

/*!
 * Renders the minimap.
 * \param palette the palette for colors
 */
void GamePlayMinimapRenderer::render(const fs_eng::Palette & palette) {
    // Setting the viewport to use clipboarding
    g_System.setViewport(topLeftCornerPos_.x, topLeftCornerPos_.y, kMiniMapSizePx, kMiniMapSizePx);
    if (overview_) {
        renderOverview(palette);
        g_System.resetViewport();
        return;
    }
    // First render the background with the tiles
    // We display 1 tile more horizontaly and vertically to be sure to cover all the viewport
    minimapTexture_->renderStretch({world_.tx, world_.ty}, 
                                    {-world_.ox / (256 / pixpertile_), -world_.oy / (256 / pixpertile_)},
                                    mm_maxtile_ + 1,
                                    mm_maxtile_ + 1,
                                    pixpertile_);

    // Draw the minimap cross
    g_System.drawHLine({0, crossPos_.y}, kMiniMapSizePx, palette[fs_eng::kPaletteGameColorBlack]);
    g_System.drawVLine({crossPos_.x, 0}, kMiniMapSizePx, palette[fs_eng::kPaletteGameColorBlack]);

    // draw all visible elements on the minimap
    const bool scannerEnabled = p_mission_->getSquad()->hasScanner();
    if (scannerEnabled) {
        drawPedestrians(palette);
        drawVehicles(palette);
    }
    drawWeapons(palette, scannerEnabled);

    if (signalType_ != kNone) {
        Point2D signal = signalLocToMiniMap();
        drawSignalCircle(signal, palette);
    }

    g_System.resetViewport();
}

void GamePlayMinimapRenderer::drawVehicles(const fs_eng::Palette & palette) {
    for (size_t i = 0; i < p_mission_->numVehicles(); i++) {
        fs_knl::Vehicle *p_vehicle = p_mission_->vehicle(i);
        Point2D screenPos = mapToScreenPosition(p_vehicle->position());

        if (isVisible(p_vehicle)) {
            // vehicle is on minimap and must be drawn.
            // if a vehicle contains at least one of our agent
            // we only draw the yellow circle representing the agent
            if (p_vehicle->containsOurAgents()) {
                /* int px = mapToMiniMapX(tx + 1, p_vehicle->offX());
                int py = mapToMiniMapY(ty + 1, p_vehicle->offY());
                uint8 borderColor = (mm_timer_ped.state()) ? fs_utl::kColorBlack : fs_utl::kColorLightGreen; */
                drawPedCircle(screenPos, 0);

            } else {
                int vehicle_size = (zoom_ == ZOOM_X1) ? 2 : 4;
                /* int px = mapToMiniMapX(tx + 1, p_vehicle->offX()) - vehicle_size / 2;
                int py = mapToMiniMapY(ty + 1, p_vehicle->offY()) - vehicle_size / 2; */

                g_System.drawFillRect(screenPos, vehicle_size, vehicle_size, palette[fs_eng::kPaletteGameColorWhite]);
            }
        }
    }
}

void GamePlayMinimapRenderer::drawWeapons(const fs_eng::Palette &palette, bool scannerEnabled) {
    if (!mm_timer_weap.state()) return;
    const size_t weapon_size = 2;
    for (size_t i = 0; i < p_mission_->numWeaponsOnGround(); i++)
    {
        fs_knl::WeaponInstance * w = p_mission_->weaponOnGround(i);
        // we draw weapons that have no owner ie that are on the ground
        // and are not destroyed
        if (!w->isDrawable() || (!scannerEnabled && !w->revealedOnRadar()))
            continue;

        if (isVisible(w)) {
            const auto screenPos = mapToScreenPosition(w->position());
            g_System.drawFillRect(screenPos, weapon_size, weapon_size, palette[fs_eng::kPaletteGameColorLightGrey]);
        }
    }
}

void GamePlayMinimapRenderer::drawPedestrians(const fs_eng::Palette & palette) {
    for (size_t i = 0; i < p_mission_->numPeds(); i++)
    {
        fs_knl::PedInstance *p_ped = p_mission_->ped(i);
        // we are not showing dead or peds inside vehicle
        if (p_ped->isDead() || p_ped->inVehicle())
            continue;

        if (isVisible(p_ped))
        {
            Point2D screenPos = mapToScreenPosition(p_ped->position());

            if (p_ped->isPersuaded()) {
                drawPedCircle(screenPos, 0);
            } else {
                switch (p_ped->type())
                {
                case fs_knl::PedInstance::kPedTypeCivilian:
                case fs_knl::PedInstance::kPedTypeCriminal:
                    {
                        // white rect 2x2 (opaque and transparent blinking)
                        int ped_width = 2;
                        int ped_height = 2;
                        if (mm_timer_ped.state()) {
                            // draw the square
                            g_System.drawFillRect(screenPos, ped_width, ped_height, palette[fs_eng::kPaletteGameColorWhite]);
                        }
                    break;
                    }
                case fs_knl::PedInstance::kPedTypeAgent:
                {
                    if (p_ped->isOurAgent())
                    {
                        drawPedCircle(screenPos, 0);
                    } else {
                        drawPedCircle(screenPos, 1);
                    }
                }
                break;
                case fs_knl::PedInstance::kPedTypePolice:
                    {
                    drawPedCircle(screenPos, 2);
                    }
                    break;
                case fs_knl::PedInstance::kPedTypeGuard:
                    {
                    drawPedCircle(screenPos, 3);
                    }
                    break;
                }
            }
        }
    }
}

/*!
    * Draw a circle with the given colors for fill and border. This is used to represent agents, police and guards.
    * \param screenPos center of the circle on the screen
    * \param type What type of circle : 0 for our agent/persuaded, 1 for enemy, 2 for guard, 3 for police
    */
void GamePlayMinimapRenderer::drawPedCircle(const Point2D &screenPos, int type) {
    if (type < 4) {
        // We add 1 pixel in X and Y because it is the space between each sprite in the texture
        Point2D originTexture {type * (kCircleSpriteSize + 1), 0};
        if (mm_timer_ped.state()) {
            originTexture.y += kCircleSpriteSize + 1;
        }
        circleTexture_->render(originTexture, screenPos.add(-3, -3), kCircleSpriteSize, kCircleSpriteSize);
    }
}

/*!
 * Draw a pixel only if inside the minimap borders
 * @param point Position of the point
 * @param color Color to draw the point
 */
void GamePlayMinimapRenderer::drawPixel (const Point2D &point, fs_eng::FSColor color) {
        if (point.x > 0 && point.x < (kMiniMapSizePx) && 
            point.y > 0 && point.y < (kMiniMapSizePx)) {
            g_System.drawPoint(point, color);
        }
    }

// NOTE: this function is derived from http://cimg.sourceforge.net/
// and is under http://www.cecill.info/licences/Licence_CeCILL_V2-en.txt
// or http://www.cecill.info/licences/Licence_CeCILL-C_V1-en.txt
// licenses
void GamePlayMinimapRenderer::drawSignalCircle(const Point2D &signalPos, const fs_eng::Palette & palette)
{
    fs_eng::FSColor color = palette[signalColor_];
    if (signalRadius_ == 0) {
        return;
    }

    drawPixel(signalPos.add(-signalRadius_, 0), color);
    drawPixel(signalPos.add(signalRadius_, 0), color);
    drawPixel(signalPos.add(0, -signalRadius_), color);
    drawPixel(signalPos.add(0, signalRadius_), color);

    if (signalRadius_ == 1) {
        return;
    }

    for (int f = 1-signalRadius_, ddFx = 0, ddFy = -(signalRadius_<<1), x = 0, y = signalRadius_; x<y; ) {
        if (f>=0) { f+=(ddFy+=2); --y; }
        ++x; ++(f+=(ddFx+=2));
        if (x!=y+1) {
            const int x1 = signalPos.x-y,
                    x2 = signalPos.x+y,
                    y1 = signalPos.y-x,
                    y2 = signalPos.y+x,
                    x3 = signalPos.x-x,
                    x4 = signalPos.x+x,
                    y3 = signalPos.y-y,
                    y4 = signalPos.y+y;
            drawPixel({x1,y1}, color);
            drawPixel({x1,y2}, color);
            drawPixel({x2,y1}, color);
            drawPixel({x2,y2}, color);
            if (x!=y) {
                drawPixel({x3,y3}, color);
                drawPixel({x4,y4}, color);
                drawPixel({x4,y3}, color);
                drawPixel({x3,y4}, color);
            }
        }
    }
}

