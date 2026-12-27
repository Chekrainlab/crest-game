# Собирает снимки экранов в листы Saved/Shots/uisheet*.jpg после Scripts/play.sh ui
from PIL import Image
import glob
f = sorted(glob.glob('Saved/Shots/ui_*.png')); W, H = 960, 540
for k in range(0, len(f), 4):
    part = f[k:k + 4]
    s = Image.new('RGB', (W * 2, H * ((len(part) + 1) // 2)))
    for i, n in enumerate(part): s.paste(Image.open(n).convert('RGB').resize((W, H)), ((i % 2) * W, (i // 2) * H))
    s.save(f'Saved/Shots/uisheet{k // 4}.jpg', quality=90)
