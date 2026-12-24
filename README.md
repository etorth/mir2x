# mir2x

<a href="https://github.com/etorth/mir2x/actions/workflows/build.yml">
  <img alt="GitHub Actions Build Status"
       src="https://github.com/etorth/mir2x/actions/workflows/build.yml/badge.svg"/>
</a>
<a href="https://scan.coverity.com/projects/etorth-mir2x">
  <img alt="Coverity Scan Build Status"
       src="https://scan.coverity.com/projects/9270/badge.svg"/>
</a>
<a href="https://gitter.im/mir2x/community?utm_source=share-link&utm_medium=link&utm_campaign=share-link">
  <img alt="Gitter chat"
       src="https://badges.gitter.im/org.png"/>
</a>

mir2x is an experimental project that verifies actor-model based parallelism for MMORPG, it contains all need components for game players and developers:

  - client
  - server
  - mapeditor
  - pkgviewer

### Supported platforms

  - Linux
  - Windows
  - Android
  - macOS
  - iOS

### Prebuilt binaries

Each push to the `release` branch publishes a rolling `latest` GitHub release containing Linux, Windows MinGW UCRT64 and macOS (Apple Silicon) install trees, an Android APK (arm64-v8a) and an unsigned iOS `.ipa` (arm64, see the release notes to install it), the full release page is at <https://github.com/etorth/mir2x/releases/tag/latest>.

The macOS binaries require macOS 15 or newer. The iOS app requires the iOS version of the Xcode it was built with, the release notes show it.

### Notes
- This repo uses C++ coroutine to implement actor model, requires compiler to support c++23.
- This repo uses classic v1.45 mir2 as a reference implementation, you can try the original game:
  - Install [win-xp](https://github.com/etorth/winxp-zh) to host and run the game server/client, tested on real machine or virtualbox machine.
  - Install server/client from [mir2-v1.45](https://github.com/etorth/CBWCQ3).
  - Change screen resolution to 16bit mode to run the game.

### Public Server
- Check the tutorial [here](https://github.com/etorth/mir2x/wiki/Host-your-monoserver-on-Oracle-Cloud) for how to run the ```server``` with Oracle Cloud as a public server.
- You can try the public test server ```192.9.241.118``` by
  ```shell
  client --server-ip=192.9.241.118 # not maintained recently
  ```

YouTube links: [1](https://youtu.be/Yz-bGOkDyEQ) [2](https://youtu.be/jl1LPxe2EAA) [3](https://youtu.be/TtGONA83Mb8)

<https://user-images.githubusercontent.com/1754214/162589720-7dd9453b-55e4-4119-a1ee-c879093cf017.mp4>


An IME for SDL fullscreen mode:

<https://user-images.githubusercontent.com/1754214/213572554-785e826c-226d-43fa-a196-ee4f92112db2.mp4>


### Building from source

mir2x uses vcpkg manifest mode for third-party dependencies on 64-bit native Linux, 64-bit MSYS2 UCRT64/MinGW, and Apple Silicon macOS. The helper script clones and bootstraps a local vcpkg checkout in the current working directory, configures the CMake build, builds, and installs.


#### Linux (Ubuntu 26.04)

mir2x is built with GCC 16:

```sh
sudo apt update
sudo apt install -y \
    autoconf autoconf-archive automake \
    build-essential cmake curl \
    g++-16 gcc-16 gawk gettext git libtool ninja-build pkg-config \
    python3 tar unzip \
    libgl1-mesa-dev libglu1-mesa-dev \
    libice-dev libltdl-dev libsm-dev \
    libx11-dev libxcursor-dev libxext-dev libxfixes-dev \
    libxft-dev libxinerama-dev libxrender-dev \
    libasound2-dev libdbus-1-dev libibus-1.0-dev libpulse-dev libudev-dev \
    libxi-dev libxkbcommon-dev libxrandr-dev libxss-dev libxtst-dev
```

Then clone and build:

```sh
git clone https://github.com/etorth/mir2x.git
mkdir b_mir2x && cd b_mir2x
python3 /path/to/mir2x/build.py --c-compiler=gcc-16 --cxx-compiler=g++-16 --parallel=10
```

#### Windows (MSYS2 UCRT64)

Install [MSYS2](https://www.msys2.org/), then from a UCRT64 shell install the toolchain:

```sh
pacman -S --needed \
    mingw-w64-ucrt-x86_64-toolchain \
    mingw-w64-ucrt-x86_64-git \
    mingw-w64-ucrt-x86_64-cmake \
    mingw-w64-ucrt-x86_64-ninja \
    mingw-w64-ucrt-x86_64-pkgconf \
    mingw-w64-ucrt-x86_64-python
```

Then clone and build from the same UCRT64 shell; the helper selects the `x64-mingw-static` vcpkg triplet by default:

```sh
git clone https://github.com/etorth/mir2x.git
make b_mir2x && cd b_mir2x
python3 /path/to/mir2x/build.py --build-dir=/path/to/b_mir2x --parallel=10
```

#### macOS 15+ (Apple Silicon)

Install Xcode Command Line Tools and [Homebrew](https://brew.sh/), then install the build tools:

```sh
xcode-select --install
brew install \
    autoconf autoconf-archive automake cmake gawk \
    gettext libtool ninja pkgconf python
```

On macOS, mir2x and all vcpkg dependencies use Apple `clang`/`clang++` from the active Xcode toolchain and the standard `arm64-osx` triplet. This keeps the C++ standard library consistent across the project and its dependencies; Homebrew GCC is not required.

```sh
git clone https://github.com/etorth/mir2x.git
mkdir b_mir2x && cd b_mir2x
export PATH="$(brew --prefix gettext)/bin:$PATH"
export SDKROOT="$(xcrun --sdk macosx --show-sdk-path)"
export MACOSX_DEPLOYMENT_TARGET=15.0
export CMAKE_GENERATOR=Ninja
python3 /path/to/mir2x/build.py \
    --triplet=arm64-osx \
    --host-triplet=arm64-osx \
    --c-compiler="$(xcrun --sdk macosx --find clang)" \
    --cxx-compiler="$(xcrun --sdk macosx --find clang++)" \
    --parallel=3
```

Use a new build directory or `--fresh` when switching an existing macOS build from GCC to Apple Clang.

#### Android (client and local server, arm64-v8a)

Work in progress: the APK builds, the client doesn't run on a phone yet.

Build on Linux with the Android NDK r30, GCC 16 for the build host, JDK 17, Gradle 8.12+ and the Android SDK packages `platforms;android-35` and `build-tools;35.0.0`. `build.py --android-ndk` builds `libclient.so` (the client, the server core included) with the NDK clang for the vcpkg `arm64-android` triplet (Android 9, API 28), builds `zsdbmaker` for the build host with `--cxx-compiler` to pack the resources, and puts everything the Gradle project needs into `<build-dir>/build/android`:

```sh
mkdir b_mir2x_android && cd b_mir2x_android
python3 /path/to/mir2x/build.py --android-ndk="$ANDROID_NDK" --cxx-compiler=g++-16 --build-type=Release --parallel=10
gradle -p /path/to/mir2x/client/android assembleRelease -Pmir2xAndroidDir="$PWD/build/android" -PndkPath="$ANDROID_NDK"
```

The APK is `client/android/app/build/outputs/apk/release/app-release.apk`, signed with the debug key.

The packed resources are stored uncompressed in the APK as `assets/res/**/*.zsdb`. Android doesn't extract assets on install, so the client reads them through SDL (`ZSDBSDLReader`, the AAssetManager); a `res` directory in the app's internal storage takes precedence over the assets.

When the client can't reach a server it offers to start a local one, as on desktop: the server runs on a thread inside the client, listening on the client's `--server-port` (default 7000), so players in the LAN can join it. It reads the map (`assets/res/map/mapbin.zsdb`, the client's copy) and its scripts (`assets/server/script`) straight from the APK through the AAssetManager, without SDL; its database is `mir2x.db3` in the app's files directory. Its log goes to logcat with the tag `mir2x-server-v0.1`. It keeps running while the app is in the background; closing the app stops it, the players are logged out first.

With CMake 4.5+ and a GCC 15+ `libstdc++.modules.json` on the build host, CMake hands the host's `import std` module to the NDK clang and the vcpkg ports fail at `find_package(Threads)`. CI deletes that file on its throwaway runner (see the `native-android` job in `.github/workflows/build.yml`); on your own machine use CMake 4.4 or a container instead.

#### iOS (client and local server, arm64, unsigned)

Work in progress: CI builds the `.ipa`, it isn't tested on a device yet.

Build on macOS with Xcode and the Homebrew tools from the macOS section. `build.py --ios` builds the client (the server core included) with Xcode's clang for the vcpkg `arm64-ios` triplet, builds `zsdbmaker` for the build host with `--cxx-compiler` to pack the resources into the app bundle, and zips the bundle into `<build-dir>/build/ios/mir2x.ipa`. It ignores `SDKROOT`, `CC` and `CXX` from the environment, they would replace the iOS SDK and compiler. The triplet sets no minimum iOS version, so clang builds the ports for the iOS version of Xcode's iOS SDK, and the client uses the same minimum (`xcrun --sdk iphoneos --show-sdk-version`):

```sh
mkdir b_mir2x_ios && cd b_mir2x_ios
export PATH="$(brew --prefix gettext)/bin:$PATH"
export CMAKE_GENERATOR=Ninja
python3 /path/to/mir2x/build.py --ios --cxx-compiler="$(xcrun --sdk macosx --find clang++)" --build-type=Release --parallel=3
```

The `.ipa` is not signed, nobody needs a paid Apple developer account: every user signs it with their own Apple ID when sideloading it with [Sideloadly](https://sideloadly.io) or [AltStore](https://altstore.io). The `latest` release notes have the install steps. With a free Apple ID the app has to be sideloaded again every 7 days.

The client starts in the app bundle, so it reads `res` there as on the desktop. The bundle is read-only, the log goes to the app's Documents directory, shown in the Files app as On My iPhone → mir2x.

When the client can't reach a server it offers to start a local one, as on desktop: the server runs on a thread inside the client, listening on the client's `--server-port` (default 7000), so players in the LAN can join it. iOS apps can't start other processes, so this is the only way to run the server on iOS. It reads the map (`res/map/mapbin.zsdb`, the client's copy) and its scripts (`server/script`) from the app bundle; its database is `mir2x.db3` in the app's Application Support directory and its log goes to Documents next to the client's. iOS suspends an app soon after it goes to the background, the server pauses with it till the app comes back; closing the app stops it, the players are logged out first.

#### Helper script options

Builds are incremental by default: rerunning the same command keeps `<build-dir>/build`, including CMake object files, `vcpkg_installed`, and the default assets clone. Use `--fresh` only when you want a real clean build: it deletes `<build-dir>/build`, including `vcpkg_installed` and `<build-dir>/build/assets/mir2x_assets`, so vcpkg dependencies are reinstalled/rebuilt and the default assets are cloned again.

Install-time client/server resource packing always runs. If `--assets-path` is omitted, the CMake build clones `https://github.com/etorth/mir2x_assets.git` to `<build-dir>/build/assets/mir2x_assets` during the build stage. To use an existing assets checkout, pass:

```sh
/path/to/mir2x/build.py [options] --assets-path=/path/to/mir2x_assets
```

Other useful options:

- `--c-compiler=<cc> --cxx-compiler=<cxx>` selects a compiler for both vcpkg ports and mir2x targets (enables `VCPKG_CHAINLOAD_TOOLCHAIN_FILE` internally).
- `--parallel=<N>` controls build parallelism.
- `--verbose` shows detailed CMake/vcpkg command output.
### First time run
To start the monoserver, find a linux machine to host the server, I tried to host it on ```Oracle Cloud Infrastructure```, it works perfectly with the ```always-free``` plan. Start the server with its GUI and click menu server/launch to start the service before start client, or let `--auto-launch` start it:

```sh
cd b_mir2x/install/server
./servergui --auto-launch
```

`./server` in the same directory is the headless server, it launches at once and logs to the console.

Start client, currently you can use default account (id = test, pwd = 123456) to try it:

```sh
cd b_mir2x/install/client
./client --server-ip=localhost --auto-login=test:123456
```

The client carries the server too. When it can't reach a server it offers `使用本地服务器`, or `./client --local-server` starts it at once: the server runs on a thread inside the client, listening on the client's `--server-port` (default 7000), so players in the LAN can join it. It reads the client's `res/map/mapbin.zsdb` and `server/script` next to the client; its database `mir2x.db3` is in SDL's pref path (`~/.local/share/mir2x/mir2x` on Linux). Quitting the client stops it, the players are logged out first.

### Packages

mir2x uses a number of open source projects to work properly, and of course itself is open source with a public repository on github, please remind me if I missed anything.

* [SDL3](https://www.libsdl.org/) - A cross-platform development library designed to provide a hardware abstraction layer.
* [FLTK](http://www.fltk.org) - A cross-platform C++ GUI toolkit for UNIX®/Linux® (X11), Microsoft® Windows®, and MacOS® X.
* [asio](http://www.think-async.com/) - A cross-platform C++ library for network and low-level I/O programming.
* [spdlog](https://github.com/gabime/spdlog) - Fast C++ logging library.
* [lua](https://www.lua.org/) - A powerful, efficient, lightweight, embeddable scripting language.
* [sol2](https://github.com/ThePhD/sol2) - A fast, simple C++ and Lua binding.
* [tinyxml2](http://www.grinninglizard.com/tinyxml2/) - A simple, small, efficient, C++ XML parser.
* [utf8-cpp](http://utfcpp.sourceforge.net/) - A simple, portable and lightweigt C++ library for UTF-8 string handling.
* [SQLiteCpp](https://github.com/SRombauts/SQLiteCpp) - SQLiteC++ (SQLiteCpp) is a smart and easy to use C++ SQLite3 wrapper.
