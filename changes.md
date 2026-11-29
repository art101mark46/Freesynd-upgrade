# FreeSynd project changes

## How the project evolved

- **Native game and artwork.** Built FreeSynd from source and launched PC missions. Added a replacement teal agent for slot 1, with F12 to compare it against the original. F11 opens an in-mission reference view for unarmed idle and walk frames in eight directions.
- **Modern displays.** The window resizes, maximizes, and switches to borderless fullscreen with Alt+Enter. Missions and Map Designer show more terrain in larger windows. The campaign menus keep their original proportions.
- **Camera and radar.** Click or drag the radar to pan. Right-click switches between full-map and close-up views. Ctrl+left-click issues a movement order. The objective and drops from squad deaths or kills are visible. A living agent carrying a scanner reveals the other contacts and loose equipment.
- **Squad controls.** F1–F4 select agents. Shift+F1–F4 adds or removes agents from the selection. Number keys 1–8 select inventory slots, and 0 toggles all agents. **P → Camera controls** rebinds panning keys for the current profile.
- **Squad groups.** Ctrl+Shift+1–4 on the top number row stores the current selection in one of four mission-local groups. Shift+1–4 or a click on a portrait's group badge recalls the surviving members. Recall twice quickly to centre the camera on the group. Switching groups leaves existing orders running.
- **Campaign saves.** Loading restores the saved calendar in the correct order and checks the file before resetting the active campaign. A save replaces its slot only after the new file has been written and closed successfully.
- **Campaign stability.** Years roll over after day 365, late-game rival transfers stop when all eligible territories have moved, and pending tax adjustments survive save and reload. Save format 1.4 adds the tax adjustment field and still reads versions 1.0–1.3.
- **Mission stability.** Releasing the fire button stops the agents who received the original fire command, including after changing groups. Campaign mission loading releases its temporary data and rejects incomplete mission files.
- **Combat and visibility.** Agents hold direct fire when a squadmate blocks the shot. Area damage still applies. Nearby building cover fades for indoor agents, and foreground cover can reveal a faint agent silhouette. The renderer drops off-screen tile columns before drawing and includes an F8 frame, map, and simulation timing overlay.
- **Recon drone.** Buy the drone for 1,000 credits in Equipment. Double-click its inventory slot to deploy or recall it. Single-click to take control or hover and return the camera to the agent. While piloting, use left-click to fly or Ctrl+left-click the radar. The unarmed drone flies for two minutes of active mission time and is lost if its battery runs out. Stowing it recharges the battery in 75% of the time spent airborne.
- **Drone and radar fixes.** Battery charge follows recovered equipment and is retained in campaign saves. Close-up radar follows the piloted drone. Radar checks for a scanner once per frame, and campaign resets reuse the equipment catalogue.
- **Campaign menus.** **Map Preview** opens a larger, pannable briefing map with zoom buttons and mouse-wheel zoom. The modern font uses the classic line widths, and the tax percentage is centred between the adjustment arrows.
- **Menu fonts on Windows, Mac and Linux.** Ctrl+F6 switches between the classic font and the bundled Barlow Semi Condensed font. Place `menu-font.ttf` or `menu-font.otf` next to `user.conf` and restart to use your own font. Menu text keeps the classic layout dimensions.

## Custom corporation logos

- The corporation setup screen offers 20 colours. The selected colour carries through to the logo background and campaign map. Corporation and player names both accept spaces.
- Export each logo as an **RGBA PNG with a transparent background**. A 256 × 256 canvas is recommended. FreeSynd also accepts rectangular PNGs and centres them in the logo area while preserving their proportions. The corporation colour shows through transparent areas. Check that the art still reads at 32 × 32 pixels, the smaller in-game size.
- Put the replacement set in `data/custom/logos/` for packaged builds. Use `logo-00.png` through `logo-39.png`, or a complete set named `Logo-1.png` through `Logo-40.png` with no `Logo-0.png` or `Logo-00.png`. Either sequence fills the same 40 slots in order. In a complete one-based set, `Logo-41.png` is the first extra logo.
- Players can add their own PNGs to a `logos` folder next to their profile configuration file. A matching filename overrides the packaged artwork. Names outside the 40 replacement slots, such as `night-shift.png` or `logo-40.png`, appear as additional choices. Keep those filenames stable so saves can find them.
- Restart FreeSynd after adding artwork, then open the corporation logo selector. Missing slots use the original art when available. Once all 40 replacement PNGs are installed, FreeSynd skips `mlogos.dat`. A saved logo with no available artwork displays a placeholder.

## Map and mission tools

- **Campaign building sources.** In the standalone editor, open **Buildings → Campaign maps** to browse all 50 campaign levels, including locked levels. Pick a territory, select the building footprint and save it to the library. **Back to draft** restores your draft view so you can stamp the building.
- **Duplicate map.** Use **Duplicate map** on a campaign terrain preview to save its full terrain as a new draft. In a custom draft, the **Mission** tab has the same action and includes placements, goals and briefing. Use **Open** to edit the copy. Drafts support up to 128 × 128 tiles so the 128 × 96 campaign terrain fits.
- **Tile picker.** In **Terrain**, Ctrl+left-click a placed tile on the current layer to select it for painting. This works in custom drafts and in-mission Map Design.

- **Campaign terrain.** Deploy into an existing mission and open **Map Design** to inspect or paint terrain in isometric view. **Save map** writes a profile-local layout that FreeSynd loads after a restart.
- **Custom missions.** **Main Menu → Map Designer** opens the **Terrain**, **Placement**, **Mission**, and **Buildings** tabs. Paint tiles, pan, zoom, or switch to a top-down layer view. **Size** sets width and height from 16 to 128 tiles per side. Maps have 12 terrain layers. Use **Undo** for the last map edit and right-click to erase tiles or remove placements.
- **Tile palette and buildings.** Scroll tiles or filter by type or tile ID. Capture a campaign building's terrain by selecting a footprint and reviewing the wireframe and layer range. Name the capture and browse its thumbnail in the library. Preview and stamp the stack into a custom map in one click. A red outline flags overlap or a footprint outside the map. Removing a library slot leaves previously stamped buildings in place.
- **Mission setup.** Place squad starts, multiple randomized civilian areas, guards or enemy agents, and an extraction point. Standard goals include extraction, defeating hostiles, or both. Squad loss fails the mission, with an optional civilian-loss rule.
- **Briefing and alliances.** Enter a title, target description, and briefing. The summary shows goals, failure rules, and missing placements. Guards can be hostile to all, neutral, or allied to either corporation. Random allegiance draws from enabled outcomes once and is shown before deployment.
- **Save and playtest.** **Save as** creates named drafts and **Open** reopens them, including older formats. **Playtest → Deploy** launches the current draft. **End Playtest** returns to editing.
- **Draft and deployment fixes.** Opening or creating a draft starts a fresh Undo history. Overlapping civilian areas now deploy whenever there is a valid set of distinct spawn tiles. Mission teardown releases carried NPC weapons, and palette loads release their temporary buffers.

## Rival Corporation playtest

Copy the [Rival Corporation Demo](examples/mission-Rival%20Corporation%20Demo.txt) next to your profile's `user.conf`, then open **Rival Corporation Demo** from **Map Designer → Open**. It includes two player agents, a rival runner and escort, two guards, a civilian spawn area, and a courier. Choose **Playtest → Deploy**. Move an agent close to the courier and escort them to your extraction point. The AI pursues the same courier and heads to its own exit when it takes control. If a carrier dies, the courier can be recaptured. Rival extraction, courier death, and squad loss cause defeat.

To design a race, enable **Rival Corporation** in the **Mission** tab. In **Placement → Race markers**, set your extraction, rival start, capture target, and rival extraction. Use **Actors** to place your own starts, guards, and any extra enemy agents. Extra enemy agents can take over the race if the rival runner dies.

## Verification and open work

- The campaign, widescreen resizing, radar panning, and basic custom mission flow were exercised in game. A custom extraction mission reached **Mission Complete**. The user also confirmed prefab capture and player-allied guards in play.
- A local resize check covered retained terrain and placements, trimming, and restoration by undo. A culling check across 10,000 sampled viewports retained the same visible columns while reducing candidates from 324,011 to 71,516. Live frame-rate gains and crowded-mission slowdowns still need profiling.
- The Rival Corporation demo is supplied for in-game verification. Both win conditions and recapture after a carrier death need playtesting. This mode is local against AI. Networking and a second human player are future work.
- Campaign maps can be studied in the mission editor. Full import of campaign actors, scripts, and objectives as editable drafts is pending, as are placed light pools and isometric rotation.

## Next

Use the demo to test a player win, a rival win, and a recapture. Then add a repeatable crowded scenario with a building, stairs, and more moving actors. Compare **Frame**, **Map**, and **Sim** with F8 to identify what slows down. Once the local race rules are reliable, reuse them for a host and second client.
