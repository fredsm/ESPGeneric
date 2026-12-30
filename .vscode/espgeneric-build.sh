#!/usr/bin/env bash
# Shared Linux/macOS VS Code entry point. No SDK installation or flash by default.
if (( $# < 3 || $# > 4 )); then
    echo 'Usage: espgeneric-build.sh SDK_PATH build|flash|monitor CONFIGURATION|--interactive [PORT]' >&2
    exit 1
fi
sdk_path=$1
action=$2
selection=$3
port=${4-}
case "$action" in
    build)
        if [[ -n "$port" ]]; then echo 'A port is only valid for flash or monitor.' >&2; exit 1; fi ;;
    flash|monitor)
        if [[ "$port" != /dev/* || "$port" == /dev/ ]]; then
            echo 'Specify an explicit serial device path (e.g. /dev/ttyUSB0 or /dev/cu.usbmodem...). ' >&2
            exit 1
        fi ;;
    *) echo 'Unsupported action.' >&2; exit 1 ;;
esac
if [[ ! -f "$sdk_path/export.sh" ]]; then
    echo 'Select a valid ESP-IDF v5.5.2 setup with ESP-IDF: Select Current ESP-IDF Version.' >&2
    exit 1
fi
project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd) || exit 1
cd -- "$sdk_path" || exit 1
# Respect the user's IDF_TOOLS_PATH, or the SDK's default if unset.
. ./export.sh || exit $?
cd -- "$project_root" || exit 1
build_args=(tools/build.py)
if [[ "$selection" == --interactive ]]; then
    build_args+=(--interactive)
else
    build_args+=(--configuration "$selection")
fi
if [[ "$action" != build ]]; then
    build_args+=("--$action" --port "$port")
fi
exec python "${build_args[@]}"
