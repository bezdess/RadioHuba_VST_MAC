#!/usr/bin/env bash
set -euo pipefail
root="$1"
mkdir -p "$root"
curl -fsSL --retry 3 https://ffmpeg.org/releases/ffmpeg-7.1.1.tar.xz -o "$root/ffmpeg-7.1.1.tar.xz"
(cd "$root" && echo '733984395e0dbbe5c046abda2dc49a5544e7e0e1e2366bba849222ae9e3a03b1  ffmpeg-7.1.1.tar.xz' | shasum -a 256 -c -)
tar -xf "$root/ffmpeg-7.1.1.tar.xz" -C "$root"
sdk="$(xcrun --sdk macosx --show-sdk-path)"

for architecture in arm64 x86_64; do
  mkdir -p "$root/build-$architecture"
  (
    cd "$root/build-$architecture"
    "$root/ffmpeg-7.1.1/configure" --prefix="$root/$architecture" \
      --enable-cross-compile --target-os=darwin --arch="$architecture" --sysroot="$sdk" \
      --cc=clang --cxx=clang++ \
      --extra-cflags="-arch $architecture -mmacosx-version-min=11.0" \
      --extra-ldflags="-arch $architecture -mmacosx-version-min=11.0" \
      --disable-autodetect --enable-securetransport --enable-shared --disable-static \
      --install-name-dir=@rpath --disable-x86asm --disable-doc --disable-debug --disable-programs \
      --disable-avdevice --disable-avfilter --disable-swscale --disable-postproc \
      --disable-encoders --disable-muxers
    make -j 4
    make install
  )
done

prefix="$root/universal"
mkdir -p "$prefix/lib"
cp -R "$root/arm64/include" "$prefix/"
for name in avcodec avformat avutil swresample; do
  path="$(readlink "$root/arm64/lib/lib$name.dylib")"
  major="$(sed -E 's/^(lib[^.]+\.[0-9]+).*/\1.dylib/' <<< "$path")"
  test "$major" != "$path" || test -e "$root/arm64/lib/$major"
  lipo -create "$root/arm64/lib/$major" "$root/x86_64/lib/$major" -output "$prefix/lib/$major"
  install_name_tool -id "@rpath/$major" "$prefix/lib/$major"
  lipo "$prefix/lib/$major" -verify_arch arm64 x86_64
  ln -s "$major" "$prefix/lib/lib$name.dylib"
done
