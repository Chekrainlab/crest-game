# Собирает кадры проверки в один лист: python Scripts/sheet.py
from PIL import Image
W, H = 960, 540
s = Image.new('RGB', (W * 2, H * 3))
for i, n in enumerate([1, 2, 3, 4, 5, 6]):
    if not __import__('os').path.exists(f'Saved/Shots/play{n}.png'): continue
    s.paste(Image.open(f'Saved/Shots/play{n}.png').convert('RGB').resize((W, H)), ((i % 2) * W, (i // 2) * H))
s.save('Saved/Shots/sheet.jpg', quality=90)
