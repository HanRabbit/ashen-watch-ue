#!/bin/bash
# A disposable second-watch playtest, not the normal campaign or its continue slot.
set -eu
here="$(cd "$(dirname "$0")" && pwd)"
app="$here/AshenWatch.app"
[ -x "$here/Play-ThreePlayable.command" ] && [ -d "$app" ] && [ -s "$here/second-dusk.json" ] || { echo '请将试玩启动器与完整的游戏包放在一起。'; exit 1; }
id=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$app/Contents/Info.plist")
base="$HOME/Library/Containers/$id/Data/Library/Caches/AshenReliefDemo"
mkdir -p "$base"
profile=$(mktemp -d "$base/watch.XXXXXXXX")
trap 'rm -rf "$profile"' EXIT
cp "$here/second-dusk.json" "$profile/checkpoint.json"
printf '这是独立的第二守试玩。选择「继续守夜」进入次日黄昏；不会读取或修改你的正式进度。\n'
"$here/Play-ThreePlayable.command" "-AshProfile=$profile"
