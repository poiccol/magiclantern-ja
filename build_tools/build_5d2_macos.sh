#!/bin/bash
# macOS で 5D2.212 の magiclantern.zip を作る。
# コンパイラ: Arm GNU Toolchain 13.2.Rel1 (arm-none-eabi) を .toolchain/gcc に展開しておく。
# Python の docutils: .toolchain/venv に入れておく。
# 使い方: build_tools/build_5d2_macos.sh          … 差分ビルド
#         JOBS=8 build_tools/build_5d2_macos.sh   … 並列数を変える (既定は 2)
#         build_tools/build_5d2_macos.sh clean    … 5D2.212 とモジュールの生成物を消す
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ARM_BINPATH="${ARM_BINPATH:-$ROOT/.toolchain/gcc/bin}"

if [ ! -x "$ARM_BINPATH/arm-none-eabi-gcc" ]; then
    echo "arm-none-eabi-gcc がありません: $ARM_BINPATH (CLAUDE.md を参照)" >&2
    exit 1
fi

# モジュールのビルドには docutils (rst2html) が要る
[ -d "$ROOT/.toolchain/venv/bin" ] && export PATH="$ROOT/.toolchain/venv/bin:$PATH"
if ! command -v rst2html >/dev/null; then
    echo "rst2html がありません (CLAUDE.md を参照)" >&2
    exit 1
fi

# Makefile は Linux 前提なので、macOS で違うところだけ差し替える
OPTS=(ARM_BINPATH="$ARM_BINPATH"
      READELF="$ARM_BINPATH/arm-none-eabi-readelf"
      STAT_CMD='stat -f "%N: %z bytes"')

if [ "${1:-}" = clean ]; then
    make -C "$ROOT/platform/5D2.212" "${OPTS[@]}" clean
    make -C "$ROOT/modules" "${OPTS[@]}" clean
    exit
fi

make -C "$ROOT/platform/5D2.212" -j"${JOBS:-2}" "${OPTS[@]}"
