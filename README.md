# Gridfall

An online 2v2 auto-battler with deckbuilding, built in Unreal Engine 5.9 (C++).
Players build decks of building cards, place buildings that spawn units, and the
units fight across a large map completely on their own.

## Building on Windows

1. Install Unreal Engine 5.9 and Visual Studio 2026 (Game development with C++).
2. Clone this repository (GitHub Desktop is easiest).
3. Double-click `Gridfall.uproject`. When asked to rebuild missing modules, click **Yes**.
4. In the editor, press **Play**.

## Layout

- `Source/Gridfall/Core`   game mode and player controller
- `Source/Gridfall/Camera` overhead camera
- `Source/Gridfall/Map`    placeholder blockout of the first map, Fracture Basin
