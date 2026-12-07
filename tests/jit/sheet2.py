import sys,os
from PIL import Image
p=sys.argv[1]; W,H=160,120
s=Image.new('RGB',(W*10,H*4))
for r,v in enumerate(('nj','jt')):
    for k in range(20):
        f=f'/tmp/h3/res/alc_{p}_{v}/f{(k+1)*500:05d}.ppm'
        if os.path.exists(f): s.paste(Image.open(f).convert('RGB').resize((W,H)),((k%10)*W,(r*2+k//10)*H))
s.save(f'/tmp/h3/res/alcsheet_{p}.png')
