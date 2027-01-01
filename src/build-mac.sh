#!/bin/bash
# Build the universal macOS viewer in a new directory. No user photos are accessed.
set -euo pipefail
cd "$(dirname "$0")"
if [[ "$(uname -s)" != Darwin ]]; then
    echo "Для сборки требуется macOS и инструменты разработчика Apple." >&2
    exit 1
fi
/usr/bin/xcrun --find clang >/dev/null
/usr/bin/plutil -lint Info.plist
out="$(mktemp -d "$PWD/Kadr-build.XXXXXX")"
app="$out/Kadr-2.5-Sun.app"
contents="$app/Contents"
mkdir -p "$contents/MacOS" "$contents/Resources"
cp Info.plist "$contents/"
cp Kadr.html Kadr.icns "$contents/Resources/"
/usr/bin/xcrun --sdk macosx clang -std=gnu11 -O2 -Wall -Wextra -Wno-unused-parameter \
    -mmacosx-version-min=12.0 -arch x86_64 -arch arm64 Kadr.c \
    -lobjc -framework Foundation -framework CoreFoundation -framework AppKit \
    -framework WebKit -framework AVFoundation -framework AVKit -framework ImageIO -framework CoreGraphics -o "$contents/MacOS/Kadr"
/usr/bin/codesign --force --sign - --timestamp=none "$app"
/usr/bin/codesign --verify --strict --verbose=2 "$app"
/usr/bin/xcrun lipo -verify_arch x86_64 arm64 "$contents/MacOS/Kadr"
cp ../LICENSE ../NOTICE "$out/"
/usr/bin/ditto -c -k --keepParent "$app" "$out/Kadr-2.5-Sun-Mac.zip"
(cd "$out" && /usr/bin/zip -q Kadr-2.5-Sun-Mac.zip LICENSE NOTICE)
printf 'Готово. Папка с приложением и ZIP-архивом\n%s\n' "$out"
