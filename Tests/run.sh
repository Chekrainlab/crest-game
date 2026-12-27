#!/bin/bash
# Быстрая сверка физики без запуска Unreal: Tests/run.sh; трюки и очки: Tests/run.sh tricks; камера: Tests/run.sh camera [log]
cd "$(dirname "$0")"
[ -f fixture.txt ] || (cd ../../crest-surf && node ../crest-unreal/Tests/fixture.mjs) || exit 1
OUT=../Intermediate/SimTest; OBJ=$OUT/${1:-sim}; mkdir -p $OUT $OBJ
VC=$(ls -d /d/VSBuildTools/VC/Tools/MSVC/14.44.* | tail -1); KIT="/c/Program Files (x86)/Windows Kits/10"; V=10.0.26100.0
w() { cygpath -w "$1"; }
export INCLUDE="$(w "$VC/include");$(w "$KIT/Include/$V/ucrt");$(w "$KIT/Include/$V/um");$(w "$KIT/Include/$V/shared")"
export LIB="$(w "$VC/lib/x64");$(w "$KIT/Lib/$V/ucrt/x64");$(w "$KIT/Lib/$V/um/x64")"
export MSYS_NO_PATHCONV=1
NAME=${1:-sim}
case $NAME in sim|tricks|camera|storm|boards) ;; *) echo "sim, tricks, camera, storm или boards; звук: Tests/sound.sh"; exit 2 ;; esac
"$VC/bin/Hostx64/x64/cl.exe" /nologo /std:c++20 /O2 /EHsc /W4 /utf-8 /Fe:$OUT/${NAME}_test.exe /Fo:$OBJ/ ${NAME}_test.cpp && $OUT/${NAME}_test.exe fixture.txt ${2:-}
