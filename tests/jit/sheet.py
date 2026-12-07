import sys,os
from PIL import Image
p,g=sys.argv[1],sys.argv[2]
W,H=192,152
S=Image.new('RGB',(W*10,H*2))
for r,v in enumerate(('nj','jt')):
    d=f'/tmp/h3/res/{p}_{v}_{g}'
    for i in range(10):
        f=f'{d}/f{(i+1)*1000:05d}.ppm'
        if os.path.exists(f): S.paste(Image.open(f).resize((W,H)),(i*W,r*H))
S.save(f'/tmp/h3/res/sheet_{p}_{g}.png')
