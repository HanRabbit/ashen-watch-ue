#!/bin/bash
# Explicit map: macOS may ignore the staged UECommandLine.txt; Blockout remains the project's default.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
GAME="$HERE/AshenWatch.app/Contents/MacOS/AshenWatch"
if [ ! -x "$GAME" ]; then GAME="$HERE/../Saved/FullMigration/Archive/Mac/AshenWatch.app/Contents/MacOS/AshenWatch"; fi
if [ ! -x "$GAME" ]; then echo '请先运行 Tools/verify-playable-mac.sh package 创建测试包。' >&2; exit 1; fi
# This Development archive can receive an AppKit open event before UE's Binned3/LLM
# tag stack is initialized. Use UE's supported macOS system allocator for this process;
# no bypass of code signing/sandbox, no hidden retry and no machine-wide settings.
exec "$GAME" /Game/Maps/ThreePlayable -ansimalloc "$@"
