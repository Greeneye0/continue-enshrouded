# Continue (Enshrouded mod)

Adds a **Continue** entry above **PLAY** on the main menu. One click resumes whatever you
played last:

- **your own world, offline**: loads it again, offline
- **your own world, hosted** for others: hosts it again, with your hosting settings
- **a server**: rejoins it, password included, with no server list and no password box

Continue uses the character you have selected, so switching characters works as usual.

## Install

Close Enshrouded and extract the standalone ZIP beside `enshrouded.exe`. Keep the greeneye folder structure intact. Start or join a game normally once so Continue can remember it. Saved server passwords use Windows per-user encryption. Keep your local save files private.

## Build

With Visual Studio 2022 C++ Build Tools and the Windows SDK installed, run `build.bat`. The loader version is in `bin/loader`.

## Optional Kiln download

Use the standard ZIP for a standalone install. For Kiln, import the Kiln ZIP with the Greeneye runtime installed and enable both entries on the client. Choose one installation method.

Run `kiln/build.ps1` with the .NET SDK and Kiln installed to build the optional controls. The standalone build needs neither.
