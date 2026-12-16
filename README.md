# Continue (Enshrouded mod)

Resume your last world or server from the main menu.

## One ZIP for standalone and Kiln

Download **Continue-1.3.9.zip** from [Releases](https://github.com/Greeneye0/continue-enshrouded/releases/latest). Kiln is optional. Choose one method.

**Standalone** — Close the game and copy `dbgcore.dll` and the `greeneye` folder beside `enshrouded.exe`. Skip the `kiln` folder. Keep existing settings and saves. On Linux or Steam Deck, follow `LINUX.txt`.

**Kiln** — Close the game. In your Kiln profile, choose **Add Mod** and select the unopened ZIP. Keep both entries enabled, even if their names match. Greeneye runs the mod and Kiln provides the controls. Kiln includes the Greeneye runtime by default. If you disabled it, include it again in the runtime installer. Launch through Kiln and check Continue on the main menu. Keep your local `continue.dat` private.

### Switching from standalone to Kiln

Back up `greeneye/continue` outside the game folder and leave the original folder in place. Keep the settings and player data. If moving all your manually installed Greeneye mods, move their standalone Greeneye loader (`dbgcore.dll` on Windows) to the backup before launching. Leave unrelated DLLs alone. If other mods still rely on that loader, check their requirements first. Follow the Kiln steps above and check your settings before cleaning up.

If you already used **Add Mod**, import the universal ZIP into the same profile. Keep both current entries enabled. Removing the Greeneye entry leaves only the controls.

Adds a **Continue** entry above **PLAY** on the main menu. One click resumes whatever you
played last:

- **your own world, offline**: loads it again, offline
- **your own world, hosted** for others: hosts it again, with your hosting settings
- **a server**: rejoins it, password included, with no server list and no password box

Continue uses the character you have selected, so switching characters works as usual.

## First launch

Start or join a game normally once so Continue can remember it. Saved server passwords use Windows per-user encryption. Keep your local save files private.

## Build

With Visual Studio 2022 C++ Build Tools and the Windows SDK installed, run `build.bat`. The loader version is in `bin/loader`.

## Building the optional controls

Run `kiln/build.ps1` with the .NET SDK and Kiln installed to build the optional controls. The standalone build needs neither.
