"""Puts our pictures next to the fork's, over a bright and a dark background.
Run the tests and tools/fork-painter/build.ps1 first. usage: compare.py [part of a name]"""
import pathlib, sys
from PIL import Image, ImageChops, ImageStat
folder = pathlib.Path(__file__).parent.parent / 'build' / 'pictures'
want = sys.argv[1] if len(sys.argv) > 1 else ''
def over(image, color):
    under = Image.new('RGBA', image.size, color)
    return Image.alpha_composite(under, image).convert('RGB')
for fork in sorted(folder.glob('fork-*.png')):
    name = fork.name[5:]
    ours = folder / name
    if want not in name: continue
    if not ours.exists(): print(f'{name}: only from the fork'); continue
    a, b = Image.open(ours).convert('RGBA'), Image.open(fork).convert('RGBA')
    size = max(a.width, b.width), max(a.height, b.height)
    def fit(i):
        c = Image.new('RGBA', size); c.paste(i, ((size[0] - i.width) // 2, 0)); return c
    x, y = over(fit(a), (90, 120, 80, 255)), over(fit(b), (90, 120, 80, 255))
    difference = ImageChops.difference(x, y)
    print(f'{name}: ours {a.width}x{a.height}, fork {b.width}x{b.height}, average difference {sum(ImageStat.Stat(difference).mean) / 3:.2f} of 255')
    sheet = Image.new('RGB', (size[0] * 2 + 10, size[1]), (255, 0, 255))
    sheet.paste(x, (0, 0)); sheet.paste(y, (size[0] + 10, 0))
    sheet.save(folder / f'both-{name}')
