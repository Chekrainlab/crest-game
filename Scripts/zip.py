# Архив для друзей из Saved/Package/final: python Scripts/zip.py → Для друзей/Crest.zip
import os, zipfile
SRC, OUT = 'Saved/Package/final/Windows', 'Для друзей/Crest.zip'
README = '''ГРЕБЕНЬ — сёрфинг на огромной волне

КАК ЗАПУСТИТЬ
1. Распакуй весь архив в любую папку. Прямо из архива игра не запустится.
2. Запусти Crest.exe
3. Если Windows пишет, что защитила компьютер: это потому, что у игры нет платной
   подписи издателя. Нажми «Подробнее», потом «Выполнить в любом случае».
4. Первый запуск чуть дольше обычного: видеокарта готовит картинку.

УПРАВЛЕНИЕ
Пробел            грести (держать), встать на доску, на волне: оттолкнуться
A и D             поворот, W и S: вес вперёд и назад
Shift             присесть
Мышь              осмотреться, правая кнопка: камера прямо
T                 погода: день, закат, шторм
1, 2, 3           высота волны
E                 ехать в другую сторону
B                 сменить доску: короткая, «рыба», лонгборд
R                 заново
M и N             музыка и море
Esc               пауза,  F11: окно или весь экран,  F10: выход
Начни с обучения, оно короткое.

ЧТО НУЖНО
Windows 10 или 11 (64 бита) и видеокарта с DirectX 12.
На GeForce GTX 1660 Super игра идёт 60 кадров в секунду в 1920x1080.
Если тормозит: Настройки, Картинка, «быстрая».

------------------------------------------------------------
CREST: unzip everything, run Crest.exe. The first launch takes a little longer.
Space: paddle (hold), stand up, push off. A/D: turn. W/S: weight. Shift: crouch.
Mouse: look around. T: weather. B: board. R: restart. Esc: pause. F10: quit.
Language: Settings (Настройки), Language (Язык).

------------------------------------------------------------
УСЛОВИЯ. Игра бесплатна, играть и делиться архивом целиком можно. Игра дана «как есть»,
без каких-либо гарантий; автор и Epic Games не отвечают за возможный ущерб. Доставать из неё
материалы Unreal Engine для своих проектов нельзя.
TERMS. The game is free to play and to share as a whole archive. The game and the Unreal Engine
technology in it are provided "as is": all representations, warranties, conditions and liabilities
of the author and of Epic Games are disclaimed. Do not extract Unreal Engine content for other projects.
Crest uses Unreal(R) Engine. Unreal(R) is a trademark or registered trademark of Epic Games, Inc.
in the United States of America and elsewhere. Unreal(R) Engine, Copyright 1998 - 2026, Epic Games, Inc.
All rights reserved.
'''
os.makedirs('Для друзей', exist_ok=True)
with zipfile.ZipFile(OUT + '.new', 'w', zipfile.ZIP_DEFLATED, compresslevel=6) as z:
    z.writestr('Crest/Прочти меня.txt', '\ufeff' + README.replace('\n', '\r\n'), zipfile.ZIP_DEFLATED)
    for d, _, files in os.walk(SRC):
        for f in files:
            p = os.path.join(d, f); r = os.path.relpath(p, SRC).replace('\\', '/')
            if r.startswith('Manifest_') or r.endswith('.pdb') or '/Saved/' in r: continue
            z.write(p, 'Crest/' + ('Crest.exe' if r == 'CrestUnreal.exe' else r))
with open(OUT + '.new', 'r+b') as f: os.fsync(f.fileno())  # свет может отключиться в любой момент
os.replace(OUT + '.new', OUT)
with zipfile.ZipFile(OUT) as z: assert z.testzip() is None; print(len(z.namelist()), 'файлов,', os.path.getsize(OUT) // 2**20, 'МБ')
