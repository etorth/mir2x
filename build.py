#!/usr/bin/env python3
import argparse
import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path


SOURCE_DIR = Path(__file__).resolve().parent
DEFAULT_LOCAL_BUILD_DIR = Path.cwd().resolve()
MIR2X_VCPKG_CHAINLOAD_TOOLCHAIN = SOURCE_DIR / "cmake/Mir2xVcpkgChainload.cmake"
MIR2X_ASSETS_REPO_URL = "https://github.com/etorth/mir2x_assets.git"

# install_res.py requires <assets>/version to contain this number
# roll it when mir2x_assets changes in an incompatible way
MIR2X_ASSETS_VERSION = 1

# Android builds the client only, for arm64-v8a
# vcpkg's arm64-android triplet builds the ports for API 28, the client uses the same minimum
MIR2X_ANDROID_ABI = "arm64-v8a"
MIR2X_ANDROID_API = 28
MIR2X_ANDROID_TRIPLET = "arm64-android"

# iOS builds the client only, for arm64 devices, as an unsigned app bundle packed into an .ipa
# vcpkg's arm64-ios triplet sets no minimum iOS version, clang builds the ports for the iOS SDK version
# the client uses the same minimum, see ios_sdk_version()
MIR2X_IOS_TRIPLET = "arm64-ios"

# the build host triplet for Android and iOS, they build zsdbmaker for the build host
MOBILE_HOST_TRIPLETS = {
    ("Linux", "x86_64"): "x64-linux",
    ("Linux", "aarch64"): "arm64-linux",
    ("Darwin", "x86_64"): "x64-osx",
    ("Darwin", "arm64"): "arm64-osx",
}

MSYSTEM_TRIPLETS = {
    "CLANGARM64": "arm64-mingw-static",
    "MINGWARM64": "arm64-mingw-static",
    "MINGW64": "x64-mingw-static",
    "UCRT64": "x64-mingw-static",
    "CLANG64": "x64-mingw-static",
}
MSYSTEM_32BIT = {"MINGW32", "CLANG32"}

SANITIZER_CMAKE_OPTIONS = {
    "address": "MIR2X_ENABLE_ASAN",
    "thread": "MIR2X_ENABLE_TSAN",
    "undefined": "MIR2X_ENABLE_USAN",
}


def run(args, *, env=None):
    subprocess.run(args, check=True, env=env)


def run_batch_file(batch_file, *args):
    run([os.environ.get("COMSPEC") or "cmd", "/c", str(batch_file), *args])


def log(message):
    print(message, flush=True)


def fail_unsupported_32bit(reason):
    print(f"32-bit builds are not supported: {reason}", file=sys.stderr)
    sys.exit(1)


def is_windows_like(system=None):
    system = system or platform.system()
    return system == "Windows" or system.startswith(("MINGW", "MSYS", "CYGWIN"))


def default_mingw_triplet():
    msystem = os.environ.get("MSYSTEM", "").upper()
    msystem_chost = os.environ.get("MSYSTEM_CHOST", "").lower()
    has_msys2_environment = bool(
        msystem
        or msystem_chost
        or os.environ.get("MINGW_PREFIX")
        or os.environ.get("MSYSTEM_PREFIX")
    )

    if not has_msys2_environment and not platform.system().startswith(("MINGW", "MSYS")):
        return None

    if msystem in MSYSTEM_32BIT:
        fail_unsupported_32bit(f"MSYSTEM={msystem}")
    if msystem_chost.startswith("i686"):
        fail_unsupported_32bit(f"MSYSTEM_CHOST={msystem_chost}")
    if msystem in MSYSTEM_TRIPLETS:
        return MSYSTEM_TRIPLETS[msystem]
    if "aarch64" in msystem_chost or "arm64" in msystem:
        return "arm64-mingw-static"

    machine = platform.machine().lower()
    if machine in ("aarch64", "arm64"):
        return "arm64-mingw-static"
    if machine in ("i386", "i686", "x86"):
        fail_unsupported_32bit(f"platform.machine()={machine}")

    return "x64-mingw-static"


def default_triplet():
    mingw_triplet = default_mingw_triplet()
    if mingw_triplet:
        return mingw_triplet
    if is_windows_like():
        return "x64-windows-static"
    return "x64-linux"


def default_host_triplet(target_triplet):
    mingw_triplet = default_mingw_triplet()
    if mingw_triplet:
        return mingw_triplet
    if "mingw" in target_triplet:
        return target_triplet
    return None


def reject_unsupported_triplet(triplet, source):
    if triplet and triplet.startswith("x86-"):
        fail_unsupported_32bit(f"{source}={triplet}")


def positive_int(value):
    try:
        result = int(value)
    except ValueError as exc:
        raise argparse.ArgumentTypeError(f"invalid positive integer: {value}") from exc

    if result <= 0:
        raise argparse.ArgumentTypeError(f"expected a positive integer: {value}")
    return result


def parse_args():
    parser = argparse.ArgumentParser(description="Build mir2x with vcpkg.")
    parser.add_argument(
        "--vcpkg-prefix",
        type=Path,
        help="Use the vcpkg installation at this prefix instead of bootstrapping a local one.",
    )
    parser.add_argument(
        "--build-dir",
        type=Path,
        help="Use this directory as the local build root. Defaults to the current directory.",
    )
    parser.add_argument(
        "--fresh",
        action="store_true",
        help="Delete <build-dir>/build, including vcpkg_installed and the default resource clone, before configuring.",
    )
    parser.add_argument("--triplet", help="VCPKG_TARGET_TRIPLET.")
    parser.add_argument("--host-triplet", help="VCPKG_HOST_TRIPLET.")
    parser.add_argument("--c-compiler", help="C compiler for vcpkg and mir2x.")
    parser.add_argument("--cxx-compiler", help="C++ compiler for vcpkg and mir2x.")
    parser.add_argument(
        "--build-type",
        default="Release",
        help="CMAKE_BUILD_TYPE.",
    )
    parser.add_argument(
        "--sanitizer",
        choices=SANITIZER_CMAKE_OPTIONS,
        help="Enable one sanitizer for Debug builds. If omitted, disable all sanitizers.",
    )
    parser.add_argument(
        "--parallel",
        type=positive_int,
        help="Number of parallel jobs for vcpkg port builds, mir2x target builds and the ctest run of --run-test.",
    )
    parser.add_argument(
        "--ccache",
        action=argparse.BooleanOptionalAction,
        default=False,
        help="Use ccache to speed up rebuilds if available. Use --no-ccache to disable. Defaults to false.",
    )
    parser.add_argument(
        "--verbose",
        action="store_true",
        help="Show verbose CMake build/install output and vcpkg toolchain messages.",
    )
    parser.add_argument(
        "--install-prefix",
        type=Path,
        help="CMAKE_INSTALL_PREFIX. Defaults to <build-dir>/install.",
    )
    parser.add_argument(
        "--assets-path",
        type=Path,
        help=f"Use an existing mir2x_assets checkout. If omitted, CMake clones {MIR2X_ASSETS_REPO_URL} during the build.",
    )
    parser.add_argument(
        "--python",
        type=Path,
        help="Python 3 interpreter mir2x should use for install_res.py and the followuidmagiceditor module "
             "(sets -DMIR2X_PYTHON_EXECUTABLE), a venv interpreter path is kept unresolved. "
             "Defaults to CMake's own python3 auto-detection.",
    )
    parser.add_argument(
        "--server-gui",
        action=argparse.BooleanOptionalAction,
        default=True,
        help="Build servergui, the server with its FLTK GUI, next to the headless server. "
             "Use --no-server-gui to build only the headless server, it launches at once and logs to the console. "
             "Defaults to true, ignored for the Android and iOS client.",
    )
    parser.add_argument(
        "--target",
        action="append",
        help="Build this CMake target. Can be repeated. Defaults to all targets.",
    )
    parser.add_argument(
        "--no-install",
        action="store_true",
        help="Build only; do not run cmake --install.",
    )
    parser.add_argument(
        "--run-test",
        action="store_true",
        help="After building (and installing, unless --no-install), build and run the test suite "
             "(the `check` CMake target: builds every registered test, then runs ctest).",
    )
    parser.add_argument(
        "--android-ndk",
        type=Path,
        help=f"Build the Android client and its local server ({MIR2X_ANDROID_ABI}, API {MIR2X_ANDROID_API}) with this NDK. "
             "--cxx-compiler is then the host C++ compiler for zsdbmaker, which packs the resources on the build host. "
             "The output for the Gradle project in client/android goes to <build-dir>/build/android.",
    )
    parser.add_argument(
        "--ios",
        action="store_true",
        help="Build the iOS client (arm64) with Xcode's clang, on macOS only, for the iOS version of Xcode's iOS SDK. "
             "--cxx-compiler is then the host C++ compiler for zsdbmaker, which packs the resources on the build host. "
             "The unsigned app goes to <build-dir>/build/ios/mir2x.ipa.",
    )
    return parser.parse_args()


def mobile_host_triplet(target):
    key = (platform.system(), platform.machine())
    if key not in MOBILE_HOST_TRIPLETS:
        print(f"{target} builds are not supported on build host {key[0]} {key[1]}", file=sys.stderr)
        sys.exit(1)
    return MOBILE_HOST_TRIPLETS[key]


def check_mobile_args(args, option, triplet):
    # full path: the root CMakeLists.txt hands it to a separate CMake project for the build host
    host_cxx_compiler = shutil.which(args.cxx_compiler) if args.cxx_compiler else None

    errors = []
    if args.android_ndk and args.ios:
        errors.append("--android-ndk and --ios can't be used together")
    if not args.cxx_compiler:
        errors.append("--cxx-compiler is required, it builds zsdbmaker for the build host")
    elif not host_cxx_compiler:
        errors.append(f"--cxx-compiler {args.cxx_compiler} is not found")
    if args.c_compiler:
        errors.append("--c-compiler is not used, the target toolchain compiles the client and zsdbmaker is C++ only")
    if args.triplet and args.triplet != triplet:
        errors.append(f"--triplet must be {triplet}")
    if args.run_test:
        errors.append("--run-test is not supported, the tests are not built for Android and iOS")

    if errors:
        for error in errors:
            print(f"{option}: {error}", file=sys.stderr)
        sys.exit(1)
    return host_cxx_compiler


def check_android_args(args):
    ndk = args.android_ndk.expanduser().resolve()
    if not (ndk / "build/cmake/android.toolchain.cmake").is_file():
        print(f"Not an Android NDK, build/cmake/android.toolchain.cmake is missing: {ndk}", file=sys.stderr)
        sys.exit(1)
    return ndk, check_mobile_args(args, "--android-ndk", MIR2X_ANDROID_TRIPLET)


def check_ios_args(args):
    if platform.system() != "Darwin":
        print("--ios: iOS builds need macOS with Xcode", file=sys.stderr)
        sys.exit(1)
    return check_mobile_args(args, "--ios", MIR2X_IOS_TRIPLET), ios_sdk_version()


def ios_sdk_version():
    # the minimum iOS version clang builds the vcpkg ports for, the client must not go lower
    try:
        result = subprocess.run(["xcrun", "--sdk", "iphoneos", "--show-sdk-version"], check=True, capture_output=True, text=True)
    except (OSError, subprocess.CalledProcessError) as e:
        print(f"--ios: failed to get the iOS SDK version from Xcode: {e}", file=sys.stderr)
        sys.exit(1)
    return result.stdout.strip()


def is_executable(path):
    return path.is_file() and os.access(path, os.X_OK)


def vcpkg_toolchain(vcpkg_root):
    return vcpkg_root / "scripts/buildsystems/vcpkg.cmake"


def resolve_vcpkg_prefix(vcpkg_prefix):
    prefix = vcpkg_prefix.expanduser().resolve()
    if prefix.is_file():
        vcpkg = prefix
        vcpkg_root = prefix.parent
    else:
        vcpkg_root = prefix
        vcpkg = vcpkg_root / ("vcpkg.exe" if is_windows_like() else "vcpkg")
        if not is_executable(vcpkg):
            fallback = vcpkg_root / "vcpkg.exe"
            if is_executable(fallback):
                vcpkg = fallback

    return vcpkg, vcpkg_root


def bootstrap_local_vcpkg(local_vcpkg_dir):
    if not local_vcpkg_dir.exists():
        log(f"Installing vcpkg into {local_vcpkg_dir}")
        run(["git", "clone", "https://github.com/microsoft/vcpkg.git", str(local_vcpkg_dir)])

    vcpkg = local_vcpkg_dir / ("vcpkg.exe" if is_windows_like() else "vcpkg")
    if is_executable(vcpkg):
        return vcpkg, local_vcpkg_dir

    bootstrap_sh = local_vcpkg_dir / "bootstrap-vcpkg.sh"
    bootstrap_bat = local_vcpkg_dir / "bootstrap-vcpkg.bat"
    if is_windows_like() and bootstrap_bat.exists():
        run_batch_file(bootstrap_bat, "-disableMetrics")
    elif bootstrap_sh.exists():
        run([str(bootstrap_sh), "-disableMetrics"])
    elif bootstrap_bat.exists():
        run_batch_file(bootstrap_bat, "-disableMetrics")
    else:
        print(f"vcpkg is not ready and no bootstrap script was found in {local_vcpkg_dir}", file=sys.stderr)
        sys.exit(1)

    if is_executable(vcpkg):
        return vcpkg, local_vcpkg_dir

    fallback = local_vcpkg_dir / "vcpkg.exe"
    if is_executable(fallback):
        return fallback, local_vcpkg_dir

    print(f"vcpkg bootstrap finished, but no vcpkg executable was found in {local_vcpkg_dir}", file=sys.stderr)
    sys.exit(1)


def main():
    args = parse_args()
    android_ndk, host_cxx_compiler = check_android_args(args) if args.android_ndk else (None, None)
    ios_deployment_target = None
    if args.ios:
        host_cxx_compiler, ios_deployment_target = check_ios_args(args)

    if android_ndk or args.ios:
        # the root CMakeLists.txt builds zsdbmaker against the host triplet's packages, it must be set
        vcpkg_triplet = MIR2X_ANDROID_TRIPLET if android_ndk else MIR2X_IOS_TRIPLET
        vcpkg_host_triplet = (
            args.host_triplet
            or os.environ.get("VCPKG_DEFAULT_HOST_TRIPLET")
            or mobile_host_triplet("Android" if android_ndk else "iOS")
        )
    else:
        vcpkg_triplet = args.triplet or os.environ.get("VCPKG_DEFAULT_TRIPLET", default_triplet())
        vcpkg_host_triplet = args.host_triplet or os.environ.get("VCPKG_DEFAULT_HOST_TRIPLET", default_host_triplet(vcpkg_triplet))
    reject_unsupported_triplet(vcpkg_triplet, "VCPKG_TARGET_TRIPLET")
    reject_unsupported_triplet(vcpkg_host_triplet, "VCPKG_HOST_TRIPLET")
    local_build_dir = args.build_dir.expanduser().resolve() if args.build_dir else DEFAULT_LOCAL_BUILD_DIR
    local_vcpkg_dir = local_build_dir / "vcpkg"
    cmake_build_dir = local_build_dir / "build"
    selected_vcpkg = resolve_vcpkg_prefix(args.vcpkg_prefix) if args.vcpkg_prefix else None
    install_prefix = (
        args.install_prefix.expanduser().resolve()
        if args.install_prefix
        else local_build_dir / "install"
    )
    local_build_dir.mkdir(parents=True, exist_ok=True)

    if selected_vcpkg:
        vcpkg, vcpkg_root = selected_vcpkg
    else:
        vcpkg, vcpkg_root = bootstrap_local_vcpkg(local_vcpkg_dir)

    log(f"Using vcpkg: {vcpkg}")
    if args.assets_path:
        log(f"Using assets path: {args.assets_path.expanduser().resolve()}")
    else:
        log("Using default CMake-managed assets clone")
    if args.python:
        log(f"Using python3: {args.python.expanduser().absolute()}")
    if vcpkg_host_triplet:
        log(f"Configuring mir2x for {vcpkg_triplet} with host triplet {vcpkg_host_triplet}")
    else:
        log(f"Configuring mir2x for {vcpkg_triplet}")

    if args.fresh:
        log(f"Configuring a fresh build in {cmake_build_dir}")
        shutil.rmtree(cmake_build_dir, ignore_errors=True)
    else:
        log(f"Configuring incremental build in {cmake_build_dir}")
    configure_env = os.environ.copy()
    if android_ndk:
        # vcpkg's android toolchain finds the NDK through ANDROID_NDK_HOME
        # no CC/CXX and no Mir2xVcpkgChainload.cmake, it would force the host compiler onto the client
        configure_env["ANDROID_NDK_HOME"] = str(android_ndk)
        use_chainload_toolchain = False
        log(f"Building the Android client and its local server with NDK: {android_ndk}")
        log(f"Using host C++ compiler for zsdbmaker: {host_cxx_compiler}")
    elif args.ios:
        # CMake picks the iOS SDK and Xcode's clang for the client and the arm64-ios ports
        # no CC/CXX and no Mir2xVcpkgChainload.cmake, they would force the host compiler onto the client
        # a macOS SDKROOT would replace the iOS SDK in the ports, vcpkg's iOS toolchain leaves the sysroot to CMake
        for name in ("CC", "CXX", "SDKROOT"):
            configure_env.pop(name, None)
        use_chainload_toolchain = False
        log(f"Building the iOS client for iOS {ios_deployment_target}")
        log(f"Using host C++ compiler for zsdbmaker: {host_cxx_compiler}")
    else:
        use_chainload_toolchain = bool(args.c_compiler or args.cxx_compiler)
        if args.c_compiler:
            configure_env["CC"] = args.c_compiler
        if args.cxx_compiler:
            configure_env["CXX"] = args.cxx_compiler
    if args.parallel:
        configure_env["VCPKG_MAX_CONCURRENCY"] = str(args.parallel)
        log(f"Using parallel jobs: {args.parallel}")
    log(f"Using sanitizer: {args.sanitizer or 'none'}")
    log(f"Using ccache: {'enabled' if args.ccache else 'disabled'}")
    if args.verbose:
        log("Using verbose output")
    if use_chainload_toolchain:
        log(f"Using compiler chainload toolchain: {MIR2X_VCPKG_CHAINLOAD_TOOLCHAIN}")

    cmake_configure_args = [
        "cmake",
    ]
    if args.verbose:
        cmake_configure_args.append("--log-level=VERBOSE")
    cmake_configure_args.extend([
        "-S",
        str(SOURCE_DIR),
        "-B",
        str(cmake_build_dir),
        f"-DCMAKE_BUILD_TYPE={args.build_type}",
        f"-DCMAKE_TOOLCHAIN_FILE={vcpkg_toolchain(vcpkg_root)}",
        f"-DVCPKG_TARGET_TRIPLET={vcpkg_triplet}",
        f"-DVCPKG_INSTALLED_DIR={cmake_build_dir / 'vcpkg_installed'}",
        f"-DCMAKE_INSTALL_PREFIX={install_prefix}",
        "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON",
        f"-DMIR2X_USE_CCACHE={'ON' if args.ccache else 'OFF'}",
        f"-DMIR2X_ASSETS_VERSION={MIR2X_ASSETS_VERSION}",
    ])
    for sanitizer, cmake_option in SANITIZER_CMAKE_OPTIONS.items():
        enabled = "ON" if args.sanitizer == sanitizer else "OFF"
        cmake_configure_args.append(f"-D{cmake_option}={enabled}")
    if vcpkg_host_triplet:
        cmake_configure_args.append(f"-DVCPKG_HOST_TRIPLET={vcpkg_host_triplet}")
    if use_chainload_toolchain:
        cmake_configure_args.append("-DI_AM_BUILD_PY=ON")
        cmake_configure_args.append(f"-DVCPKG_CHAINLOAD_TOOLCHAIN_FILE={MIR2X_VCPKG_CHAINLOAD_TOOLCHAIN}")
    if android_ndk:
        cmake_configure_args.extend([
            f"-DVCPKG_CHAINLOAD_TOOLCHAIN_FILE={android_ndk / 'build/cmake/android.toolchain.cmake'}",
            f"-DANDROID_ABI={MIR2X_ANDROID_ABI}",
            f"-DANDROID_PLATFORM=android-{MIR2X_ANDROID_API}",
            "-DANDROID_STL=c++_static",
            "-DVCPKG_MANIFEST_NO_DEFAULT_FEATURES=ON",
            f"-DMIR2X_HOST_CXX_COMPILER={host_cxx_compiler}",
        ])
    if args.ios:
        cmake_configure_args.extend([
            "-DCMAKE_SYSTEM_NAME=iOS",
            "-DCMAKE_OSX_SYSROOT=iphoneos",
            "-DCMAKE_OSX_ARCHITECTURES=arm64",
            f"-DCMAKE_OSX_DEPLOYMENT_TARGET={ios_deployment_target}",
            "-DVCPKG_MANIFEST_NO_DEFAULT_FEATURES=ON",
            f"-DMIR2X_HOST_CXX_COMPILER={host_cxx_compiler}",
        ])
    if args.verbose:
        cmake_configure_args.append("-DCMAKE_VERBOSE_MAKEFILE=ON")
        cmake_configure_args.append("-DVCPKG_VERBOSE=ON")
    if args.assets_path:
        cmake_configure_args.append(f"-DMIR2X_ASSETS_REPO_PATH={args.assets_path.expanduser().resolve()}")
    if args.python:
        cmake_configure_args.append(f"-DMIR2X_PYTHON_EXECUTABLE={args.python.expanduser().absolute()}")
    if not (android_ndk or args.ios):
        cmake_configure_args.append(f"-DMIR2X_BUILD_SERVER_GUI={'ON' if args.server_gui else 'OFF'}")
    run(cmake_configure_args, env=configure_env)

    build_base_args = ["cmake", "--build", str(cmake_build_dir), "--config", args.build_type, "--parallel"]
    if args.parallel:
        build_base_args.append(str(args.parallel))
    if args.verbose:
        build_base_args.append("--verbose")

    # same environment as the configure step, cmake --build re-runs the configure step after a CMakeLists.txt change
    if args.target:
        for target in args.target:
            log(f"Building target {target}")
            run([*build_base_args, "--target", target], env=configure_env)
    else:
        log("Building")
        run(build_base_args, env=configure_env)

    if android_ndk:
        android_dir = cmake_build_dir / "android"
        log(f"Android output for the Gradle project: {android_dir}")
        log(f"Build the APK with: gradle -p {SOURCE_DIR / 'client/android'} assembleRelease -Pmir2xAndroidDir={android_dir}")
    elif args.ios:
        log(f"Unsigned iOS app: {cmake_build_dir / 'ios/mir2x.ipa'}, sign it with your Apple ID when installing")
    elif not args.no_install:
        log(f"Installing into {install_prefix}")
        install_args = ["cmake", "--install", str(cmake_build_dir), "--config", args.build_type]
        if args.verbose:
            install_args.append("--verbose")
        run(install_args)

    if args.run_test:
        if args.no_install:
            log("Warning: --run-test with --no-install; tests that need installed resources (e.g. client/res) may fail")
        log("Building and running tests (check target)")
        test_env = configure_env.copy()
        if args.parallel:
            # ctest in the check target reads it, the build jobs above don't apply to ctest
            test_env["CTEST_PARALLEL_LEVEL"] = str(args.parallel)
        run([*build_base_args, "--target", "check"], env=test_env)


if __name__ == "__main__":
    main()
