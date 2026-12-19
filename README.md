# Gridfall

An online 2v2 auto-battler with deckbuilding, built in Unreal Engine 5.9 (C++).
Players build decks of building cards, place buildings that spawn units, and the
units fight across a large map completely on their own.

## Building on Windows

1. Install Unreal Engine 5.9 and Visual Studio 2026 (Game development with C++).
2. Clone this repository with GitHub Desktop to `C:\Dev\Gridfall`.
3. Double-click **Update.bat**. It pulls the latest code, compiles, and opens the editor.
4. In the editor, press **Play**.

## Playing the prototype

- Each match opens on the **deck builder**: pick 20 cards (max 3 copies each) and press Play.
  Your last deck is remembered. See Data/README.md.
- You earn **energy** over time. Your **hand holds 5 cards**, drawn alternately from your
  **unit deck** (buildings, upgrades, tactics) and your **resource deck** (energy cards).
- Click a card to play it. Building cards: click the card, then click inside your blue build area.
- Click one of your buildings to select it, then **U** to upgrade (up to level 3) or **X** to sell.
- Right click cancels. WASD pans, mouse wheel zooms.
- Keys 1-9 pick the card in that hand slot (left to right), same as clicking it.
- Units are fully automatic. A bot plays the orange team with the same rules. Destroy its Core to win.

## Layout

- `Source/Gridfall/Core`   game mode, game/player state, player controller, HUD, card, unit and building data
- `Source/Gridfall/Combat` Cores, buildings, units, effects and the code-built models (`GridfallModel.cpp`)
- `Data/` units, buildings, cards and decks as CSV files (see Data/README.md); reloaded on every Play
- `Tools/CreateAssets.py` creates the shared metal/glow material; `Update.bat` runs it when `Tools/AssetsVersion.txt` changes
- `Source/Gridfall/Bots`   computer players
- `Source/Gridfall/Camera` overhead camera
- `Source/Gridfall/Map`    placeholder blockout of the first map, Fracture Basin
