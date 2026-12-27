#!/bin/bash
# Собрать C++ код игры для редактора: Scripts/compile.sh
cd "$(dirname "$0")/.."
cmd //c "D:\\UE_5.9\\Engine\\Build\\BatchFiles\\Build.bat CrestUnrealEditor Win64 Development -Project=D:\\projects\\crest-unreal\\CrestUnreal.uproject -WaitMutex -NoHotReload" > compile.log 2>&1
code=$?
grep -E "error|warning|Error|Result|Total exec|Visual Studio|toolchain" compile.log | cut -c1-300 | head -40
exit $code
