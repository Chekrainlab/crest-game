# Пишет на живую страницу Saved/Live: python Scripts/live.py "что делаю" [картинка]
import json, os, sys, time
from PIL import Image
D = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'Saved', 'Live'); P = os.path.join(D, 'state.json')
s = json.load(open(P, encoding='utf-8')) if os.path.exists(P) else {'log': [], 'pic': ''}
s['log'].insert(0, {'at': time.strftime('%H:%M:%S'), 'text': sys.argv[1]}); s['log'] = s['log'][:40]
if len(sys.argv) > 2:
    n = 'frame%d.jpg' % (int(time.time()) % 8)
    i = Image.open(sys.argv[2]).convert('RGB'); i.thumbnail((1600, 1600)); i.save(os.path.join(D, n), quality=88)
    s['pic'] = n + '?' + str(int(time.time()))
json.dump(s, open(P + '.new', 'w', encoding='utf-8'), ensure_ascii=False); os.replace(P + '.new', P)
