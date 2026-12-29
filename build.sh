#!/bin/sh
# Build sessiond against an Astia sysroot.
#
# The binary links libc and libdbus dynamically: the image ships libc.so and
# libdbus-1.so.3 in /lib.
set -eu

root=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
sysroot=${ASTIA_SYSROOT:-/tmp/astia-zsh-build/sysroot}
crt0=${ASTIA_CRT0:-$sysroot/lib/crt0.o}
clang=${CLANG:-clang}
arch=${ASTIA_ARCH:-x86_64}

case "$arch" in
    x86_64)
        target=${ASTIA_TARGET:-x86_64-unknown-elf}
        arch_flags=-mno-red-zone
        builtins_glob=libclang_rt.builtins-x86_64.a
        ;;
    aarch64)
        target=${ASTIA_TARGET:-aarch64-unknown-elf}
        arch_flags="-mno-outline-atomics -mstrict-align"
        builtins_glob=libclang_rt.builtins-aarch64.a
        ;;
    armv7)
        target=${ASTIA_TARGET:-armv7-linux-gnueabihf}
        arch_flags="-march=armv7-a -marm -mfloat-abi=soft"
        builtins_glob=libgcc.a
        ;;
    mips64)
        target=${ASTIA_TARGET:-mips64-linux-gnuabi64}
        arch_flags="-mabi=64"
        builtins_glob=libclang_rt.builtins-mips64.a
        ;;
    *)
        echo "sessiond: unknown ASTIA_ARCH '$arch'" >&2
        exit 1
        ;;
esac

out=${SESSIOND_BUILD:-$root/build}

if [ ! -f "$sysroot/lib/libc.so" ]; then
    echo "sessiond: Astia sysroot missing: $sysroot/lib/libc.so" >&2
    exit 1
fi
if [ ! -f "$crt0" ]; then
    echo "sessiond: Astia crt0 missing: $crt0" >&2
    exit 1
fi
if [ ! -f "$sysroot/lib/libdbus-1.so.3" ]; then
    echo "sessiond: Astia libdbus missing: $sysroot/lib/libdbus-1.so.3" >&2
    exit 1
fi

resource_dir=$($clang --target="$target" -print-resource-dir)
builtins=$(find "$resource_dir" -name "$builtins_glob" -print -quit 2>/dev/null || true)
if [ -z "$builtins" ]; then
    builtins=$(find "$sysroot/lib" -name "$builtins_glob" -print -quit 2>/dev/null || true)
fi
if [ -z "$builtins" ] && [ "$arch" = aarch64 ]; then
    builtins=$(aarch64-linux-gnu-gcc -print-libgcc-file-name)
fi
if [ -z "$builtins" ] && [ "$arch" = armv7 ] && command -v arm-none-eabi-gcc >/dev/null 2>&1; then
    builtins=$(arm-none-eabi-gcc -print-libgcc-file-name)
fi
if [ -z "$builtins" ]; then
    echo "sessiond: compiler builtins not found" >&2
    exit 1
fi

mkdir -p "$out/obj" "$out/bin"

objects=
for source in "$root"/src/*.c; do
    name=$(basename "$source" .c)

    "$clang" --target="$target" -ffreestanding -fno-builtin -fPIE \
        -fno-stack-protector -fno-asynchronous-unwind-tables $arch_flags \
        -ftls-model=initial-exec -nostdinc -isystem "$resource_dir/include" \
        -isystem "$sysroot/lib/include" -isystem "$sysroot/include" \
        -I"$root/src" -I"$sysroot/lib/include/dbus-1.0" \
        -Wall -Wextra -Werror \
        -c "$source" -o "$out/obj/$name.o"

    objects="$objects $out/obj/$name.o"
done

# shellcheck disable=SC2086
"$clang" --target="$target" $arch_flags -nostdlib -fuse-ld=lld -Wl,-Bdynamic -Wl,-pie -Wl,-e,_start \
    -Wl,--dynamic-linker=/lib/ld.astia.so -Wl,-rpath-link,"$sysroot/lib" \
    -o "$out/bin/sessiond" "$crt0" $objects \
    "$sysroot/lib/libdbus-1.so.3" "$sysroot/lib/libc.so" "$builtins"

echo "sessiond: built $out/bin/sessiond"
