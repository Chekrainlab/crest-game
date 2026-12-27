#!/bin/bash
# Собрать игру отдельной программой: Scripts/package.sh check — с журналом, для проверки (Saved/Package/check); Scripts/package.sh final — для друзей (Saved/Package/final)
# final берёт ресурсы, приготовленные check, поэтому запускать после него
cd "$(dirname "$0")/.."
export MSYS_NO_PATHCONV=1
case "$1" in
  check) MODE="-clientconfig=Development -cook" ;;
  final) MODE="-clientconfig=Shipping -skipcook -nodebuginfo" ;;
  *) echo "check или final"; exit 2 ;;
esac
OUT="D:\\projects\\crest-unreal\\Saved\\Package\\$1"
rm -rf "Saved/Package/$1"
cmd /c "D:\\UE_5.9\\Engine\\Build\\BatchFiles\\RunUAT.bat BuildCookRun -project=D:\\projects\\crest-unreal\\CrestUnreal.uproject -noP4 -utf8output -unattended -installed -platform=Win64 $MODE -build -stage -pak -iostore -compressed -prereqs -package -archive -archivedirectory=$OUT -stagingdirectory=D:\\projects\\crest-unreal\\Saved\\Package\\stage_$1" > package.log 2>&1
code=$?
grep -E "error|Error:|BUILD (SUCCESSFUL|FAILED)|AutomationTool exiting|Success - |Failure - " package.log | cut -c1-260 | sort -u | tail -30
exit $code
