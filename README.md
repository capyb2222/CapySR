# CapySR

A server reimplementation written in C++ for a certain anime game with star and rails. Targets the `5.0 beta v2` (`4.8.52`, usually the latest one).

![Screenshot](firefly.png)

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
| Isee's Odyssey | 🟢 |  |
| Shop | 🟡 | Buying works but roll shop is missing |
| Friend system | 🟡 | Applying/deleting missing |
| Quest | 🔴 | Never planned to implement soon |
| Characters and gear | 🟡 | |
| Mail | 🔴 |  |
| Items | 🔴 |  |
| Currency Wars | 🔴 | |
| Achievements | 🔴 | |

## Prebuilt

Don't want to build it yourself? You can grab the prebuilt from [Releases](https://github.com/capyb2222/CapySR/releases), and skip to [Running it](#running-it).

The prebuilt updates itself when you open `CapyLauncher.exe`. Your save, builds and config changes are kept, and it asks first if the update is for a newer game version. Delete `version.json` if you don't want updates.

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

Supports both `CN` and `OS` client, as long as you update your config and have the corresponding client.

| Version | Full Client | Hdiff |
|--------|--------|-------|
| 4.8.51 | [OS](https://gofile.io/d/gv417nDS) |  |
| 4.8.52 |  | [OS](https://transfer.it/t/8QNo9JkwVTyR) (from 4.8.51)|

### With CapyLauncher

1. Open `CapyLauncher.exe`.
2. Press **Browse** under Game and pick `StarRail.exe` inside your client folder.
3. Press **Play**. (Accept the admin prompt if one pop up)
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

If you use code from this project, please credit [capyb2222](https://github.com/capyb2222) somewhere in your project.

## Support

If you like the project, you can support me on [Ko-fi](https://ko-fi.com/capyb2222).
