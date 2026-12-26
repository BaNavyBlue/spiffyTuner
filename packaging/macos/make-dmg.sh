#!/bin/bash
# Builds spiffyTuner.app for Intel and Apple silicon, and a disk image of it.
#
#   packaging/macos/make-dmg.sh [output folder]        default: build-macos
#
# Needs Apple's command line tools (xcode-select --install) and CMake 3.21, on
# the PATH or named by CMAKE=/path/to/cmake. SIGN_IDENTITY="Developer ID
# Application: ..." signs with a certificate; without one the app is signed
# ad hoc, and macOS asks about it the first time it is opened.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
work="$root/build-macos"
out=${1:-$work}
cmake=${CMAKE:-cmake}
identity=${SIGN_IDENTITY:--}
jobs=$(( ($(sysctl -n hw.logicalcpu) + 1) / 2 ))
app="$work/spiffyTuner.app"
mkdir -p "$work" "$out"
out=$(cd "$out" && pwd)

# Elements' drawing library accepts one architecture at a time, so there are
# two builds, joined afterwards. They are set up in turn, since the second
# uses what the first downloaded and both update its submodules.
configure()
{
   "$cmake" -S "$root" -B "$work/$1" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="$1" \
      -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 "${@:2}" > "$work/$1.log" 2>&1 \
      || { tail -30 "$work/$1.log"; exit 1; }
}
build()
{
   "$cmake" --build "$work/$1" --target spiffyTuner -j"$jobs" >> "$work/$1.log" 2>&1 \
      || { grep -E "error|Error" "$work/$1.log" | head -30; return 1; }
}

echo "Setting up"
configure x86_64
deps="$work/x86_64/_deps"
shared=(-DSPIFFY_Q_DIR="$deps/q-src")
for source in "$deps"/*-src; do
   name=$(basename "$source" -src)
   [ "$name" = q ] || shared+=(-DFETCHCONTENT_SOURCE_DIR_"$(tr a-z A-Z <<< "$name")=$source")
done
configure arm64 "${shared[@]}"

echo "Building for x86_64 and arm64"
build x86_64 & intel=$!
build arm64 & arm=$!
wait $intel; wait $arm

echo "Joining and signing"
rm -rf "$app"
ditto "$work/x86_64/app/spiffyTuner.app" "$app"
program="$app/Contents/MacOS/spiffyTuner"
lipo -create "$work"/{x86_64,arm64}/app/spiffyTuner.app/Contents/MacOS/spiffyTuner -output "$program"
strip -x "$program"

# Nothing outside macOS itself may be needed
if otool -L "$program" | grep '^	' | grep -v '^	/System/Library/\|^	/usr/lib/'; then
   echo "The program needs the libraries above, which other Macs do not have"; exit 1
fi

# The licences of what is linked in
licences="$app/Contents/Resources/Licences"
elements="$deps/cycfi_elements-src"
mkdir -p "$licences"
cp "$root/LICENSE" "$licences/spiffyTuner.txt"
cp "$deps/q-src/LICENSE" "$licences/Cycfi Q, Elements and Artist.txt"
cp "$deps/rtaudio-src/LICENSE" "$licences/RtAudio.txt"
cp "$deps/quill-src/LICENSE" "$licences/Quill.txt"
cp "$deps/asio-src/asio/LICENSE_1_0.txt" "$licences/Asio.txt"
cp "$elements/lib/artist/lib/external/libunibreak/LICENCE" "$licences/libunibreak.txt"
cp "$elements/resources/fonts/Licenses/OpneSans-OFL.txt" "$licences/Open Sans.txt"
cp "$elements/resources/fonts/Licenses/RobotoMono-LICENSE.txt" "$licences/Roboto.txt"
cp "$elements/resources/fontello/LICENSE.txt" "$licences/Icon font.txt"

xattr -cr "$app"
if [ "$identity" = - ]; then
   codesign --force --sign - "$app"
else
   codesign --force --sign "$identity" --options runtime --timestamp \
      --entitlements "$root/packaging/macos/entitlements.plist" "$app"
fi
codesign --verify --strict "$app"

version=$(/usr/libexec/PlistBuddy -c "Print CFBundleShortVersionString" "$app/Contents/Info.plist")
dmg="$out/spiffyTuner-$version-macos.dmg"
folder=$(mktemp -d)
trap 'rm -rf "$folder"' EXIT
chmod 755 "$folder"          # becomes the disk image's own
ditto "$app" "$folder/spiffyTuner.app"
ln -s /Applications "$folder/Applications"
rm -f "$dmg"
hdiutil create -quiet -volname spiffyTuner -srcfolder "$folder" -fs HFS+ -format UDZO "$dmg"
[ "$identity" = - ] || codesign --sign "$identity" --timestamp "$dmg"

echo "$dmg"
lipo -archs "$program"
shasum -a 256 "$dmg"
