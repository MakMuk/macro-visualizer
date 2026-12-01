# Macro Visualizer (Geode mod for Geometry Dash)

Import a macro and get a translucent bar on screen that scrolls toward a white
"now" line. Each bar is a button hold: the **bright left edge is the moment to
press**, and the bar's length is how long to hold. Bars glow while you should be
holding, and fade after they pass. One lane per player/button used by the macro
(P1 on top, P2 below).

This is a practice aid for a human player - it doesn't press anything for you.

## Building the `.geode`

A `.geode` file is a compiled package, so it has to be built against the Geode
SDK. Two ways:

### A) GitHub Actions (no local toolchain)
1. Put this folder in a GitHub repo and push.
2. Open the **Actions** tab -> *Build Geode Mod*. When it finishes, download
   **Build Output** - it contains the `.geode` (Windows, macOS, Android, iOS).

### B) Locally
1. Install the [Geode CLI](https://docs.geode-sdk.org/getting-started/geode-cli)
   and the SDK: `geode sdk install`, then `geode sdk install-binaries`.
   On Windows you also need Visual Studio 2022 with the C++ desktop workload.
2. Run `geode sdk version` and put that version in the `"geode"` field of
   `mod.json` (the build checks that it matches your SDK).
3. Change `yourname` in `mod.json` (`id` and `developer`) to your own name.
4. In this folder run `geode build`. The `.geode` appears in `build/`.
5. Copy it to `<Geometry Dash>/geode/mods/` (or use `geode package install`).

## Using it
1. Start a level, **pause**, and press **Import Macro** (bottom-right).
2. Pick your macro file. A toast confirms what was loaded.
3. Resume. The bar follows the level timer, so it restarts with every attempt.
4. **Clear Macro** removes it. The last macro is auto-loaded next time (setting).

Everything about the bar (size, position, opacity, colours, look-ahead,
timing offset) is in the mod's settings.

## Supported formats

Binary replay files (`.gdr`, `.mhr`, `.xd`, `.zbf`, ...) are **not** supported
yet - if you have one, say which bot made it and a parser can be added.

**JSON** (GDR-style) - see `examples/example.gdr.json`:
```json
{ "framerate": 240,
  "inputs": [ { "frame": 240, "btn": 1, "2p": false, "down": true }, ... ] }
```
A bare top-level array of inputs also works. Alternate key names
(`button`, `p2`/`player2`, `pressed`, `fps`) are accepted.

**Plain text / CSV** - see `examples/example.macro.txt`:
```
fps 240
240, 1
246, 0
1200, 1, 2     # frame, action, player(, button)
```

## Notes / troubleshooting
- Sync uses `PlayLayer::m_gameState.m_levelTime` (seconds), so it's independent
  of display FPS. If your bindings don't have that field, in `MacroBar.cpp`
  replace it with `m_gameState.m_currentProgress / 240.0` (adjust to your TPS).
- If the bars drift or sit early/late, use **Timing Offset (ms)** in settings.
- The macro's frame numbers must use the same tick rate as `framerate`/`fps`
  (or the *Default FPS* setting for text macros).
- Practice mode / start positions can desync the timeline, since it follows the
  level timer rather than the player's x-position.
- This hasn't been compiled by the author of this template; Geode's API shifts
  between major versions (this targets v5: C++23, `async::spawn` file picker).
