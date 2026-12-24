<div align="center">

# AgIsoVirtualTerminal 🚜

— <ins>**Ag**</ins>riculture <ins>**ISO**</ins>-11783 <ins>**Virtual Terminal**</ins>

*The experimental free and open-source ISOBUS virtual terminal for everyone - from hobbyists to industry!*

[Issues & Suggestions](https://github.com/Open-Agriculture/AgIsoVirtualTerminal/issues) | [Help translate](https://hosted.weblate.org/engage/agisovirtualterminal/) | [Discussions](https://github.com/Open-Agriculture/AgIsoVirtualTerminal/discussions) | [Discord](https://discord.gg/uU2XMVUD4b) | [Telegram](https://t.me/+kzd4-9Je5bo1ZDg6)

[![Release](https://img.shields.io/github/v/release/Open-Agriculture/AgIsoVirtualTerminal)](https://github.com/Open-Agriculture/AgIsoVirtualTerminal/releases/latest)
[![Last Commit](https://img.shields.io/github/last-commit/Open-Agriculture/AgIsoVirtualTerminal?display_timestamp=committer)](https://github.com/Open-Agriculture/AgIsoVirtualTerminal/commits/main)
[![License](https://img.shields.io/github/license/Open-Agriculture/AgIsoVirtualTerminal)](https://github.com/Open-Agriculture/AgIsoVirtualTerminal/blob/main/LICENSE)
[![Translation status](https://hosted.weblate.org/widget/agisovirtualterminal/svg-badge.svg)](https://hosted.weblate.org/engage/agisovirtualterminal/)

⭐ Using AgIsoVirtualTerminal? [Tell us how in the AgIsoStack++ discussion](https://github.com/Open-Agriculture/AgIsoStack-plus-plus/discussions/1035), and give it a star if it is useful for you!

</div>

## About

This project is a multi-platform, experimental ISO11783-6 virtual terminal server GUI meant for agricultural and forestry equipment.

AgIsoVirtualTerminal is designed to serve as the reference/example implementation of the AgIsoStack++ VT server interface.

The project is written in C++, compiled with CMake, and is based on [AgIsoStack++](https://github.com/Open-Agriculture/AgIsoStack-plus-plus) and the [JUCE](https://github.com/juce-framework/JUCE) GUI framework. This project is in **active development**, and some features may not be completely supported or AEF conformant, but will continue to be improved over time.

It runs on Windows, Linux, and macOS, and there is an experimental Android app.

## Screenshots

<img src="doc/screenshot1.png" width="400" alt="Data mask: a Kverneland sprayer's spraying run screen, with its soft keys on the right"> <img src="doc/screenshot2.png" width="400" alt="Alarm mask: the AgIsoStack++ seeder example raising its Machine Speed Not Detected alarm">

## Project Status

### Supported

- **ISOBUS:** address claiming, TP, ETP, the diagnostic protocol, most relevant VT server CAN messages, pointing events, and the screen capture command/response
- **Object pools:** most objects up to version 6, except the ones listed under "Not supported yet". Implements can store their object pool on the VT, so it doesn't have to be uploaded again on every start. The VT shows a warning when an object pool is rejected or its transfer stops.
- **Masks:** data masks, alarm masks, and soft key masks
- **Keys and buttons:** key objects and buttons, including latching buttons
- **Inputs:** numbers, Booleans, strings, and lists
- **Outputs:** numbers, strings, lists, linear bar graphs (without tick marks), arched bar graphs, and meters
- **Graphics:** rectangles, ellipses, polygons, lines, picture graphics (with and without run-length encoding), and colour maps
- **Sound:** the alarm mask beeps, and the tones an implement plays with Control Audio Signal
- **Layout:** containers and object pointers
- **Macros:** most common macro and extended macro functionality
- **Working sets:** multiple simultaneous VT clients, and switching between them
- **Application:** logging, showing the active trouble codes of other devices, and checking for a newer release

### Not supported yet

- **Loaded but not shown:** window masks, key groups, Aux N/O, graphic data, scaled graphics, graphics contexts, and object label reference lists. A pool that contains them still loads.
- **Not loaded:** animations, external object definitions, external reference NAMEs, external object pointers, and colour palettes. The VT rejects an object pool that contains any of these, so that implement can't be used.
- **Commands:** Select Active Working Set and Auxiliary Capabilities are answered with "unsupported VT function" when the VT reports version 5 or later, and are ignored otherwise. Lock/Unlock Mask, Graphics Context, Change Object Label, and Preferred Assignment are answered, but don't change what the VT shows or does yet.
- **Other:** TAN, and OpenGL rendering (only software rendering is supported, though JUCE's software rendering is very RAM efficient compared to GL). Probably more things, to be honest.

## Download

If you don't want to compile the software yourself or contribute code to this project, the [releases page](https://github.com/Open-Agriculture/AgIsoVirtualTerminal/releases) has Windows installers, macOS .dmg files, an Ubuntu .deb package, and a Linux AppImage which you can use to easily run this software. The .deb is for x86-64 Ubuntu 22.04 and newer. The AppImage runs on Fedora and most other x86-64 distros, make it executable with `chmod +x` and run it. The macOS .dmg needs macOS 11 (Big Sur) or newer, on Apple Silicon or Intel. There is also an experimental Android .apk for 64-bit ARM devices with Android 7 or newer.

The application checks GitHub for newer releases on launch, so you'll know when there is a new one. You can skip a single version in the update dialog, or turn the check off with "About > Check for Updates on launch".

## Getting Started

1. Connect your CAN adapter. Supported adapters are:
   - Windows: PEAK PCAN-USB, InnoMaker USB2CAN, TouCAN, SysTec, candleLight / gs_usb, Kvaser (needs the [Kvaser driver](https://www.kvaser.com/download/), which installs CANlib), and CSS Electronics [CANsub](https://www.csselectronics.com/products/can-fd-usb-interface-ethernet-cansub-2) (USB or Ethernet)
   - Linux: any SocketCAN interface
   - macOS: PEAK PCAN-USB, which needs the PCBUSB library (see [Troubleshooting](#troubleshooting))
   - Android: a candleLight / gs_usb adapter over USB. The adapter needs candleLight firmware; ones that come with slcan, like the CANable 2.0, aren't found. A USB-C adapter connects with a USB-C cable; to charge the phone meanwhile, use a USB-C OTG adapter that passes charging through. Plugging the adapter in opens the VT; pick it with "Always", and from then on it opens without asking and gets the USB permission with it.
   - All of them: a Proemion CANlink over WiFi, and an Axiomatic AX141150 over Bluetooth
2. Pick your driver in "Configure > Configure CAN Hardware". If the adapters are listed there, pick yours too (Refresh lists one plugged in later). The VT finds that adapter again at every Start, and stays stopped with an alert when it isn't connected.
   - Windows: PEAK PCAN, candleLight, Kvaser and CANsub adapters are listed. Kvaser also lists its virtual channels, for testing without hardware. With no adapter picked, the VT opens the first Kvaser device, or the first CANsub channel, it finds.
   - Linux: the SocketCAN interfaces are listed with their driver, like `can0 (mcp251x)`. A USB adapter is found again at Start even when it comes back as another interface, like `can1` as `can3`. The VT doesn't bring the interface up, so do that first, for example with `sudo ip link set can0 up type can bitrate 250000`.
   - Proemion CANlink: enter its IP address, with `:port` if it isn't the default 30000.
   - Axiomatic AX141150: pair it in the Bluetooth settings first, then pick it from the list. On Linux, it is listed once it has a serial port, for example from `sudo rfcomm bind 0 <Bluetooth address>`.
3. Start the VT with "Control > Start/Stop". Tick "Control > Auto-Start VT on launch" to have it start by itself next time. If the adapter drops out while the VT is running, the VT reconnects by itself once it is back.

Each implement shows up in the column on the left once it has uploaded its object pool. If more than one is connected, click one to show it.

### Using the VT

- Number inputs open an on-screen keypad, so the VT can be used on a touchscreen.
- If an implement has more soft keys than the VT has room for, use the page buttons below the soft keys to switch between them.
- "Configure > ACK button" can show a dedicated ACK button while an alarm mask is active, and sets a keyboard key that acknowledges alarms.
- "Configure > Reported Hardware Capabilities" sets the data mask size, the soft key size, and the number of soft key columns and rows that the VT reports to implements.
- "Control > Fit masks to window" scales the data and soft key masks to fill the window.
- "Control > Scale pools to data mask size" scales object pools that were drawn for a different data mask size to the one the VT reports.
- "Control > Frame the first input field" helps with object pools where it is hard to see what can be edited.
- "Control > Always on top" keeps the VT in front of other windows, and "Control > Collapse" hides it behind a small button. With "Control > Restore on alarm", an alarm mask brings it back. These three are not on Android.
- "Troubleshooting > Diagnostics" shows the active trouble codes of the devices on the bus.
- The VT's own menus and dialogs follow the language code in "Configure > Language Command". Languages without a translation are shown in English. A new install takes its language and units from the tractor ECU, if it has them.

### Translations

<a href="https://hosted.weblate.org/engage/agisovirtualterminal/"><img src="https://hosted.weblate.org/widget/agisovirtualterminal/open-graph.png" alt="Translation status"></a>

The VT's menus and dialogs can be translated on [Weblate](https://hosted.weblate.org/engage/agisovirtualterminal/), no coding needed. Sign in, pick your language, and translate or review the texts.

[![Translation status](https://hosted.weblate.org/widget/agisovirtualterminal/multi-auto.svg)](https://hosted.weblate.org/engage/agisovirtualterminal/)

The translations are kept in `translations/`. `en.json` lists every string to translate. After adding or changing a string in `TRANS()`, run `python tools/translations/extract_strings.py` to update it.

### Command line options

- `--vt-number=N` sets which VT this is on the bus, from 1 to 32. Use it to run more than one VT on the same bus.
- `--screen-capture-dir=PATH` sets where screen captures are saved.

### Where files are kept

Settings, logs, and stored object pools are kept in an `Open-Agriculture` folder:

- Windows: `%APPDATA%\Open-Agriculture`
- Linux: `~/.config/Open-Agriculture` (or `$XDG_CONFIG_HOME/Open-Agriculture` if that is set)
- macOS: `~/Library/Open-Agriculture`
- Android: the app's private storage, which a file manager can't open

It holds:

- `vt_settings.xml`: your settings
- `AgISOVirtualTerminalLog_*.txt`: the log, one file per session. Logs older than 14 days are deleted when the VT starts.
- `CANLog_*.asc`: CAN traffic logs, written only when turned on in "Configure > Logging". Logs older than 3 days are deleted when the VT starts.
- `iso_data/`: the object pools implements stored on the VT, in one folder per implement, named after its NAME
- `screen captures/`: screen captures, unless `--screen-capture-dir` says otherwise

## Compilation

This project is compiled with CMake and your favorite C++17 compiler.

### Dependencies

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

### A note about CMake Versions

CMake 3.22 or higher is required! Ubuntu 22.04 and newer have it. If your version is too old, download the latest one [here](https://cmake.org/download/).

### Building

Generally, to build the project you'll need to clone the repository and run CMake.

```
git clone https://github.com/Open-Agriculture/AgIsoVirtualTerminal.git
cd AgIsoVirtualTerminal
cmake -S . -B build -Wno-dev
cmake --build build
```

The program ends up under `build/AgISOVirtualTerminal_artefacts/`.

### Building for Android

You'll need JDK 17 and the Android SDK with its CMake 3.31.6 package. Set `JAVA_HOME` and `ANDROID_HOME` to them, then run:

```
cd android
./gradlew assembleRelease
```

The APK ends up under `android/build/outputs/apk/release/`. It is signed with a debug key that differs per computer, so uninstall a copy that was built somewhere else first.

### Running the unit tests

The unit tests cover the JUCE-free VT core in `core/`.

```
cmake -S . -B build -DAGISOVT_BUILD_TESTS=ON -Wno-dev
cmake --build build --target agisovt_tests
ctest --test-dir build --output-on-failure
```

### Building vt-render

`vt-render` is a developer tool that renders object pools to PNG files with the VT's own drawing code, for example to compare how `main` and a pull request draw a pool. The [releases page](https://github.com/Open-Agriculture/AgIsoVirtualTerminal/releases) has a Windows build of it. See [tools/vt-render](tools/vt-render/README.md).

### Creating a Windows Installer

This project supports automatic creation of a Windows installer.

Creating a Windows installer requires the nullsoft scriptable install system (NSIS) to be installed on your system. You can download it [here](https://nsis.sourceforge.io/Download).

Using the visual studio developer command prompt or developer powershell, run the following commands from the root of the repository:

```
cmake -S . -B build -Wno-dev
cmake --build build --target package --config Release
```

This will generate a .exe installer in the build directory.

### Creating a Linux .deb package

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

### Creating a macOS .dmg package

```
cmake -S . -B build -Wno-dev
cmake --build build --target package --config Release
```

## Troubleshooting

* On macOS, the PCAN driver library (`libPCBUSB`) is not included.
Download the PCBUSB library from [mac-can](https://mac-can.com/) and install it as described in its README. Its version has to match the one AgIsoStack++ links against, currently 0.12 (`libPCBUSB.0.12.dylib`). On macOS 15 and newer, also add the library path to the application's rpath:
`install_name_tool -add_rpath /usr/local/lib/ /Applications/AgISOVirtualTerminal.app/Contents/MacOS/AgISOVirtualTerminal`
On the first start, macOS may warn that `libPCBUSB` could be malware. Allow it in System Settings > Privacy & Security, then restart AgIsoVirtualTerminal.

If you find something that doesn't work, please open an issue on GitHub. Seriously. We want to know about it. Our goal is to make this application completely conformant to the VT standard, so finding issues will help accelerate that process.

If you open an issue, we need the object pool of the working set you were using, plus all logging output from the program to fix it! "Troubleshooting > Generate Diagnostic Package" collects the logs, settings, and stored object pools into a .zip file you can attach to the issue. On Android, that file can't be taken out of the app yet, so tell us what you can in the issue.

### Licenses

AgIsoVirtualTerminal is licensed under the [GPL v3.0](LICENSE). You may use, change and distribute it, even commercially, but you may not distribute closed source software that includes it or links to it. The source code of each release is on the [releases page](https://github.com/Open-Agriculture/AgIsoVirtualTerminal/releases). The application also contains:

| Component | License |
| --- | --- |
| [AgIsoStack++](https://github.com/Open-Agriculture/AgIsoStack-plus-plus) | [MIT](https://github.com/Open-Agriculture/AgIsoStack-plus-plus/blob/main/LICENSE) |
| [JUCE](https://github.com/juce-framework/JUCE) | [AGPL v3.0 or the commercial JUCE license](https://github.com/juce-framework/JUCE/blob/master/LICENSE.md) |
| [cmake-git-version-tracking](https://github.com/martonmiklos/cmake-git-version-tracking) | [MIT](https://github.com/martonmiklos/cmake-git-version-tracking/blob/master/LICENSE) |
| [Tutf8e](https://github.com/nigels-com/tutf8e) (character tables) | [MIT](https://github.com/nigels-com/tutf8e/blob/master/LICENSE) |
| [libc++](https://libcxx.llvm.org/) (Android only) | [Apache 2.0 with LLVM exceptions](https://llvm.org/LICENSE.txt) |

JUCE includes other libraries, such as HarfBuzz, libpng and FLAC. They are listed with their licenses in its [JUCE.spdx.json](https://github.com/juce-framework/JUCE/blob/master/JUCE.spdx.json).

The Windows installer also includes the CAN driver libraries of PEAK-System ([license agreement](https://www.peak-system.com/support/eula/)), SYS TEC, InnoMaker, and TouCAN, which come under their makers' own terms. The InnoMaker one contains [libusb](https://github.com/libusb/libusb), which is licensed under the [LGPL v2.1 or later](https://github.com/libusb/libusb/blob/master/COPYING).

This software is based in part on the work of the Independent JPEG Group.

### Disclaimers

If you wish to sponsor development of this software, please contact us in the discord or telegram channels.

This project is not associated with the Agricultural Industry Electronics Foundation (AEF) in any way. 

This project is not associated with the International Organization for Standardization (ISO) in any way.

Don't ask us to share the ISO standards with you. We can't. You have to buy them from ISO. We don't have the right to share them with you.

This software was not created to compete with any commercial or open-source software. It was created to help hobbyists and professionals alike learn about and experiment with ISOBUS.
