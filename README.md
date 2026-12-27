# Continue (Enshrouded mod)

Resume your last world or server from the main menu.

## One ZIP for standalone and Kiln

Download **Continue-1.3.13.zip** from [Releases](https://github.com/Greeneye0/continue-enshrouded/releases/latest). Kiln is optional. Choose one method.

**Standalone** — Close the game and copy `dbgcore.dll` and the `greeneye` folder beside `enshrouded.exe`. On Linux or Steam Deck, follow `LINUX.txt`.

**Kiln** — Close the game. In your Kiln profile, choose **Add Mod** and select the unopened ZIP. Keep the Greeneye entry enabled to run the mod. Enable the **Continue** companion entry to use Kiln’s controls, or turn off just that entry for the original controls. Kiln includes the Greeneye runtime by default. If you disabled it, include it again in the runtime installer. Launch through Kiln and check Continue on the main menu. Keep your local `continue.dat` private.

### Switching from standalone to Kiln

1. Close Enshrouded. Leave the `greeneye` folder in place so the mod can keep using your settings and player data.
2. On Windows, if you're moving all your Greeneye mods to Kiln, move the standalone Greeneye loader (`dbgcore.dll`) out of the game folder. If another mod still needs it, leave it in place and check that mod's instructions before switching.
3. Follow the Kiln steps above.

**Already using Kiln?** Import the updated ZIP into the same profile with **Add Mod**. Keep Greeneye enabled. Your Kiln settings entry can stay off if you prefer the original controls.

Adds a **Continue** entry above **PLAY** on the main menu. One click resumes whatever you
played last:

- **your own world, offline**: loads it again, offline
- **your own world, hosted** for others: hosts it again, Friends Only or Public as you last did, with your hosting settings
- **a server**: rejoins it, password included, with no server list and no password box

Continue uses the character you have selected, so switching characters works as usual.

## First launch

Start or join a game normally once so Continue can remember it. Saved server passwords use Windows per-user encryption. Keep your local save files private.

## Streaming: hide the server address

To keep your server's IP address off the main menu and the PLAY screen, put this in
`greeneye\continue\continue.ini` (create the file if it isn't there) and restart the game:

```ini
[General]
HideServerAddress=1
```

Only the server's name is shown then. `continue.log` still has the address. With the optional Kiln
settings, use the **Hide Server Address** switch instead.

## Build

With Visual Studio 2022 C++ Build Tools and the Windows SDK installed, run `build.bat`. The loader version is in `bin/loader`.

## Building the optional controls

Run `kiln/build.ps1` with the .NET SDK and Kiln installed to build the optional controls. The standalone build needs neither.
