#!/bin/bash
# Кадры заезда листом и на живую страницу: Scripts/look.sh имя "подпись" [ключи игры]
cd "$(dirname "$0")/.."
N=$1; T=$2; shift 2
python Scripts/live.py "$T: запускаю заезд, окно игры на экране"
Scripts/play.sh see "$@" | grep -E "exit|rror|\.ush"
python Scripts/sheet.py && cp Saved/Shots/sheet.jpg Saved/Shots/sheet_$N.jpg && python Scripts/live.py "$T: готовы кадры" Saved/Shots/sheet_$N.jpg
