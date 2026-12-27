#!/bin/bash
# Собрать модели, материалы и уровень: Scripts/build.sh   (CREST_REIMPORT=SurferRig,Grid — перечитать модели)
cd "$(dirname "$0")/.."
timeout 280 "/d/UE_5.9/Engine/Binaries/Win64/UnrealEditor.exe" "D:\\projects\\crest-unreal\\CrestUnreal.uproject" -ExecCmds="py D:/projects/crest-unreal/Scripts/build.py" -RenderOffscreen -unattended -nosplash -nosound -stdout -FullStdOutLogOutput > build.log 2>&1
echo "exit $?"
grep -E "CREST|LogPython: Error|LogPython: Warning|Traceback|SyntaxError|error X|Failed to compile Material|Fatal|\.ush" build.log | cut -c1-300 | tail -${1:-40}
