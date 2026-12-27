#!/bin/bash
# Пересобрать тело сёрфера: Scripts/human.sh (без видеокарты, около минуты)
cd "$(dirname "$0")/.."
export MSYS_NO_PATHCONV=1
timeout 280 "/d/UE_5.9/Engine/Binaries/Win64/UnrealEditor.exe" "D:\\projects\\crest-unreal\\CrestUnreal.uproject" -ExecCmds="py D:/projects/crest-unreal/Scripts/human.py" -EnablePlugins=MetaHumanCharacter,SkeletalMeshModelingTools,MeshModelingToolset -nullrhi -nosound -unattended -nosplash -stdout -FullStdOutLogOutput > human.log 2>&1
echo "exit $?"
grep -E "CREST|LogPython: Error|Error:|Fatal|Assertion" human.log | cut -c1-260
