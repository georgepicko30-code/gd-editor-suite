# Editor Suite (Geometry Dash 2.2091 / Geode v6.1.0)

Multi-platform Geode mod adding procedural gameplay generation, themed auto-decoration, automatic free Group ID assignment, trigger rigs, and custom editor keybinds.

## Features
- **Gameplay Generator**: Cube, Wave (45-degree slope corridors), Ship (flight gates & orbs), Dual Portal (mirrored/asymmetric lanes + Single portal exit), and Mixed sequences with Normal/Tight density toggles.
- **Themed Auto-Deco**: Neon, Modern, Core, and Sunset multi-layer glow & trim presets with selectable Base (`C1–C20`) and Glow (`C1–C20`) color channels.
- **Automatic Free Group ID Detection**: Scans all level objects and trigger targets to find the lowest unused Group ID (`1–9999`) for generated structures, trigger rigs, and selected objects.
- **Native Geode v6 Keybinds**:
  - `Alt+E` — Open Editor Suite popup
  - `Alt+G` — Quick Generate Gameplay
  - `Alt+D` — Quick Auto-Deco Selection
  - `Alt+F` — Assign Next Free Group ID to Selection
  - `Alt+S` — Quick Grid Snap Selection

## Building with GitHub Actions
1. Extract this ZIP and push all files to the `main` branch of a GitHub repository.
2. Open the **Actions** tab and wait for **Build Geode Mod** to complete across Windows, macOS, Android, and iOS.
3. Download `editor-suite-geode-mod` from the workflow **Artifacts** section and install the `.geode` file into `Geometry Dash/geode/mods/`.
