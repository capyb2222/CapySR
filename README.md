# CapySR

A server reimplementation written in C++ for a certain anime game with star and rails. Targets the `4.7 beta v4` (`4.6.54`, usually the latest beta).

![Screenshot](aha.png)

## Feature progress

🟢 = Working
🟡 = WIP
🔴 = Not implemented yet

| Module | Status | Notes |
|--------|--------|-------|
| Team formation | 🟢 |  |
| Warp/Gacha | 🟢 | Only standard banner can be shown in beta, though you can change what you pull |
| Open-world scene | 🟢 |  |
| Challenge modes | 🟢 | MoC / PF / AS playable |
| Anomaly Arbitration | 🟢 | Works, but there's still small bugs I don't planned to fix |
| Battle flow | 🟢 |  |
| Techniques | 🟢 |  |
| Shop | 🟡 | Buying works but roll shop is missing |
| Friend system | 🟡 | Applying/deleting missing |
| Quest | 🔴 | Never planned to implement soon |
| Characters and gear | 🟡 | Built in the launcher, in-game leveling/promotion/eidolons/upgrades missing |
| Mail | 🔴 |  |
| Items | 🔴 |  |
| Currency Wars | 🔴 | Not planned for implementation soon |
| Achievements | 🔴 | |

## Prebuilt

Don't want to build it yourself? You can grab the prebuilt from [Releases](https://codeberg.org/CapyTeam/CapySR/releases), and skip to [Running it](#running-it).

## Requirements (C++ tools are heavy, and is complicated to set up so I recommend you to use prebuilt)

1. Visual Studio 2026 Community (or the smaller Build Tools): https://visualstudio.microsoft.com/downloads/
   In the installer, tick "Desktop development with C++". That brings the compiler, the Windows SDK, CMake and Ninja; keep "C++ CMake tools for Windows" ticked, which it is by default.

That's the only thing you need to install yourself, for others, `build.ps1` can get them for you.

## Build

```powershell
.\build.ps1            # to build the server and the launcher
```

Then find the outputs at `build\bin\` (`capysr.exe` and `CapyLauncher.exe`).

## Running it

Supports both `CN` and `OS` client. You can get the latest client here: [CN](https://gofile.io/d/cZx9oACJ) or [OS](https://gofile.io/d/JNCX1jwh). Recommends you use 7z to extract.

### With CapyLauncher

1. Open `CapyLauncher.exe`.
2. Press **Browse** under Game and pick `StarRail.exe` inside your client folder.
3. Press **Play**. It starts the server, copies `launcher.exe` and `hkrpg.dll` into your client folder if needed (Thank you Reversed Rooms), then starts the game. Accept the admin prompt.
4. Log in with any account name and password.

Closing the launcher stops the server and saves your progress. Use **Fresh start** if you want to start over.

### Without the launcher

1. Copy `launcher.exe` and `hkrpg.dll` from launcher folder inside CapySR and paste them inside your client folder (Thank you Reversed Rooms)
2. Start the server: `build\bin\capysr.exe` (`capysr.exe` if you use a prebuilt).
3. Run the `launcher.exe` **as administrator**.
4. Log in with any account name and password.

Delete `data/player.json` to start over from the defaults in `config/config.json` if needed.

## Builds

You can edit your characters in the **Builds** tab of the launcher.

Press **Save** when you're done, then relog in game if you're already in. The supported game version is shown at the top of the Builds tab.

## srtools

The server also supports <https://srtools.neonteam.dev/>!

## Credit
- capyb2222
- Various other server for references.
- [StarRailRes](https://github.com/Mar-7th/StarRailRes) for the icons in the launcher.

## Troubleshooting
- You can create an issue in this repository, but it is not guaranteed I will be there to help.

## Note

If you use code from this project, please credit [capyb22222](https://github.com/capyb22222) somewhere in your project.

## Support

If you like the project, you can support me on [Ko-fi](https://ko-fi.com/capyb2222).
