#!/bin/sh
# Compila libremote.so (arm64) e produce dist/ChanghongTVRemote.apk firmato v2.
# Requisiti: clang + ld.lld con target aarch64, python3 con cryptography e Pillow. Non serve l'Android SDK.
set -e
cd "$(dirname "$0")"
OUT=out; mkdir -p $OUT ../dist
(cd $OUT && python3 ../stubs.py)
python3 icon.py res
clang --target=aarch64-linux-android29 -O2 -fPIC -ffreestanding -fno-builtin -fno-stack-protector \
  -fvisibility=hidden -Wall -c ../src/remote.c -o $OUT/remote.o
clang --target=aarch64-linux-android29 -nostdlib -shared -fuse-ld=lld -Wl,-soname,libremote.so \
  -Wl,--hash-style=both -Wl,-z,max-page-size=16384 -Wl,-z,now -Wl,--no-undefined -Wl,--build-id \
  -o $OUT/libremote.so $OUT/remote.o -L$OUT -lc -landroid -llog
llvm-strip --strip-unneeded $OUT/libremote.so
python3 mkapk.py $OUT/libremote.so ../dist/ChanghongTVRemote.apk ../signing/signkey.pem
python3 ../tools/test/v2verify.py ../dist/ChanghongTVRemote.apk
