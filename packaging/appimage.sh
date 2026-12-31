#!/bin/bash
# Makes one file out of Brushfire that runs on most Linux systems: out/Brushfire-VERSION-x86_64.AppImage, and its checksum.
#
#     docker run --rm -v "$PWD:/src" -w /src debian:12 packaging/appimage.sh
#
# It runs on systems that are as old as the one it was built on, or newer. That is why this is for Debian 12, and for a
# container: it installs what it needs.
set -euo pipefail
cd "$(dirname "$0")/.."

SDL=3.4.22
SDL_SUM=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
TOOL=1.9.1
TOOL_SUM=ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0
RUNTIME=20251108
RUNTIME_SUM=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d

version=$(sed -n 's/^project(brushfire VERSION \([0-9.]*\) .*/\1/p' CMakeLists.txt)
name=Brushfire-$version-x86_64.AppImage
work=$(mktemp -d)
app=$work/AppDir

fetch() {  # URL, its checksum, and the file it goes to
    curl -fsSL --retry 3 -o "$3" "$1"
    echo "$2  $3" | sha256sum --check --quiet
}

echo "== What it takes"
export DEBIAN_FRONTEND=noninteractive
apt-get -qq update
apt-get -qq install -y --no-install-recommends g++ cmake ninja-build pkg-config ca-certificates curl file desktop-file-utils \
    libpng-dev libwebp-dev zlib1g-dev libzstd-dev fonts-noto-core \
    libwayland-dev wayland-protocols libdecor-0-dev libxkbcommon-dev libegl-dev libgles-dev libgl-dev libdbus-1-dev \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev >"$work/apt.log" 2>&1 ||
    { tail -20 "$work/apt.log"; exit 1; }

echo "== SDL $SDL"
fetch "https://github.com/libsdl-org/SDL/releases/download/release-$SDL/SDL3-$SDL.tar.gz" $SDL_SUM "$work/sdl.tar.gz"
tar -xzf "$work/sdl.tar.gz" -C "$work"
cmake -S "$work/SDL3-$SDL" -B "$work/sdl-build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$work/sdl" \
    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF -DSDL_AUDIO=OFF -DSDL_CAMERA=OFF -DSDL_JOYSTICK=OFF -DSDL_HAPTIC=OFF \
    -DSDL_HIDAPI=OFF -DSDL_SENSOR=OFF >"$work/sdl.log"
grep -E 'SDL_(WAYLAND|X11|X11_XINPUT|WAYLAND_LIBDECOR|OPENGLES|VULKAN) ' "$work/sdl.log" || true
cmake --build "$work/sdl-build" --target install >>"$work/sdl.log" || { grep -A8 FAILED "$work/sdl.log" | head -40; exit 1; }

echo "== Brushfire $version"
# With an RPATH, all libraries find each other beside the app, and nothing changes for the programs that it starts.
cmake -S . -B "$work/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_PREFIX_PATH="$work/sdl" \
    -DCMAKE_INSTALL_RPATH='$ORIGIN/../lib' -DCMAKE_EXE_LINKER_FLAGS='-static-libstdc++ -static-libgcc -Wl,--disable-new-dtags' >"$work/app.log"
cmake --build "$work/build" >>"$work/app.log" || { grep -A8 FAILED "$work/app.log" | head -40; exit 1; }
ctest --test-dir "$work/build" -j "$(nproc)" --timeout 60 --output-on-failure | tail -4
DESTDIR=$app cmake --install "$work/build" --strip >>"$work/app.log"

echo "== What goes along"
mkdir -p "$app/usr/lib" "$app/usr/share/brushfire" "$app/usr/share/doc/brushfire"
doc=$app/usr/share/doc/brushfire
cp LICENSE third_party/VERSIONS.md "$doc"
for f in third_party/*/LICENSE*; do cp "$f" "$doc/$(basename "$(dirname "$f")").txt"; done
cp "$work/SDL3-$SDL/LICENSE.txt" "$doc/SDL.txt"
cp /usr/share/fonts/truetype/noto/NotoSans-Regular.ttf "$app/usr/share/brushfire/"
cp /usr/share/doc/fonts-noto-core/copyright "$doc/NotoSans.txt"
ldd "$app/usr/bin/brushfire" | awk '/=> \// {print $3}' | grep -vE '/lib(c|m)\.so' | while read -r lib; do
    cp -L "$lib" "$app/usr/lib/"
    package=$(dpkg -S "*/$(basename "$(readlink -f "$lib")")" | head -1 | cut -d: -f1)
    cp "/usr/share/doc/$package/copyright" "$doc/$package.txt"
    echo "$(basename "$lib") from $(dpkg-query -W "$package")"
done

echo "== One file"
fetch "https://github.com/AppImage/appimagetool/releases/download/$TOOL/appimagetool-x86_64.AppImage" $TOOL_SUM "$work/appimagetool"
fetch "https://github.com/AppImage/type2-runtime/releases/download/$RUNTIME/runtime-x86_64" $RUNTIME_SUM "$work/runtime"
chmod +x "$work/appimagetool"
ln -s usr/bin/brushfire "$app/AppRun"
cp packaging/brushfire.desktop packaging/brushfire.svg "$app/"
ln -s brushfire.svg "$app/.DirIcon"
mkdir -p out
ARCH=x86_64 "$work/appimagetool" --appimage-extract-and-run --no-appstream --runtime-file "$work/runtime" "$app" "out/$name" >"$work/tool.log" 2>&1 ||
    { cat "$work/tool.log"; exit 1; }
(cd out && sha256sum "$name" >"$name.sha256")
chown --reference=CMakeLists.txt out "out/$name" "out/$name.sha256"
ls -l "out/$name"
