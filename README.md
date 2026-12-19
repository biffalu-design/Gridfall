# Gridfall

An online 2v2 auto-battler with deckbuilding, built in Unreal Engine 5.9 (C++).
Players build decks of building cards, place buildings that spawn units, and the
units fight across a large map completely on their own.

## Building on Windows

1. Install Unreal Engine 5.9 and Visual Studio 2026 (Game development with C++).
2. Clone this repository with GitHub Desktop to `C:\Dev\Gridfall`.
3. Double-click **Update.bat**. It pulls the latest code, compiles, and opens the editor.
4. In the editor, press **Play**.
5. To make a stand-alone copy of the game, close the editor and double-click **Package.bat**.
   It builds, cooks and packages everything into `Package\Windows` (run `Gridfall.exe` there;
   zip that folder to share it). `Package.bat shipping` makes a Shipping build.

## Playing the prototype

- Each match opens on the **deck builder**: a 20-card unit deck and a 12-card support deck
  (max 3 copies each), then Play. Your last decks are remembered. See Data/README.md.
- You earn **energy** over time. Your **hand holds 5 cards**, drawn alternately from your
  **unit deck** (left pile) and your **support deck** (right pile: defenses, spells, upgrades, economy).
- Bars over units show health (green to red), shield (blue) and armor (yellow); Combat.csv `HealthBars`.
- The minimap (bottom right) shows what your team can see; click it to move the camera.
- Click a card to play it. Building cards: click the card, then click inside your blue build area.
- Click one of your buildings to select it, then **U** to upgrade (up to level 3) or **X** to sell.
- Right click cancels. WASD, the arrow keys or the mouse at the screen edge pan; the mouse wheel zooms; Home jumps to your base.
- Each match starts on the **main menu**: Play (your last deck), Deck builder, Sandbox, Watch bots, Settings, Quit.
- **Esc** (or **F10** in the editor, where Esc stops Play) opens the pause menu: Resume, Settings, Quit to main menu, Quit game.
- **Settings**: window mode, resolution, graphics quality, VSync, frame rate limit, edge scrolling, camera speed, volume.
- Keys 1-9 pick the card in that hand slot (left to right), same as clicking it.
- Units are fully automatic. Bots play with the same rules. Destroy the enemy Core to win.
- Bot difficulty (Easy / Normal / Hard) is picked in the deck builder. **Watch bots** there lets a bot
  take your seat so you can watch 2 bots vs 2 bots with the whole map visible.
- Neutral camps in the side lanes show their name and reward above them, and a countdown while destroyed.
  The minimap shows the fog (left lane) and acid rain (right lane) zones, which lower accuracy.
- When a match ends you get a stats screen (energy, cards, units made/lost, kills, damage), also
  saved to `Saved/Gridfall/MatchStats`. Esc quits.
- Placeholder **sounds** for weapons, explosions, spells and the interface (Data/Sounds.csv; WAVs in `Sounds/`).
- Sandbox **balance test**: "Your unit vs all" or "All vs all" runs equal-energy fights at 4x speed
  and writes `Saved/Gridfall/BalanceSummary.csv` (win rate per unit) and `BalanceResults.csv` (every fight).

## Layout

- `Source/Gridfall/Core`   game mode, game/player state, player controller, HUD, card, unit and building data
- `Source/Gridfall/Combat` Cores, buildings, units, effects and the code-built models (`GridfallModel.cpp`)
- `Data/` units, buildings, cards and decks as CSV files (see Data/README.md); reloaded on every Play
- `Tools/CreateAssets.py` creates the shared metal/glow material; `Update.bat` runs it when `Tools/AssetsVersion.txt` changes
- `Source/Gridfall/Bots`   computer players
- `Source/Gridfall/Camera` overhead camera
- `Source/Gridfall/Map`    placeholder blockout of the first map, Fracture Basin
