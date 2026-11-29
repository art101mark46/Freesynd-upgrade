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

#include "core/gamecontroller.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <limits>
#include <random>
#include <vector>

#include "fs-utils/log/log.h"
#include "fs-utils/io/file.h"
#include "fs-kernel/model/squad.h"
#include "fs-kernel/model/ped.h"

#include "core/gamesession.h"

//! The maximum number of syndicate in the game
constexpr uint8_t kMaxSyndicate { 8 };

GameController::GameController() :
        missionMgr_(&tileMgr_),
        session_(std::make_unique<GameSession>(&weaponMgr_, &mods_)) {
    agents_.setModManager(&mods_);
    agents_.setWeaponManager(&weaponMgr_);
}

GameController::~GameController() {}

bool GameController::initialize() {

    LOG(Log::k_FLG_INFO, "GameController", "initialize", ("loading game tileset..."))
    if (!tileMgr_.loadTiles()) {
        return false;
    }

    LOG(Log::k_FLG_INFO, "GameController", "initialize", ("Loading game data..."))
    return reset();
}

void GameController::destroy() {
    LOG(Log::k_FLG_MEM, "GameController", "destroy", ("Destruction..."))
    agents_.destroy();
}

bool GameController::reset() {
    g_missionCtrl.destroyMission();
    // Reset default mods and weapons
    mods_.reset();
    weaponMgr_.reset();
    // TODO add reading cheatcode for onlywomen parameter
    agents_.reset();

    // Reset user session
    if (!g_Session.reset()) {
        return false;
    }

    return true;
}

/*!
 * Activate a cheat code with the given name. Possible
 * cheat codes are :
 * - DO IT AGAIN : Possibility to replay a completed mission
 * - NUK THEM : Enable all missions and resurrect dead agents
 * - OWN THEM : All countries belong to the user
 * - ROB A BANK : Puts $100 000 000 in funds
 * - TO THE TOP : Puts $100 000 000 in funds and activates all missions
 * - COOPER TEAM : $100 000 000 in funds, select any mission, all weapons
 *   and mods
 * - WATCH THE CLOCK : Accelerates time
 *
 * \param name The name of a cheat code.
 */
void GameController::setCheatCode(const char *name) {

    // Repeat mission with previously obtained items, press 'C' or 'Ctrl-C'
    // to instantly complete a mission
    if (!strcmp(name, "DO IT AGAIN"))
        cheatRepeatOrCompleteMission();
    else if (!strcmp(name, "NUK THEM")) {
        // Select any mission, resurrect dead agents
        cheatAnyMission();
        cheatResurrectAgents();
    }
    else if (!strcmp(name, "OWN THEM")) {
        // Own all countries
        cheatOwnAllCountries();
    }
    else if (!strcmp(name, "ROB A BANK")) {
        // $100 000 000 in funds
        cheatFunds();
    }
    else if (!strcmp(name, "TO THE TOP")) {
        // $100 000 000 in funds, select any mission
        cheatFunds();
        cheatAnyMission();
    }
    else if (!strcmp(name, "COOPER TEAM")) {
        // $100 000 000 in funds, select any mission, all weapons and mods
        cheatFemaleRecruits();
        cheatFunds();
        cheatAnyMission();
        cheatWeaponsAndMods();
        cheatEquipAllMods();
        cheatEquipFancyWeapons();
    }
    else if (!strcmp(name, "WATCH THE CLOCK")) {
        // Accelerate time for faster research completion
        cheatAccelerateTime();
    }
}

/*!
 * Changes the user informations.
 */
void GameController::change_user_infos(const char *company_name, const char *player_name,
                            int new_logo, int new_color) {
    g_Session.setCompanyName(company_name);
    g_Session.setUserName(player_name);
    g_Session.setLogo(new_logo);
    g_Session.setLogoColour(new_color);
}

/*!
 * Updates the game time based on the given elapsed millisecond since
 * the last update.
 * For every day passed, it calls the updateCountries() method and update
 * the user's amount of money.
 * \param elapsed The number of millisecond since the last update.
 * \return True if time has changed.
 */
bool GameController::updateTime(uint32_t elapsed) {
    fs_knl::GameTime previousTime = session_->currentTime();
    uint32_t hours = session_->addElapsedTime(elapsed);

    // first update countries to collect money
    uint32_t daysElapsed = session_->currentTime().diffInDays(previousTime);
    for (uint32_t i=0; i < daysElapsed; i++) {
        session_->increaseMoney(session_->updateCountries());
    }

    // then update ongoing research
    session_->decreaseMoney(session_->researchManager().process(hours, session_->getMoney()));

    return hours != 0;
}

fs_knl::MissionBriefing * GameController::loadBriefing(int n) {
    return missionMgr_.loadBriefing(n);
}

/*!
 * Load a mission based on the selection by the player
 * @return 
 */
bool GameController::loadSelectedMission() {
    Block block = session_->getSelectedBlock();
    fs_knl::Mission *pMission = missionMgr_.loadMission(block.mis_id, block.paletteId);

    return pMission != nullptr;
}

void GameController::handle_mission_end(fs_knl::Mission *p_mission) {
    uint32_t elapsed = p_mission->stats()->missionDuration();
    updateTime(elapsed);

    // synch ped agents with agent from cryo chamber
    transferAgentToCryoChamber(p_mission);

    if (p_mission->completed()) {
        g_Session.mark_selected_block_completed();

        // Make the next missions available
        Block &blk = g_Session.getSelectedBlock();
        if (blk.next != NULL) {
            char s[50];
            strcpy(s, blk.next);
            char *token = strtok(s, ":");
            while ( token != NULL ) {
                int id = atoi(token);
                Block &next_blk = g_Session.getBlock(id);
                if (next_blk.status == BLK_UNAVAIL) {
                    // Make available only if the mission is not already finished
                    next_blk.status = BLK_AVAIL;
                }
                token = strtok(NULL, ":");
            }
        }

        // simulate other syndicates activity
        simulate_enemy_moves();
    }
}

void GameController::transferAgentToCryoChamber(fs_knl::Mission *pMission) {
    // Update for squad
    for (size_t i = fs_knl::Squad::kSlot1; i < fs_knl::Squad::kMaxSlot; i++) {
        fs_knl::PedInstance *pPedAgent = pMission->getSquad()->member(i);
        if (pPedAgent) {
            fs_knl::Agent *pAg = agents().squadMember(i);
            if (pPedAgent->isDead()) {
                // an agent died -> remove him from cryo
                agents().destroyAgentSlot(i);
            } else {
                // synch only weapons
                pPedAgent->transferWeapons(*pAg);
            }
        }
    }

    // Add persuaded agents only in case of mission success
    if (pMission->stats()->nbAgentCaptured() > 0 && pMission->completed()) {
        for (size_t i = pMission->getSquad()->size(); i < pMission->numPeds(); i++) {
            fs_knl::PedInstance *pPed = pMission->ped(i);
            if (pPed->objGroupDef() == fs_knl::PedInstance::og_dmAgent) {
                fs_knl::Agent *pAg = agents().createAgent(false);
                if (pAg) {
                    pPed->transferWeapons(*pAg);
                    pPed->transferMods(*pAg);
                }
            }
        }
    }
}

/*!
 * This method simulates enemy syndicates activtiy
 * by changing ownership of a random number of countries (depending on
 * the number of remaining syndicates).
 */
void GameController::simulate_enemy_moves() {
    std::array<std::vector<int>, kMaxSyndicate - 1> remaining;
    std::vector<size_t> active;
    for (int i = 0; i < GameSession::NB_MISSION; ++i) {
        const auto &block = g_Session.getBlock(i);
        if (block.status != BLK_AVAIL && block.status != BLK_UNAVAIL) continue;
        auto &countries = remaining[block.syndicate_owner];
        if (countries.empty()) active.push_back(block.syndicate_owner);
        countries.push_back(i);
    }

    // Treat the transfers as one batch. A country can move once, and only
    // syndicates with territory at the beginning of the batch can receive it.
    auto sources = active;
    const int requested = get_nb_mvt_for_active_synds(static_cast<int>(active.size()));
    auto &random = session_->getRandomGenerator();
    for (int move = 0; move < requested && !sources.empty(); ++move) {
        std::uniform_int_distribution<size_t> pickSource(0, sources.size() - 1);
        const auto sourceIndex = pickSource(random);
        const auto source = sources[sourceIndex];
        auto &countries = remaining[source];
        std::uniform_int_distribution<size_t> pickCountry(0, countries.size() - 1);
        const auto countryIndex = pickCountry(random);
        const int country = countries[countryIndex];
        countries[countryIndex] = countries.back();
        countries.pop_back();
        if (countries.empty()) {
            sources[sourceIndex] = sources.back();
            sources.pop_back();
        }

        std::uniform_int_distribution<size_t> pickRecipient(0, active.size() - 2);
        size_t recipient = pickRecipient(random);
        const auto sourcePosition = static_cast<size_t>(std::find(active.begin(), active.end(), source) - active.begin());
        if (recipient >= sourcePosition) ++recipient;
        g_Session.getBlock(country).syndicate_owner = static_cast<uint8_t>(active[recipient]);
    }
}

/*!
 * Returns a random number of shifts given the number of
 * syndicates in activity.
 */
int GameController::get_nb_mvt_for_active_synds(int nb_active_synds) {
    switch(nb_active_synds) {
    case 7:
        return rand() % 9 + 2; // between 2 and 10 moves
    case 6:
        return rand() % 7 + 2; // between 2 and 8 moves
    case 5:
        return rand() % 6 + 2; // between 2 and 7 moves
    case 4:
        return rand() % 5 + 1; // between 1 and 5 moves
    case 3:
        return rand() % 4 + 1; // between 1 and 4 moves
    case 2:
        return rand() % 2 + 1; // between 1 and 2 moves
    default:
        return 0;
    }
}

namespace {

// Walk the existing 1.x record layout without applying it to the active campaign.
bool validateCampaignSave(fs_utl::PortableFile &file, const fs_utl::FormatVersion &version) {
    using namespace fs_knl;
    const auto end = file.size();
    const auto skip = [&](int64_t bytes) {
        const auto offset = file.offset();
        if (!file || offset < 0 || bytes > end - offset) return false;
        const auto field = file.read_string(static_cast<int>(bytes), false);
        return file && field.size() == static_cast<size_t>(bytes);
    };
    const auto validWeapon = [](uint32_t type) {
        return type >= Weapon::Pistol && type <= Weapon::ReconDrone;
    };
    const auto validMod = [](uint32_t type, uint32_t level) {
        return type < Mod::Unknown && level <= Mod::MOD_V3;
    };

    const bool legacy = version == 0x0100;
    const int slotNameBytes = legacy ? 25 : 31;
    const int playerNameBytes = legacy ? 17 : GameSession::kNameMaxSize;
    // Slot name, company and player names, logo ID, logo colour, and money.
    if (!skip(slotNameBytes + 2 * playerNameBytes + 3 * 4)) return false;
    file.read32(); // Year
    const auto day = file.read32();
    const auto hour = file.read32();
    if (!file || day > GameTime::kNbDaysInYear || hour >= GameTime::kNbHourInDay) return false;

    for (int mission = 0; mission < GameSession::NB_MISSION; ++mission) {
        if (!skip(4)) return false; // Population.
        const auto tax = file.reads32();
        if (!file || tax < 0 || tax > 100 || !skip(4 * 4)) return false;
        const auto owner = file.read8();
        if (version.minorVersion() >= 2 && owner >= 7) return false;
        if (!skip(2)) return false; // Briefing information and enhancement.
        if (version.minorVersion() >= 4) {
            const auto pending = file.reads32();
            if (!file || pending < -tax || pending > 100 - tax) return false;
        }
    }

    const auto weapons = file.read32();
    if (!file || weapons > Weapon::ReconDrone) return false;
    for (uint32_t i = 0; i < weapons; ++i) {
        if (!validWeapon(file.read32()) || !file) return false;
    }
    constexpr unsigned modTypes = Mod::Unknown;
    constexpr unsigned modLevels = Mod::MOD_V3 + 1;
    const auto mods = file.read32();
    if (!file || mods > modTypes * modLevels) return false;
    for (uint32_t i = 0; i < mods; ++i) {
        const auto type = file.read32();
        const auto level = file.read32();
        if (!file || !validMod(type, level)) return false;
    }

    if (!skip(4)) return false; // Next agent name.
    std::vector<uint32_t> agentIds;
    for (int slot = 0; slot < AgentManager::MAX_AGENT; ++slot) {
        const auto present = file.read8();
        if (!file || present > 1) return false;
        if (!present) continue;
        const auto id = file.read32();
        if (!file || id == 0 || id >= std::numeric_limits<int>::max() ||
            std::find(agentIds.begin(), agentIds.end(), id) != agentIds.end()) return false;
        agentIds.push_back(id);
        // Name, gender, whether the agent is active, and health.
        if (!skip((legacy ? 15 : 13) + 2 + 4)) return false;
        const auto installedMods = file.read32();
        if (!file || installedMods > modTypes) return false;
        for (uint32_t i = 0; i < installedMods; ++i) {
            const auto type = file.read32();
            const auto level = file.read32();
            if (!file || !validMod(type, level)) return false;
        }
        const auto carried = file.read32();
        if (!file || carried > WeaponHolder::kMaxHoldedWeapons ||
            !skip(static_cast<int64_t>(carried) * 8)) return false;
    }
    for (size_t slot = 0; slot < Squad::kMaxSlot; ++slot) {
        const auto id = file.read32();
        if (!file || (id && std::find(agentIds.begin(), agentIds.end(), id) == agentIds.end())) return false;
    }

    for (bool weaponResearch : {false, true}) {
        constexpr std::array researchedWeapons{Weapon::GaussGun, Weapon::Uzi, Weapon::Minigun,
            Weapon::Laser, Weapon::Flamer, Weapon::LongRange, Weapon::TimeBomb, Weapon::AccessCard,
            Weapon::EnergyShield};
        const auto count = file.read32();
        if (!file || count > (weaponResearch ? researchedWeapons.size() : modTypes * modLevels)) return false;
        for (uint32_t i = 0; i < count; ++i) {
            const auto type = file.read32();
            if (weaponResearch) {
                if (std::find(researchedWeapons.begin(), researchedWeapons.end(), type) ==
                    researchedWeapons.end()) return false;
            } else {
                const auto level = file.read32();
                if (!validMod(type, level) || level == Mod::MOD_V1) return false;
            }
            if (!skip(4 + 15 + 4)) return false; // Research ID, name, and funding.
            const auto status = file.read32();
            const auto coefficient = file.read16();
            const auto points = file.read32();
            if (!file || status > 3 || (coefficient >= 10 && coefficient != 0xffff) ||
                !points || points > (end - file.offset()) / 8) return false;
            for (uint32_t point = 0; point < points; ++point) {
                if (!std::isfinite(file.read_float()) || !skip(4)) return false;
            }
        }
    }
    return skip(4); // Active research ID.
}

}

bool GameController::saveGameToFile(int fileSlot, std::string name) {
    LOG(Log::k_FLG_IO, "GameController", "saveGameToFile", ("Saving %s in slot %d", name.c_str(), fileSlot))

    fs_utl::PortableFile outfile;
    std::string path;

    fs_utl::File::getFullPathForSaveSlot(fileSlot, path);
    LOG(Log::k_FLG_IO, "GameController", "saveGameToFile", ("Saving to file %s", path.c_str()))

    // Reserve a scratch directory beside the slot so publication is a same-filesystem rename.
    std::error_code error;
    auto scratch = std::filesystem::path(path);
    const auto nonce = std::random_device{}();
    scratch += ".saving-" + std::to_string(nonce);
    if (!std::filesystem::create_directory(scratch, error)) return false;
    const auto temp = scratch / "slot.tmp";
    outfile.open_to_overwrite(temp.string().c_str());

    bool saved = false;
    if (outfile) {
        // write file format version
        outfile.write8(1); // major
        outfile.write8(4); // minor

        // Slot name is 31 characters long, nul-padded
        outfile.write_string(name, 31);

        // Session
        saved = g_Session.saveToFile(outfile) && weaponManager().saveToFile(outfile) &&
            mods().saveToFile(outfile) && agents().saveToFile(outfile) &&
            g_Session.researchManager().saveToFile(outfile);
        saved = outfile.close() && saved;
    }
    if (saved) {
        std::filesystem::rename(temp, path, error);
        saved = !error;
    }
    std::filesystem::remove(temp, error);
    std::filesystem::remove(scratch, error);
    return saved;
}

bool GameController::loadGameFromFile(int fileSlot) {

    std::string path;
    fs_utl::PortableFile infile;

    fs_utl::File::getFullPathForSaveSlot(fileSlot, path);

    infile.open_to_read(path.c_str());

    if (infile) {
        // FIXME: detect original game saves

        // Read version
        unsigned char vMaj = infile.read8();
        unsigned char vMin = infile.read8();
        fs_utl::FormatVersion v(vMaj, vMin);

        // validate that this is a supported version.
        if (!infile || vMaj != 1 || v.gt(1,4)) {
            FSERR(Log::k_FLG_IO, "GameController", "loadGameFromFile", ("Cannot load file, unsupported version %d.%d", vMaj, vMin))
            return false;
        }

        if (v == 0x0100) {
            // the 1.0 format is in native byte order instead of big-endian.
            infile.set_system_endian();
        }

        if (!validateCampaignSave(infile, v)) {
            FSERR(Log::k_FLG_IO, "GameController", "loadGameFromFile", ("Save slot %d is incomplete or invalid", fileSlot))
            return false;
        }
        infile.seek(2);
        if (!infile || !reset()) return false;

        // Read slot name
        std::string slotName;
        // Original game: 20 chars on screen, 20 written, 19 read.
        // v1.0: 25 characters.
        // v1.1: 31 characters.
        slotName = infile.read_string((v == 0x0100) ? 25 : 31, true);

        return g_Session.loadFromFile(infile, v) && weaponManager().loadFromFile(infile, v) &&
            mods().loadFromFile(infile, v) && agents().loadFromFile(infile, v) &&
            g_Session.researchManager().loadFromFile(infile, v) && infile;
    }

    return false;
}

void GameController::cheatFunds() {
    g_Session.setMoney(100000000);
}
/*!
 * Activate cheat mode in which all completed missions can be replayed.
 */
void GameController::cheatRepeatOrCompleteMission() {
    g_Session.cheatReplayMission();
}

void GameController::cheatWeaponsAndMods() {
    weaponManager().cheatEnableAllWeapons();
    mods().cheatEnableAllMods();
}

void GameController::cheatEquipAllMods() {
    for (uint8_t agent = 0; agent < fs_knl::AgentManager::MAX_AGENT; agent++) {
        fs_knl::Agent *pAgent = agents().agent(agent);
        if (pAgent) {
            pAgent->clearSlots();

            pAgent->addMod(mods().getMod(fs_knl::Mod::MOD_LEGS, fs_knl::Mod::MOD_V3));
            pAgent->addMod(mods().getMod(fs_knl::Mod::MOD_ARMS, fs_knl::Mod::MOD_V3));
            pAgent->addMod(mods().getMod(fs_knl::Mod::MOD_EYES, fs_knl::Mod::MOD_V3));
            pAgent->addMod(mods().getMod(fs_knl::Mod::MOD_BRAIN, fs_knl::Mod::MOD_V3));
            pAgent->addMod(mods().getMod(fs_knl::Mod::MOD_CHEST, fs_knl::Mod::MOD_V3));
            pAgent->addMod(mods().getMod(fs_knl::Mod::MOD_HEART, fs_knl::Mod::MOD_V3));
        }
    }
}

/*!
 * Activate cheat mode in which all missions are playable.
 */
void GameController::cheatAnyMission() {
    g_Session.cheatEnableAllMission();
}

void GameController::cheatResurrectAgents() {
    // TODO: Implement cheatResurrectAgents()
}

void GameController::cheatOwnAllCountries() {
    // TODO: Implement cheatOwnAllCountries()
}

void GameController::cheatAccelerateTime() {
    g_Session.currentTime().cheatAccelerateTime();
}

void GameController::cheatFemaleRecruits() {
    agents().reset(true);

    for (uint8_t i = 0; i < fs_knl::Squad::kMaxSlot; i++)
        agents().setSquadMember(i, agents().agent(i));
}

void GameController::cheatEquipFancyWeapons() {
    for (uint8_t i = 0; i < fs_knl::AgentManager::MAX_AGENT; i++) {
        if (agents().agent(i)) {
        agents().agent(i)->destroyAllWeapons();
#ifdef _DEBUG
        agents().agent(i)->addWeapon(
            fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Minigun)));
        agents().agent(i)->addWeapon(
            fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::TimeBomb)));
        agents().agent(i)->addWeapon(
            fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::GaussGun)));
        agents().agent(i)->addWeapon(
            fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Flamer)));
        agents().agent(i)->addWeapon(
            fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Uzi)));
        agents().agent(i)->addWeapon(
            fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Persuadatron)));
        agents().agent(i)->addWeapon(
            fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::EnergyShield)));
        agents().agent(i)->addWeapon(
            fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Shotgun)));
#else
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Minigun)));
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Minigun)));
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Persuadatron)));
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::TimeBomb)));
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::EnergyShield)));
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::EnergyShield)));
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Laser)));
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Laser)));
#endif
        }
    }
}

