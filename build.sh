#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
version="$(<VERSION)"
python3 - <<'PY'
from pathlib import Path
data=Path('src/core.js').read_bytes()
Path('build/core.h').write_text('static const unsigned char core_js[]={'+','.join(map(str,data))+',0};\n')
PY
xcrun --sdk iphoneos clang -arch arm64 -miphoneos-version-min=15.0 -fobjc-arc -fblocks -Wall -Wextra -Wno-unused-parameter -Werror=unguarded-availability-new -Os -dynamiclib -current_version "$version" -Ibuild -Isrc src/Updater.m src/NativeMenus.m vendor/LCGridLayout/LCGridLayout.m -framework PhotosUI -framework LocalAuthentication -framework CoreHaptics -framework Foundation -framework CoreFoundation -framework UIKit -framework ImageIO -framework CoreGraphics -framework QuartzCore -framework JavaScriptCore -install_name @rpath/LCAppUpdater.dylib -o build/LCAppUpdater.dylib
codesign -f -s - build/LCAppUpdater.dylib
codesign --verify --strict build/LCAppUpdater.dylib
xcrun lipo build/LCAppUpdater.dylib -verify_arch arm64
