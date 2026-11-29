/*
 *  FreeSynd - a remake of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2010  Bohdan Stelmakh <chamel@users.sourceforge.net>
 *   Copyright (C) 2013, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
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

#include "menus/maprenderer.h"

#include <algorithm>
#include <array>
#include "fs-engine/gfx/animationmanager.h"

#include "fs-engine/gfx/tilemanager.h"
#include "fs-engine/system/system.h"
#include "fs-kernel/model/mission.h"
#include "fs-kernel/model/vehicle.h"
#include "fs-kernel/model/squad.h"
#include "fs-kernel/mgr/agentmanager.h"

#include "menus/squadselection.h"
#include "fs-engine/config.h"
#include "fs-utils/io/file.h"
#include "fs-kernel/model/ped.h"

const int MapRenderer::kGameplayPanelWidth = 129;

void MapRenderer::init(fs_knl::Mission *pMission, SquadSelection *pSelection) {
    pMission_ = pMission;
    pMap_ = pMission->get_map();
    pSelection_ = pSelection;
    const auto path = fs_utl::File::getFreesyndDataFullPath("custom/agent.png");
    auto texture = g_System.createTexture();
    agentArtwork_.reset();
    if (texture->loadPngAtlas(path.c_str(), 7 * 48, 8 * 64)) agentArtwork_ = std::move(texture);
}

/**
 * Draw tiles and map objects.
 */
void MapRenderer::render(const Point2D &viewport) {
    DEBUG_SPEED_INIT
    listObjectsToDraw(viewport);

    const Point2D canvas = g_System.canvasSize();
    const int halfWidth = fs_eng::Tile::kTileWidth / 2;
    const int layerHeight = fs_eng::Tile::kTileHeight / 3;
    const int mapWidth = pMap_->maxX();
    const int mapHeight = pMap_->maxY();
    const int topLayer = pMap_->maxZ() + 1;
    constexpr int spriteMargin = 128;

    using Tile = fs_eng::Tile;
    struct AgentVisibility {
        fs_knl::PedInstance *ped = nullptr;
        Point2D anchor{};
        Point2D feet{};
        bool underRoof = false;
        bool occluded = false;
    };
    std::array<AgentVisibility, 4> agents{};
    auto *tiles = pMap_->getTileManager();
    for (size_t i = 0; i < agents.size(); ++i) {
        auto *ped = pMission_->getSquad()->member(i);
        if (!ped || !ped->isAlive() || !ped->isDrawable() || ped->inVehicle()) continue;
        const auto pos = ped->position();
        if (pos.tx < 0 || pos.ty < 0 || pos.tx >= mapWidth || pos.ty >= mapHeight) continue;
        auto &agent = agents[i];
        agent.ped = ped;
        agent.anchor = {(mapWidth + pos.tx - pos.ty) * halfWidth - viewport.x + kGameplayPanelWidth + halfWidth,
            (topLayer + pos.tx + pos.ty - pos.tz + 1) * layerHeight - viewport.y};
        agent.feet = agent.anchor.add((pos.ox - pos.oy) * halfWidth / 256,
            (pos.ox + pos.oy) * layerHeight / 256 - pos.oz * layerHeight / 128);
        for (int z = pos.tz; z < pMap_->maxZ(); ++z) {
            auto *cover = pMap_->getTileAt(pos.tx, pos.ty, z);
            const auto type = cover->type();
            if (cover->notTransparent() &&
                (type == Tile::kRoof || (z > pos.tz && type == Tile::kGround))) {
                agent.underRoof = true;
                break;
            }
        }
    }

    // Traverse full depth diagonals so the viewport edges cannot change the
    // order or exclude a visible column based on the camera's top-left tile.
    for (int depth = 0; depth <= mapWidth + mapHeight - 2 + topLayer; ++depth) {
        for (int z = topLayer; z >= 0; --z) {
            const int diagonal = depth - z;
            if (diagonal < 0 || diagonal > mapWidth + mapHeight - 2) continue;
            const int screenY = (topLayer + diagonal - z) * layerHeight - viewport.y;
            if (screenY < -spriteMargin || screenY >= canvas.y + spriteMargin) continue;

            const int originX = (mapWidth - diagonal) * halfWidth - viewport.x + kGameplayPanelWidth;
            const int stride = halfWidth * 2;
            const int firstX = (std::max)({0, diagonal - mapHeight + 1,
                (kGameplayPanelWidth - spriteMargin - originX) / stride});
            const int lastX = (std::min)({mapWidth - 1, diagonal,
                (canvas.x + spriteMargin - originX) / stride + 1});
            for (int x = firstX; x <= lastX; ++x) {
                const int y = diagonal - x;
                const int screenX = originX + x * stride;
                if (screenX < kGameplayPanelWidth - spriteMargin || screenX >= canvas.x + spriteMargin) continue;

                if (z < pMap_->maxZ() && screenX + fs_eng::Tile::kTileWidth > kGameplayPanelWidth &&
                    screenX < canvas.x && screenY + fs_eng::Tile::kTileHeight > 0 && screenY < canvas.y) {
                    auto *tile = pMap_->getTileAt(x, y, z);
                    if (tile->notTransparent()) {
                        bool faded = false;
                        for (auto &agent : agents) {
                            if (!agent.ped || agent.feet.x < screenX - 14 ||
                                agent.feet.x > screenX + Tile::kTileWidth + 14 ||
                                agent.feet.y < screenY - 64 || agent.feet.y > screenY + Tile::kTileHeight + 48) continue;
                            const auto pos = agent.ped->position();
                            const int objectZ = pos.tz + 1;
                            const int agentDepth = pos.tx + pos.ty + objectZ;
                            const bool drawnAfterAgent = depth > agentDepth ||
                                (depth == agentDepth && (z < objectZ || (z == objectZ && x > pos.tx)));
                            const bool coversAgent = drawnAfterAgent &&
                                (tiles->coversPixel(*tile, agent.feet.x - screenX, agent.feet.y - screenY - 12) ||
                                 tiles->coversPixel(*tile, agent.feet.x - screenX, agent.feet.y - screenY - 5));
                            if (agent.underRoof && z >= pos.tz &&
                                (coversAgent || (std::abs(x - pos.tx) <= 2 && std::abs(y - pos.ty) <= 2)))
                                faded = true;
                            if (!agent.underRoof && coversAgent) agent.occluded = true;
                        }
                        if (faded) tiles->setOpacity(105);
                        tiles->drawTile(tile, screenX, screenY);
                        if (faded) tiles->setOpacity(255);
                    }
                }
                if (z > 0 && !objectsByTile_.empty()) {
                    drawObjectsOnTile(fs_knl::TilePoint(x, y, z - 1),
                        {screenX + halfWidth, screenY + layerHeight * 2});
                }
            }
        }
    }

    for (size_t i = 0; i < agents.size(); ++i) {
        const auto &agent = agents[i];
        if (!agent.occluded || agent.feet.x < kGameplayPanelWidth || agent.feet.x >= canvas.x ||
            agent.feet.y < 0 || agent.feet.y >= canvas.y) continue;
        bool replaced = false;
        if (i == 0 && useAgentArtwork_ && agentArtwork_) {
            agentArtwork_->setOpacity(115);
            replaced = agent.ped->drawReplacement(*agentArtwork_, agent.anchor, g_System.getTicks());
            agentArtwork_->setOpacity(255);
        }
        if (!replaced) {
            g_SpriteMgr.setOpacity(115);
            agent.ped->draw(agent.anchor);
            g_SpriteMgr.setOpacity(255);
        }
    }
    freeUnreleasedResources();

#ifdef _DEBUG
    if (g_System.getKeyModState() & fs_eng::KMD_LALT) {
        fs_eng::FSColor yellow {227, 219, 40, 0xFF};
        for (SquadSelection::Iterator it = pSelection_->begin();
            it != pSelection_->end(); ++it) {
            (*it)->showPath(viewport.x, viewport.y, yellow);
        }
    }
#endif

    DEBUG_SPEED_LOG("MapRenderer::render")
}

int MapRenderer::tileHashKey(fs_knl::MapObject * m) {
    return tileHashKey(m->position());
}

void MapRenderer::listObjectsToDraw(const Point2D &viewport) {
    /*if (tilex < 0)
        tilex = 0;
    if (tiley < 0)
        tiley = 0;
    if (maxtilex >= pMap_->maxX())
        maxtilex = pMap_->maxX();
    if (maxtiley >= pMap_->maxY())
        maxtiley = pMap_->maxY();*/


    // Include peds
    for (size_t i = 0; i < pMission_->numPeds(); i++) {
        fs_knl::PedInstance *pPed = pMission_->ped(i);
        if (pPed->isDrawable() && isObjectInsideDrawingArea(pPed, viewport)) {
            addObjectToDraw(pPed);
        }
    }

    // vehicles
    for (size_t i = 0; i < pMission_->numVehicles(); i++) {
        fs_knl::Vehicle *pVehicle = pMission_->vehicle(i);
        if (isObjectInsideDrawingArea(pVehicle, viewport)) {
            addObjectToDraw(pVehicle);
        }
    }

    // weapons
    for (size_t i = 0; i < pMission_->numWeaponsOnGround(); i++) {
        fs_knl::WeaponInstance *pWeapon = pMission_->weaponOnGround(i);
        if (pWeapon->isDrawable() && isObjectInsideDrawingArea(pWeapon, viewport)) {
            addObjectToDraw(pWeapon);
        }
    }

    // statics
    for (size_t i = 0; i < pMission_->numStatics(); i++) {
        fs_knl::Static *pStatic = pMission_->statics(i);
        if (isObjectInsideDrawingArea(pStatic, viewport)) {
            addObjectToDraw(pStatic);
        }
    }

    // sfx objects
    for (size_t i = 0; i < pMission_->numSfxObjects(); i++) {
        fs_knl::SFXObject *pSfx = pMission_->sfxObjects(i);
        if (pSfx->isDrawable() && isObjectInsideDrawingArea(pSfx, viewport)) {
            addObjectToDraw(pSfx);
        }
    }
}

/**
 * Return true if the object appears on the screen and so should be drawn.
 * \param pObject MapObject*
 * \param viewport const Point2D&
 * \return bool
 *
 */
bool MapRenderer::isObjectInsideDrawingArea(fs_knl::MapObject *pObject, const Point2D &viewport) {
    Point2D objectViewport;
    pMission_->get_map()->tileToScreenPoint(pObject->position(), &objectViewport);

    const Point2D canvas = g_System.canvasSize();
    const int layerHeight = fs_eng::Tile::kTileHeight / 3;
    const int x = objectViewport.x - viewport.x;
    const int y = objectViewport.y - viewport.y - pObject->position().tz * layerHeight;
    constexpr int margin = 128;
    return x >= -margin && x < canvas.x - kGameplayPanelWidth + margin &&
        y >= -margin && y < canvas.y + margin;
}

/**
 * Draw all objects on the given tile.
 * \param tilePos const TilePoint& tile coordinates
 * \param screenPos const Point2D& position of tile on the screen
 * \return int number of objects for debug
 *
 */
int MapRenderer::drawObjectsOnTile(const fs_knl::TilePoint & tilePos, const Point2D &screenPos) {
    int tileKey = tileHashKey(tilePos);
    int nbDrawnObjects = 0;

    auto it = objectsByTile_.find(tileKey);
    if(it != objectsByTile_.end()) {
        ObjectToDraw *pObj = it->second;
        objectsByTile_.erase(it);
        while(pObj != NULL) {
            auto *object = pObj->getObject();
            auto *agent = pMission_->getSquad()->member(0);
            if (!useAgentArtwork_ || !agentArtwork_ || object != agent ||
                !agent->drawReplacement(*agentArtwork_, screenPos, g_System.getTicks())) {
                object->draw(screenPos);
            }
            ObjectToDraw *pNext = pObj->getNext();
            pool_.releaseResource(pObj);
            pObj = pNext;
            nbDrawnObjects++;
        }
    }

    return nbDrawnObjects;
}


/**
 * Adds an object to the list of objects to draw for the tile it's on.
 * For a given tile object are sorted from back to front so that
 * objects in the back are drawn first.
 * \param pObjectToAdd MapObject* Object to add
 * \return void
 *
 */
void MapRenderer::addObjectToDraw(fs_knl::MapObject *pObjectToAdd) {
    int tileKey;
    ObjectToDraw *pNewEntry = pool_.getResource();
    pNewEntry->setObject(pObjectToAdd);

    if (pObjectToAdd->is(fs_knl::MapObject::kNatureVehicle)) {
        // vehicle are associated with the tile just above (z+1)
        // because it is bigger than a tile so all tiles below must be drawn first
        fs_knl::TilePoint vehiclePos( pObjectToAdd->position());
        vehiclePos.tz += 1;
        tileKey = tileHashKey(vehiclePos);
    } else {
        tileKey = tileHashKey(pObjectToAdd);
    }

    auto element = objectsByTile_.find(tileKey);
    if(element == objectsByTile_.end()) {
        // no element has been set with the tile so add the first element
        objectsByTile_[tileKey] = pNewEntry;
    } else {
        // there is at leastone element already set with the tile
        ObjectToDraw *pObjectInList = element->second;
        if (pObjectToAdd->isBehindObjectOnSameTile(pObjectInList->getObject())) {
            // first case is when the new object should be first in the list
            pNewEntry->setNext(pObjectInList);
            objectsByTile_[tileKey] = pNewEntry;
        } else {
            // second case is when new object is somewhere in the list
            while (pObjectInList != NULL) {
                if (pObjectInList->getNext() != NULL) {
                    if (pObjectToAdd->isBehindObjectOnSameTile(pObjectInList->getNext()->getObject())) {
                        pObjectInList->insertNext(pNewEntry);
                        break;
                    } else {
                        pObjectInList = pObjectInList->getNext();
                    }
                } else {
                    pObjectInList->setNext(pNewEntry);
                    break;
                }
            }
        }
    }
}

/**
 * Objects that were listed for drawing may be bigger than objects really drawn.
 * So remove those objects from the list.
 * \return void
 *
 */
void MapRenderer::freeUnreleasedResources() {
    int nbFreed = 0;
    auto itr = objectsByTile_.begin();
    while (itr != objectsByTile_.end()) {
        auto toErase = itr;
        ++itr;
        ObjectToDraw *pObj = toErase->second;
        while(pObj != NULL) {
            ObjectToDraw *pNext = pObj->getNext();
            pool_.releaseResource(pObj);
            nbFreed++;
            pObj = pNext;
        }
        objectsByTile_.erase(toErase);
    }
}
