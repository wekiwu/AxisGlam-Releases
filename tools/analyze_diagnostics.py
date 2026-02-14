import os,sys
try:
    from PIL import Image
except Exception as e:
    print('PIL_MISSING')
    sys.exit(2)
D=os.path.join(os.environ.get('TEMP','.'),'LaserAppDiagnostics')
if not os.path.isdir(D):
    print('NO_DIR')
    sys.exit(3)
files=sorted([f for f in os.listdir(D) if f.lower().endswith('.png')])
for f in files:
    p=os.path.join(D,f)
    im=Image.open(p).convert('RGBA')
    w,h=im.size
    px=im.load()
    total=w*h
    trans=0
    minx,miny=w,h
    maxx=maxy=0
    for y in range(h):
        for x in range(w):
            if px[x,y][3]==0:
                trans+=1
            else:
                if x<minx: minx=x
                if y<miny: miny=y
                if x>maxx: maxx=x
                if y>maxy: maxy=y
    if trans==total:
        bbox='ALL_TRANSPARENT'
    elif trans==0:
        bbox='NO_TRANSPARENCY'
    else:
        bbox=f'{minx},{miny}-{maxx},{maxy}'
    print(f, total, trans, bbox)
