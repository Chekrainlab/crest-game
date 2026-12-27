#!/bin/bash
# Проверка звука без Unreal: Tests/sound.sh, запись в Intermediate/SimTest/ride.wav; Tests/sound.sh t — шторм, w — шторм без музыки, b — труба без музыки, c — труба с музыкой
cd "$(dirname "$0")"

OUT=../Intermediate/SimTest; mkdir -p $OUT
VC=$(ls -d /d/VSBuildTools/VC/Tools/MSVC/14.44.* | tail -1); KIT="/c/Program Files (x86)/Windows Kits/10"; V=10.0.26100.0
w() { cygpath -w "$1"; }
export INCLUDE="$(w "$VC/include");$(w "$KIT/Include/$V/ucrt");$(w "$KIT/Include/$V/um");$(w "$KIT/Include/$V/shared")"
export LIB="$(w "$VC/lib/x64");$(w "$KIT/Lib/$V/ucrt/x64");$(w "$KIT/Lib/$V/um/x64")"
export MSYS_NO_PATHCONV=1
"$VC/bin/Hostx64/x64/cl.exe" /nologo /std:c++20 /O2 /EHsc /W4 /utf-8 /Fe:$OUT/sound_test.exe /Fo:$OUT/ sound_test.cpp && $OUT/sound_test.exe $OUT/ride.wav "$@"
