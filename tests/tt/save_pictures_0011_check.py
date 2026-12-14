# Issue 0011 regression check for save_pictures_0011.tt: the load list's slot pictures match their .tmb files.
#   py -3 tests/tt/save_pictures_0011_check.py <run dir> [save dir]
# Crops the three picture boxes of shots\list1.png (3840x2160) and correlates each (gray, 64x36) with the decoded .tmb
# (raw 320x180 RGB). PASS when every correlation > 0.7. Exit 0 pass, 1 fail, 2 no shot.
import glob, os, sys
import numpy as np
from PIL import Image

BOXES = [(608, 282, 1192, 610, 'bfsgame00a'), (608, 707, 1192, 1037, 'bfsgame00'), (608, 1133, 1192, 1464, 'bfsgame01')]  # x0,y0,x1,y1 at 3840x2160

def gray(im):
    return np.asarray(im.convert('L').resize((64, 36), Image.BILINEAR), dtype=np.float64)[:26]   # top 26 of 36 rows: the place name is drawn over the bottom

def main():
    run = sys.argv[1] if len(sys.argv) > 1 else '.'
    save = sys.argv[2] if len(sys.argv) > 2 else r'F:\Games\XB\work\fixtures\film-0027\save'
    shot = os.path.join(run, 'shots', 'list1.png')
    if not os.path.exists(shot): print('no shot', shot); return 2
    im = Image.open(shot).convert('RGB')
    if im.size != (3840, 2160): im = im.resize((3840, 2160))
    ok = True
    for x0, y0, x1, y1, name in BOXES:
        f = glob.glob(os.path.join(save, '**', name + '.tmb'), recursive=True)[0]
        ref = Image.frombytes('RGB', (320, 180), open(f, 'rb').read()[:172800])
        a, b = gray(im.crop((x0, y0, x1, y1))), gray(ref)
        c = 0.0 if a.std() < 1e-6 else float(np.corrcoef(a.ravel(), b.ravel())[0, 1])
        print('%-11s corr %.3f %s' % (name, c, 'ok' if c > 0.7 else 'FAIL'))
        ok &= c > 0.7
    print('PASS' if ok else 'FAIL'); return 0 if ok else 1

sys.exit(main())
