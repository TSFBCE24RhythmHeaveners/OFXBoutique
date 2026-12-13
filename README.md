> **AI-assisted project.** This codebase was created with [GitHub Copilot](https://github.com/copilot),
> directed, edited and reviewed by a human author. I don't know how to
> code an OpenFX plugin by hand, so I vibe-coded them instead.

## Boutique Plugins
Boutique Plugins (aka BoutiqueFX Plugins) is a collection of wacky [OpenFX](https://github.com/AcademySoftwareFoundation/openfx) plugins for DaVinci Resolve (or any OFX host like VEGAS Pro) - creative effects like offset-and-wrap, sine wave distortions, colour adjustments & more. Several are original and some are ports of effects from video editing software like Kinemaster.

## How To Build

You need CMake 3.16 or later and a C++17 compiler. Clone the repository with its pinned OpenFX SDK submodule:

```sh
git clone --recurse-submodules https://github.com/TSFBCE24RhythmHeaveners/OFXBoutique.git
cd OFXBoutique
```

If you already cloned without submodules, initialize the SDK at the revision recorded by this repository:

```sh
git submodule update --init --recursive
```

Configure the project and build all registered effects:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

To build only one effect, specify its CMake target, for example:

```sh
cmake --build build --config Release --target (EffectName)
```

### Adding another effect

Put each effect's source in its own directory, then register it in the root `CMakeLists.txt` with `add_ofx_plugin`, giving the effect a target name and its source file(s). For example:

```cmake
add_ofx_plugin(MyEffect "${CMAKE_CURRENT_SOURCE_DIR}/myeffect/myeffect.cpp")
```

Use the target name (`MyEffect` in this example) with `--target` to build just that effect. Re-run the CMake configure command after changing `CMakeLists.txt`. Each registered effect is built as an OpenFX bundle under `build/bundles/(EffectName).ofx.bundle`; the platform-specific plugin is under `Contents/Win64`, `Contents/MacOS`, or `Contents/Linux-x86-64`. Copy the bundle into your host application's OpenFX plugin folder to use it. On Windows, run these commands from a Visual Studio Developer Command Prompt or another shell with a supported C++ compiler available.