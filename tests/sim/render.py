import sys
from PIL import Image, ImageDraw, ImageFont
W,H=1920,1080
import os
# Segoe UI (the overlay's font) isn't on Linux: Liberation Sans is close in width, DejaVu Sans is the fallback.
FONT=next((f for f in ['/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf',
                       '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'] if os.path.exists(f)))
_img={}
_bd=None
def backdrop():
    """A stand-in for the game: a Vice City sunset with a skyline and the sea (drawn, no game art)."""
    global _bd
    if _bd: return _bd.copy()
    import random
    from PIL import ImageFilter
    rnd=random.Random(6); hz=int(H*0.64)
    bg=Image.new('RGBA',(W,H)); d=ImageDraw.Draw(bg)
    sky=[(0,(36,28,84)),(0.45,(160,64,128)),(0.80,(246,128,96)),(1.0,(255,190,120))]
    def lerp(stops,t):
        for (t0,c0),(t1,c1) in zip(stops,stops[1:]):
            if t<=t1: k=(t-t0)/(t1-t0); return tuple(int(a+(b-a)*k) for a,b in zip(c0,c1))
        return stops[-1][1]
    for y in range(hz): d.line([(0,y),(W,y)],fill=lerp(sky,y/hz)+(255,))
    for y in range(hz,H): t=(y-hz)/(H-hz); d.line([(0,y),(W,y)],fill=(int(60-40*t),int(52-30*t),int(96-40*t),255))
    glow=Image.new('RGBA',(W,H),(0,0,0,0)); ImageDraw.Draw(glow).ellipse([1180,hz-260,1560,hz+120],fill=(255,214,150,200))
    bg.alpha_composite(glow.filter(ImageFilter.GaussianBlur(60)))
    ImageDraw.Draw(bg).ellipse([1290,hz-150,1450,hz+10],fill=(255,236,190,255))
    sea=ImageDraw.Draw(bg)
    for i in range(60):
        y=hz+int((i/60)**1.6*(H-hz)); w=rnd.randint(40,260); x=1370+rnd.randint(-260,260)-w//2
        sea.line([(x,y),(x+w,y)],fill=(255,190,140,int(150*(1-i/60))),width=2)
    city=Image.new('RGBA',(W,H),(0,0,0,0)); cd=ImageDraw.Draw(city); x=-20
    while x<W*0.78:
        bw=rnd.randint(28,90); bh=rnd.randint(40,300) if rnd.random()<0.8 else rnd.randint(300,460)
        cd.rectangle([x,hz-bh,x+bw,hz],fill=(34,20,58,255))
        for wy in range(hz-bh+10,hz-8,14):
            for wx in range(x+6,x+bw-6,12):
                if rnd.random()<0.22: cd.rectangle([wx,wy,wx+4,wy+5],fill=(255,206,140,200))
        x+=bw+rnd.randint(2,14)
    for px in [700,860,1010,1700,1830]:
        cd.line([(px,hz),(px+18,hz-230)],fill=(24,14,40,255),width=7)
        for a in range(-160,170,40):
            import math
            ex=px+18+int(110*math.cos(math.radians(a-90))*1.2); ey=hz-230+int(50*math.sin(math.radians(a-90))+40)
            cd.line([(px+18,hz-230),(ex,ey)],fill=(24,14,40,255),width=9)
    bg.alpha_composite(city.filter(ImageFilter.GaussianBlur(1.2)))
    _bd=bg.filter(ImageFilter.GaussianBlur(2.5))
    return _bd.copy()
def render(src,dst,crop):
    bg=backdrop()
    layer=Image.new('RGBA',(W,H),(0,0,0,0))
    def flush():
        nonlocal bg, layer
        bg=Image.alpha_composite(bg,layer); layer=Image.new('RGBA',(W,H),(0,0,0,0))
    for line in open(src,encoding='utf-8',errors='replace'):
        p=line.rstrip('\n').split(' ')
        if p[0]=='R':
            x,y,w,h=[float(v) for v in p[1:5]]; c=int(p[5],16)
            ov=Image.new('RGBA',(W,H),(0,0,0,0)); ImageDraw.Draw(ov).rectangle([round(x*W),round(y*H),round((x+w)*W)-1,round((y+h)*H)-1],fill=((c>>24)&255,(c>>16)&255,(c>>8)&255,c&255))
            flush(); bg=Image.alpha_composite(bg,ov)
        elif p[0]=='T':
            x,y,size=[float(v) for v in p[1:4]]; c=int(p[4],16); a=int(p[5]); s=' '.join(p[6:])
            px=max(6,int(size*H)); f=ImageFont.truetype(FONT,int(px*0.93))
            ov=Image.new('RGBA',(W,H),(0,0,0,0)); ImageDraw.Draw(ov).text((x*W,y*H+1.079*px),s,font=f,fill=((c>>24)&255,(c>>16)&255,(c>>8)&255,c&255),anchor=['ls','ms','rs'][a])
            flush(); bg=Image.alpha_composite(bg,ov)
        elif p[0]=='I':
            path=p[1]; x,y,w,h,o=[float(v) for v in p[2:7]]
            if path not in _img: _img[path]=Image.open(path).convert('RGBA')
            im=_img[path].resize((max(1,round(w*W)),max(1,round(h*H))),Image.LANCZOS)
            flush(); bg.alpha_composite(im,(round(x*W),round(y*H)))
    flush()
    bg.crop(crop).save(dst)
menu=(0,30,600,800)
for n in sys.argv[1:]:
    crop=(0,0,W,H) if n.startswith('08') else menu
    render(f'run/{n}.txt',f'run/{n}.png',crop)
