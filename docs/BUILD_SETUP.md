# Building and installing (Windows)

Step-by-step, from a clean Windows PC to playing. Paths assume the repo is in
`C:\dev\Kenshi-Online-Coop` and Kenshi is the Steam install. Change them if
yours differ.

## 1. Install the tools (once)

1. **Git for Windows** and **Git LFS**: https://git-scm.com and
   https://git-lfs.com. After installing, open a new Command Prompt and run
   `git lfs install` once.
2. **Visual Studio 2022 Build Tools** (free):
   https://visualstudio.microsoft.com/downloads/. Under "Tools for Visual
   Studio", install **Build Tools for Visual Studio 2022**, then tick the
   **"Desktop development with C++"** workload. This provides `MSBuild.exe`.
3. **The Visual C++ 2010 x64 compiler.** KenshiLib only works with this old
   compiler. Use one of these:
   - **Visual Studio 2010** (any edition) if you can find an installer, or
   - **Windows SDK 7.1**, then the **"Microsoft Visual C++ 2010 Service Pack 1
     Compiler Update for the Windows SDK 7.1" (KB2519277)**. Install them in
     that order. If the SDK 7.1 installer fails, uninstall every
     "Microsoft Visual C++ 2010 Redistributable" first, install the SDK and the
     update, then reinstall the 2010 redistributables (x86 and x64).

   You should end up with
   `C:\Program Files (x86)\Microsoft Visual Studio 10.0\VC\bin\amd64\cl.exe`.
   The community guide
   https://github.com/weisspure/re_kenshi-working-solution/blob/main/README.md
   walks through this part with screenshots.
4. **RE_Kenshi** in your Kenshi install: https://www.nexusmods.com/kenshi/mods/847
   (it loads the plugin into the game). Kenshi must be **1.0.65**.

## 2. Get the code and its dependencies

In a Command Prompt:

```bat
cd C:\dev
git clone -b multiplayer-player-list https://github.com/VortexHyperBeast/Kenshi-Online-Coop.git
cd Kenshi-Online-Coop

rem KenshiLib + its libraries. PINNED to commit e75769b (KenshiLib 0.3.0):
rem the newest version moved headers (kenshi/CombatClass.h) and will not build.
git clone https://github.com/BFrizzleFoShizzle/KenshiLib_Examples_deps.git third_party\KenshiLib_deps
cd third_party\KenshiLib_deps
git checkout e75769b
git lfs pull
Setup.bat
cd ..\..

rem ENet 1.3.18 plus our two patches.
git clone -b v1.3.18 https://github.com/lsalzman/enet.git third_party\enet\enet
git apply third_party/enet/patches/0001-enet-c89-for-loops.patch
git apply third_party/enet/patches/0002-enet-socket-hooks.patch
```

`Setup.bat` unpacks Boost and sets the `KENSHILIB_DIR` / `BOOST_INCLUDE_PATH`
environment variables. Close the Command Prompt and open a new one afterwards
so the variables are loaded. If `git apply` complains about a patch, check that
the ENet clone is on tag `v1.3.18`. If it still fails, run the same
`git apply` from inside `third_party\enet\enet` with `-p4` added.

## 3. Build

```bat
cd C:\dev\Kenshi-Online-Coop
scripts\build_plugin.cmd Release
```

Output: `src\plugin\x64\Release\KenshiCoop.dll`. Leave out `Release` to
build the test build, which includes the scenario runner for the automated
harness.

Optional unit tests: `scripts\build_prototest.cmd`, then run the `prototest.exe`
it prints.

Common errors:
- **`cl.exe` exits with -1073741515 / MSB8003.** The 2010 redistributables are
  missing. Reinstall "Visual C++ 2010 Redistributable" x86 and x64.
- **Cannot open `kenshi/CombatClass.h`.** KenshiLib_deps is not on commit
  `e75769b` (step 2).
- **Cannot open `enet/enet.h`.** ENet is not in `third_party\enet\enet`.
- **Cannot open `ammintrin.h`.** The repo ships a fix in
  `third_party\vc10_compat`. Build with the script, not the IDE.

## 4. Install into Kenshi

```bat
scripts\deploy.cmd "C:\Program Files (x86)\Steam\steamapps\common\Kenshi" Release
```

This copies `KenshiCoop.dll`, `RE_Kenshi.json` and `KenshiCoop.mod` into
`<Kenshi>\mods\KenshiCoop\`. Every player needs the **same build**: the
protocol is 56, and older builds are refused. To give friends the build, copy
that `mods\KenshiCoop` folder to the same place in their Kenshi install.

Launch Kenshi through RE_Kenshi and enable **KenshiCoop** in the Mods tab.
`<Kenshi>\RE_Kenshi_log.txt` should mention `KenshiCoop`, and the plugin
writes `<Kenshi>\KenshiCoop_*.log`.

## 5. Play

**2 players (the default):**
1. Both press **F2** in game (it also works at the main menu).
2. Swap Steam IDs with **Copy my Steam ID** and **Paste friend's Steam ID**.
3. The host loads a save that has 2 squads. New Game then
   **Multiplayer (Wanderer x2)** gives you one ready-made. Set **Role: HOST**,
   then **Connection: ONLINE**.
4. The friend sets **Role: JOIN**, then **ONLINE**, from the main menu. The
   host's world is streamed to them automatically.

**3-4 players (experimental):**
1. The host puts `{ "maxPlayers": 4 }` in
   `<Kenshi>\mods\KenshiCoop\coop_config.json`. Create the file if it isn't
   there, or add the line to the existing file. Setting the environment
   variable `KENSHICOOP_MAX_PLAYERS=4` does the same. Friends don't need it.
2. The host's save needs **one squad per player**: the host's squad plus one
   per friend. Make them in game, move some characters in, and save before
   anyone joins. A friend without a squad controls nobody; the log says
   `[squad] WARN` when that happens.
3. The host invites friends one by one from the F2 panel's friend picker. The
   first friend starts the session and the others join it.

**What to send back after a test:** `<Kenshi>\KenshiCoop_*.log` from every
player. Useful lines: `[net] traffic`, `[leave]`, `[research]`, `[squad]`.
