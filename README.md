# Extra Teams (native code)

Source of the native plugin in the Swofty Launcher addons **Extra Teams 2026: Konnersport** (`twilight.extra-teams-2026`)
and **Extra Teams 2025: Konnersport / APXGP** (`twilight.extra-teams-2025`) for F1 25. The addons' database and asset
parts add the teams; this plugin does the parts data can't:

- **My Team filter**: when the player drives for My Team in a Grand Prix, the story team (Konnersport, APXGP) is moved out
  of the session's entrant list before any car is built, so the grid fits the world's garages and pit boxes.
- **Menu car livery** (2026 only): the Konnersport car in the Grand Prix / Time Trial team select (focused car and tile),
  the My Team tile and the Driver Career team select spawns in its livery instead of bare.

Two DLLs: `src/extra_teams.cpp` builds `extra_teams_2026.dll` (filter + menu car livery); `src/extra_teams_2025.cpp`
builds `extra_teams_2025.dll` (filter, plus for the "both teams" option: the F1 2026 season pack check with a one-time
warning, and the 2025 Driver Career grid). Each moves only its own teams, so both addons run together.

## How it finds the game code

- The entrant list is reached through Swofty's published `g_Game_Manager` binding and the SDK's entrant record layout.
- The six team select livery sites are Swofty bindings from
  [SwoftyLauncher#1774](https://github.com/Swofty-Developments/SwoftyLauncher/pull/1774). The plugin asks Swofty for
  each site first (`api->resolve`) and falls back to its own byte pattern while a site isn't exported yet. The menu tile
  car spec hook has no Swofty binding and always uses its own pattern.
- Every site is checked before it is patched; on any mismatch that feature switches itself off and logs it (prefix
  `[extra-teams]`), it never patches unknown code.

## Build

LLVM clang for `x86_64-pc-windows-msvc`. Pass the SDK include folder (`packages/sdk/include`) of the
[Swofty Launcher](https://github.com/Swofty-Developments/SwoftyLauncher) repo:

```bash
./build.sh /path/to/SwoftyLauncher/packages/sdk/include          # both DLLs into out/
YEARS=2026 ./build.sh /path/to/SwoftyLauncher/packages/sdk/include  # only extra_teams_2026.dll
```

By Twilight Sparkle. MIT licence.
