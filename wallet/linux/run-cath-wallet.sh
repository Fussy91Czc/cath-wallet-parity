#!/bin/sh
set -eu
base=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
export LD_LIBRARY_PATH="$base/lib"
export QT_PLUGIN_PATH="$base/plugins"
export QML_IMPORT_PATH="$base/qml"
export QT_MEDIA_BACKEND=gstreamer
export QT_QUICK_BACKEND=software
export QT_XCB_GL_INTEGRATION=none
if [ -n "${DISPLAY-}" ]; then
    export QT_QPA_PLATFORM=${QT_QPA_PLATFORM:-xcb}
fi
exec "$base/bin/cath-wallet" "$@"
