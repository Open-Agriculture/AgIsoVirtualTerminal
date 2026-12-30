# Building AgIsoVirtualTerminal

This project is compiled with CMake and your favorite C++17 compiler.

## Dependencies

Make sure you have `git` installed on your system.
You can follow the instructions [here](https://git-scm.com/book/en/v2/Getting-Started-Installing-Git) to install it. Then, follow the instructions below to install the dependencies for your platform.

Ubuntu / Debian:
```
sudo apt update
sudo apt install libasound2-dev libjack-jackd2-dev ladspa-sdk libcurl4-openssl-dev libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libxi-dev libglu1-mesa-dev mesa-common-dev build-essential cmake pkg-config
```

Fedora:
```
sudo dnf install gcc-c++ make cmake ninja-build libX11-devel libXcomposite-devel libXcursor-devel libXext-devel libXinerama-devel libXrandr-devel libXrender-devel alsa-lib-devel jack-audio-connection-kit-devel freetype-devel fontconfig-devel mesa-libGL-devel libcurl-devel
```

macOS:

If you don't have Brew installed, you'll probably want to install it to make acquiring CMake easier. You can find instructions [here](https://brew.sh/).

```
xcode-select --install
brew install cmake
```

Windows:

On Windows, if you don't have Visual Studio 2022 or newer installed, you will need to download and install the [Build Tools for Visual Studio](https://visualstudio.microsoft.com/downloads/).

Only 64 bit builds are supported on Windows.

## A note about CMake Versions

CMake 3.22 or higher is required! Ubuntu 22.04 and newer have it. If your version is too old, download the latest one [here](https://cmake.org/download/).

## Building

Generally, to build the project you'll need to clone the repository and run CMake.

```
git clone https://github.com/Open-Agriculture/AgIsoVirtualTerminal.git
cd AgIsoVirtualTerminal
cmake -S . -B build -Wno-dev
cmake --build build
```

The program ends up under `build/AgISOVirtualTerminal_artefacts/`.

## Building for Android

You'll need JDK 17 and the Android SDK with its CMake 3.31.6 package. Set `JAVA_HOME` and `ANDROID_HOME` to them, then run:

```
cd android
./gradlew assembleRelease
```

The APK ends up under `android/build/outputs/apk/release/`. It is signed with a debug key that differs per computer, so uninstall a copy that was built somewhere else first.

## Running the unit tests

The unit tests cover the JUCE-free VT core in `core/`.

```
cmake -S . -B build -DAGISOVT_BUILD_TESTS=ON -Wno-dev
cmake --build build --target agisovt_tests
ctest --test-dir build --output-on-failure
```

## Building vt-render

`vt-render` is a developer tool that renders object pools to PNG files with the VT's own drawing code, for example to compare how `main` and a pull request draw a pool. The [releases page](https://github.com/Open-Agriculture/AgIsoVirtualTerminal/releases) has a Windows build of it. See [tools/vt-render](tools/vt-render/README.md).

## Creating a Windows Installer

This project supports automatic creation of a Windows installer.

Creating a Windows installer requires the nullsoft scriptable install system (NSIS) to be installed on your system. You can download it [here](https://nsis.sourceforge.io/Download).

Using the visual studio developer command prompt or developer powershell, run the following commands from the root of the repository:

```
cmake -S . -B build -Wno-dev
cmake --build build --target package --config Release
```

This will generate a .exe installer in the build directory.

## Creating a Linux .deb package

Creating a .deb package is somewhat easier than creating a Windows installer, but keep in mind that the package will only work on Debian-based systems, and is built for the version you create it on.
For example, a package created on Ubuntu 24.04 may not work on Ubuntu 22.04.

```
cmake -S . -B build -Wno-dev
cmake --build build
cd build
cpack -G DEB
sudo dpkg -i AgISOVirtualTerminal-<version>-Linux.deb
```

You can uninstall the package with `sudo apt remove agisovirtualterminal`.

## Creating a macOS .dmg package

```
cmake -S . -B build -Wno-dev
cmake --build build --target package --config Release
```
