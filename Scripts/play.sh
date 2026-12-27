#!/bin/bash
# Проверка игры без человека. Scripts/play.sh shots — кадры в Saved/Shots/play*.png; Scripts/play.sh see — то же в окне на экране; Scripts/play.sh ui — все экраны в Saved/Shots/ui_*.png; Scripts/play.sh fps — скорость
cd "$(dirname "$0")/.."
export MSYS_NO_PATHCONV=1
case "$1" in
  shots) MODE="-CrestShots -BENCHMARK -FPS=60 -RenderOffscreen -nosound"; rm -f Saved/Shots/play*.png ;;
  see) MODE="-CrestShots -BENCHMARK -FPS=60 -windowed -nosound"; rm -f Saved/Shots/play*.png ;;
  ui) MODE="-CrestUi -BENCHMARK -FPS=60 -windowed -nosound"; rm -f Saved/Shots/ui_*.png ;;
  fps) MODE="-CrestFps -windowed" ;;
esac
shift
timeout 280 "/d/UE_5.9/Engine/Binaries/Win64/UnrealEditor.exe" "D:\\projects\\crest-unreal\\CrestUnreal.uproject" /Game/Maps/Giant -game $MODE -ResX=1920 -ResY=1080 -nosplash -unattended -stdout -FullStdOutLogOutput "$@" > game.log 2>&1
echo "exit $?"
grep -E "LogCrest|error X|Failed to compile Material|Fatal|\.ush|Assertion|Error: " game.log | grep -v "Condition failed" | cut -c1-300 | tail -30
