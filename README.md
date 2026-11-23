# VTX

**Virtual Terrain Explorer: a procedural universe generator and renderer.**

VTX generates a universe of galaxies, star systems, planets and moons, then lets you fly from deep space down to a planet's surface. Scenes are built almost entirely from procedural techniques, so detail keeps increasing as you get closer.

![Volumetric clouds over a rocky lake](Images/volumetric-clouds-lake.jpg)

| | |
|:---:|:---:|
| ![A ringed planet rising over a moon's surface](Images/ringed-planet-rise.jpg) | ![A shoreline with rocks and plants](Images/rocky-shoreline.jpg) |
| ![Spiral galaxy](Images/Galaxies/Spiral6.jpg) | ![Pine forest with rocks](Images/pines-rocks.jpg) |

More screenshots are in the [Images](Images) directory.

## Features

- **Objects:** galaxies, nebulae, stars, planets, moons, rings and asteroids
- **Deep space:** ray-marched volumetric galaxies (spiral, barred, elliptical and more) with dust lanes and star nurseries, generated as variants of saved examples; a matching night sky with the Milky Way and individual stars from any planet inside a galaxy; optional diffraction spikes on bright stars
- **Terrain:** multiple layers, craters, erosion, oceans and snow
- **Surface detail:** 3D rocks, plants and sprites
- **Atmosphere:** sky, haze, fog, and 2D, 3D and ray-marched volumetric clouds
- **Lighting:** shadows, eclipses, water reflections and HDR
- **Scene editing:** a graphical editor, or a text-based scene language you can edit by hand

VTX is written in C++ using OpenGL and GLSL for graphics and wxWidgets for the UI.

## Getting started

### Requirements

- Memory: 8 GB or more
- Graphics: NVIDIA GTX 980 or better (Intel integrated graphics will not work)
- Operating system: Windows 10 or 11 (64-bit); the Linux build was tested on Ubuntu 18.04

### Run VTX

**Windows:** download the latest release from the [Releases page](https://github.com/dwsindorf/VTX/releases):

- **VTX-win64-*version*-setup.exe** installs VTX for the current user (no administrator rights needed) into *%LOCALAPPDATA%\Programs\VTX*, adds it to the Start menu, and puts the two manuals (PDFs) on the desktop. **VTX Folder** in the Start menu opens the install folder. Running a newer setup upgrades VTX in place; it replaces the example scenes, keeping a copy of any you changed in *Saves\Previous*.
- **VTX-win64-*version*.zip** is the same program without an installer. Unzip it into a folder you can write to (not *C:\Program Files*) and run **VTX.bat**.

**Linux:** run the Linux build from a clone of this repository:

```sh
git clone https://github.com/dwsindorf/VTX
cd VTX/bin
./vtx-last     # reopens your last session, if there is one
```

The [User Manual](Docs/VTX-User-Manual.odt) explains how to use VTX, and the [Theory of Operation](Docs/VTX-Theory-of-Operation.odt) explains how it works. Both are included as PDFs in the Windows download.

You should see the startup window:

![VTX startup window](Resources/Screenshots/VTX-Startup-window.jpg)

### Open an example scene

The quickest way to see what VTX can do is to open one of the example scenes in the *Saves* folder:

1. Choose **File > Open** (or the **Open** toolbar button).
2. Pick a scene, for example **alpine.spx** (mountains and a lake), **earth-surface.spx**, **saturn.spx** or **SolSystem.spx**, and press **Open**. VTX builds the scene, which can take a few seconds.
3. Move around with the mouse and keyboard (the **Key Help** toolbar button lists the keys), or open the **Properties** dialog (**Tab**) to change the scene.

To keep your changes, use **File > Save** and give the scene a new name, so that a later upgrade doesn't replace it. VTX reopens your last session the next time it starts.

### Visit a new star system

1. Select a star in the star field and press **Go to Orbit** in the toolbar.

   ![Selecting a star](Resources/Screenshots/select-star-and-go-to-orbit.jpg)

2. Open the Scene Tree dialog.

   ![A new star system](Resources/Screenshots/new-star-system-view.jpg)

3. Select an object in the system to view it.

   ![Setting the view in the Scene Tree dialog](Resources/Screenshots/scenetree-dialog-set-view.jpg)

4. View or edit the selected object.

   ![A randomly generated gas giant](Resources/Screenshots/new-random-gas-giant.png)

You can repeat this from any star in the new system.

## Building from source

VTX is built on Windows with Cygwin, its MinGW-w64 cross-compiler and a static build of wxWidgets. [BUILDING.md](BUILDING.md) has the full instructions, including how to package a release.

## License

Copyright © 1996–2026 Dean Sindorf.

VTX is free for noncommercial use: personal projects, hobbies, study, teaching and research. You may use, modify and share it for those purposes, but you may not sell it or use it commercially without written permission. The full terms are the [PolyForm Noncommercial License 1.0.0](LICENSE.md). VTX is provided as is, without warranty.

Some included code and libraries are by other authors and are under their own licenses; see [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
