/*
 *  FreeSynd - a remake of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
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

#ifndef GAMEPLAYMENU_H
#define GAMEPLAYMENU_H

#include <array>
#include <chrono>
#include "fs-kernel/model/custommission.h"
#include <map>

#include "fs-engine/menus/menumanager.h"
#include "fs-engine/events/event.h"
#include "agentselectorrenderer.h"
#include "maprenderer.h"
#include "minimaprenderer.h"
#include "squadselection.h"


/*!
 * Gameplay Menu class.
 */
class GameplayMenu : public fs_eng::Menu {
public:
    GameplayMenu(fs_eng::MenuManager *m, bool standaloneDesigner = false);
    //! Update the menu state
    bool handleTick(uint32_t elapsed) override;
    bool handleBeforeShow() override;
    void handleRender() override;
    void handleLeave() override;

protected:
    /**
     * @name Mouse/Key events handling
     */
    ///@{
    bool handleUnMappedKey(const fs_eng::FS_Key key) override;

    void handleMouseMotion(Point2D point, uint32_t state) override;
    bool handleMouseDown(Point2D point, int button) override;
    void handleMouseUp(Point2D point, int button) override;
    //! Handles the user's click on weapon selector
    void handleClickOnWeaponSelector(Point2D point, int button);
    //! sets IPA level for defined agent, selector
    void setIPAForAgent(size_t slot, IPAStim::IPAType ipa_type, uint8_t percentage);
    //! Handles the user's click on the map
    void handleClickOnMap(Point2D point, int button);
    //! Handles the user's click on the minimap
    void handleClickOnMinimap(Point2D point);
    void panCameraFromRadar(Point2D point);
    void centerMissionCamera(const fs_knl::TilePoint &tile, int altitudePixels = 0);
    bool draggingRadar_ = false;
    ///@}

    /**
     * @name In game events handling
     */
    ///@{
    //! Handle when an agent has died
    void onAgentDiedEvent(fs_knl::AgentDiedEvent *pEvt);
    //! Handle when a shooting weapon was selected or deselected
    void onShootingWeaponSelectedEvent(fs_knl::ShootingWeaponSelectedEvent *pEvt);
    //!
    void onPoliceWarningEmittedEvent(fs_knl::PoliceWarningEmittedEvent *pEvt);
    //! When mission ends
    void onMissionEndedEvent(fs_knl::MissionEndedEvent *pEvt);
    ///@}

    /**
     * @name State update
     */
    ///@{
    //! Update the target value for adrenaline etc for an agent
    void updateIPALevelMeters(uint32_t elapsed);

    void updateMarkersPosition();
    //! Get the current hint and manage animation
    void updateMissionHint(uint32_t elapsed);
    ///@}

    /**
     * @name Draw screen elements
     */
    ///@{
    //!
    void drawSelectAllButton();
    void drawMissionHint();
    void drawWeaponSelectors();
    void drawPausePanel();
    void loadCameraBindings();
    bool saveCameraBindings() const;
    void handleCameraControlsClick(Point2D point);
    std::array<fs_eng::FS_KeyCode, 4> cameraKeys_{
        fs_eng::kKeyCode_Left, fs_eng::kKeyCode_Right, fs_eng::kKeyCode_Up, fs_eng::kKeyCode_Down};
    bool cameraControls_ = false;
    int editingCameraKey_ = -1;
    bool showFrameTiming_ = false;
    double simulationMs_ = 0;
    double mapRenderMs_ = 0;
    double frameMs_ = 0;
    void drawSpriteReference();
    void drawMapDesigner();
    void drawLiveMap();
    void drawDesignerPalette();
    void drawBuildingPalette();
    void loadBuildingLibrary();
    void chooseBuildingCell(Point2D point);
    void saveBuildingCapture();
    void deleteBuildingSlot();
    void drawCampaignMapPicker();
    void handleCampaignMapPicker(Point2D point);
    void returnToBuildingLibrary();
    fs_knl::Map *designerMap() const;
    std::string campaignMapLabel(int blockIndex);
    void drawDesignerSize();
    void handleDesignerSize(Point2D point);
    bool buildingFits(const fs_knl::CustomMission::Cell &cell) const;
    struct BuildingReference {
        uint16_t mapId;
        int x, y, z, width, height, layers;
        std::string name;
    };
    BuildingReference captureVolume(const fs_knl::CustomMission::Cell &end) const;
    std::vector<BuildingReference> buildings_;
    fs_knl::Map *buildingSource_ = nullptr;
    fs_knl::Map *captureSource_ = nullptr;
    int captureBlock_ = 0;
    bool choosingCampaignMap_ = false;
    int campaignMapPage_ = 0;
    struct DraftCamera {
        int x, y, layer, zoom;
        bool topDown;
    } draftCamera_{};
    size_t buildingIndex_ = 0;
    fs_knl::CustomMission::Cell buildingCorner_{-1, -1, -1};
    fs_knl::CustomMission::Cell buildingEnd_{-1, -1, -1};
    bool captureAutomaticBase_ = true;
    bool namingCapture_ = false;
    std::string buildingName_;
    bool confirmingBuildingDelete_ = false;
    bool choosingMapSize_ = false;
    int requestedMapWidth_ = 16;
    int requestedMapHeight_ = 16;
    void drawMissionPanel();
    void drawDesignerText(int x, int y, const std::string &text, fs_eng::FSColor color);
    void drawDesignerButton(int x, int y, int width, const std::string &label, bool selected = false);
    void loadDesignerFont();
    void selectDesignerTab(int tab);
    void focusDesignerField(int field);
    bool handleDesignerText(const fs_eng::FS_Key &key);
    void scrollDesignerPalette(int rows);
    void mouseWheelEvent(Point2D point, int steps) override;
    std::string designValidation() const;
    std::vector<int> visibleDesignerTiles() const;
    void editLiveMap(Point2D point, bool brushOnly, bool erase = false);
    void pickDesignerTile(Point2D point);
    void rememberDesignerEdit();
    void undoDesignerEdit();
    void toggleMapDesigner();
    void handleDesignerToolbar(Point2D point);
    void saveCustomDraft();
    void openCustomDraft();
    void saveMapDesign();
    int designerLayerLimit() const;
    int referenceFrameCount() const;
    ///@}
    
    //! Scroll the map horizontally.
    bool scrollOnX();
    //! Scroll the map vertically.
    bool scrollOnY();
    //void improveScroll(int &newScrollX, int &newScrollY);
    void initWorldCoords();
    //! Selects/deselects an agent
    void selectAgent(size_t agentNo, bool addToGroup);
    void handleSquadGroup(size_t index, bool assign);
    bool clickSquadGroupBadge(Point2D point);
    void drawSquadGroups();
    //! Selects/deselects all agents
    void selectAllAgents();
    //! Reacts to a weapon selection/deselection
    void handleWeaponSelection(uint8_t weapon_idx, bool ctrl);
    struct DroneFlight {
        enum class State { Stowed, Airborne, Returning };
        fs_knl::PedInstance *carrier = nullptr;
        State state = State::Stowed;
        std::array<double, 3> position{};
        std::array<double, 3> destination{};
        fs_knl::TilePoint tilePosition() const;
        int altitudePixels() const;
    };
    void clickDroneSlot(fs_knl::PedInstance *carrier, fs_knl::WeaponInstance *item);
    void toggleDroneFlight(DroneFlight &drone);
    void toggleDroneControl(fs_knl::WeaponInstance *item);
    void releaseDroneControl(bool centerOnCarrier);
    void setDroneDestination(const fs_knl::TilePoint &tile);
    void updateDrones(uint32_t elapsed);
    void drawDrones();
    std::map<fs_knl::WeaponInstance *, DroneFlight> drones_;
    fs_knl::WeaponInstance *pilotedDrone_ = nullptr;
    fs_knl::WeaponInstance *pendingDroneClick_ = nullptr;
    std::chrono::steady_clock::time_point droneClickDeadline_{};
    std::string droneStatus_;
    uint32_t droneStatusMs_ = 0;

    //! Deselect agent if he died
    void updateSelectionForDeadAgent(fs_knl::PedInstance *p_ped);
    //! updates visual markers for our agents
    void highlightLeaderMarker();
    //! Set pLocWToSet param with point on the map where player clicked to shoot
    bool getAimedAt(int x, int y, fs_knl::WorldPoint *pLocWToSet);
    void stopShootingEvent();
    //! Centers the minimap on the selection leader
    void centerMinimapOnLeader();
    //! Update the select all button state
    void updateSelectAll();

protected:
    /*! Origin of the minimap on the screen.*/
    static const Point2D kMiniMapScreenPos;

    uint32_t tick_count_, last_animate_tick_;
    bool spriteReference_ = false;
    bool mapDesigner_ = false;
    bool standaloneDesigner_;
    fs_knl::CustomMission draft_;
    int placementMode_ = -1;
    bool racePlacementPage_ = false;
    Point2D designPointer_{-1, -1};
    bool designPainting_ = false;
    bool designErasing_ = false;
    bool designerTopDown_ = false;
    int designerZoom_ = 100;
    std::string designerFilename_;
    std::string designerFilenameInput_;
    std::vector<std::string> designerDraftNames_;
    void showDesignerDraftChooser();
    void showDuplicateMapDialog();
    void duplicateDesignerMap();
    bool writeCustomDraft(const fs_knl::CustomMission &draft, const std::string &name, bool newFile);
    bool choosingDraftName_ = false;
    bool duplicatingMap_ = false;
    std::vector<fs_knl::CustomMission> draftUndo_;
    std::vector<std::map<fs_knl::CustomMission::Cell, uint8_t>> terrainUndo_;
    int designX_ = 0;
    int designY_ = 0;
    int designZ_ = 0;
    int designerTab_ = 0;
    int designerField_ = -1;
    int designerTileGroup_ = 0;
    int designerTileRow_ = 0;
    bool reviewingBriefing_ = false;
    fs_knl::CustomMission::GuardPolicy briefingGuardPolicy_ = fs_knl::CustomMission::HostileToAll;
    std::string designerTileSearch_;
    std::unique_ptr<fs_eng::FSTexture> designerFont_;
    int designTile_ = 0;
    std::map<std::array<int, 3>, uint8_t> designEdits_;
    std::string designStatus_;
    bool referenceWalk_ = false;
    bool referencePlaying_ = false;
    uint32_t referenceTime_ = 0;
    int last_motion_x_, last_motion_y_;
    //! Text of the hint to display
    std::string hint_;
    //! Color to draw the hint text
    uint8_t hintColor_;
    //! Yellow rect displayed when the objective name is displayed to accentuate text
    bool drawHintYellowRect_;
    /*!
     * Timer to alternate between agent action and mission objective
     * When state is true, we display ped status.
     * When state if false, we display mission's objective
     */
    fs_utl::BoolTimer hintTimer_;
    //! Timer to control blinking color of hint when displaying objectives.
    fs_utl::BoolTimer hintColorTimer_;
    //! Timer to control the display of Press space message when mission is over
    fs_utl::BoolTimer hintSpaceTimer_;

    fs_knl::Mission *mission_;

    /*! This is a projection in 2D of a point on a the map. This point represents the top
     * left corner of the screen and it moves inside the map's borders.*/
    Point2D displayOriginPt_;
    /*! Holds the amount of scroll on the X axis.*/
    int scroll_x_;
    /*! Holds the amount of scroll on the Y axis.*/
    int scroll_y_;
    /*! Agent selection manager.*/
    SquadSelection selection_;
    struct SquadGroup {
        size_t mask = 0;
        size_t leader = 0;
    };
    std::array<SquadGroup, 4> squadGroups_{};
    size_t lastRecalledGroup_ = squadGroups_.size();
    std::chrono::steady_clock::time_point lastGroupRecall_{};
    std::chrono::steady_clock::time_point squadGroupNoticeUntil_{};
    std::string squadGroupNotice_;
    /*! Object mouse cursor is above*/
    fs_knl::ShootableMapObject *target_;
    //! The palette of colors used for this mission
    fs_eng::Palette missionPalette_;
    /*! This renderer is in charge of drawing the map.*/
    MapRenderer map_renderer_;
    /*! This renderer is in charge of drawing the minimap.*/
    GamePlayMinimapRenderer mm_renderer_;
    /*! This renderer is in charge of drawing the IPA meters.*/
    AgentSelectorRenderer agt_sel_renderer_;
    //! A flag to keep track of the state of the select all button
    bool isButtonSelectAllPressed_;
    /*! Flag to store the fact that player is currently shooting.*/
    bool isPlayerShooting_;
    size_t firingAgentMask_ = 0;
    /*! Flag to play the sound of police warning an agent.*/
    bool canPlayPoliceWarnSound_;
    /*! Delay between 2 police warnings.*/
    fs_utl::Timer warningTimer_;

    //! Handles used for removing listener
    ListenerHandle handleAgentDied_;
    ListenerHandle handleWeaponSelected_;
    ListenerHandle handleAgentWarned_;
    ListenerHandle handleMissionEnded_;

    // when ipa is manipulated this represents
    struct IPA_manipulation {
        // ipa that is manipulated
        int8_t ipa_chng;
        // agent to base IPA's update on
        size_t agent_used;
    } ipa_chng_;
};

#endif
