# Generates the in-game bitmap fonts (fonts/*.dat and fonts/*.tga) from Liberation Sans Bold and Liberation Mono Bold.
# Usage: python3 tools/design/make_fonts.py <output_dir> [liberation_fonts_dir]
# Requires Pillow. Copy <output_dir>/fonts into pak/.
import struct, sys, os
from PIL import Image, ImageDraw, ImageFont
OUT=sys.argv[1]; os.makedirs(OUT+"/fonts",exist_ok=True)
LS=(sys.argv[2] if len(sys.argv)>2 else "/usr/share/fonts/truetype/liberation")+"/"
CFG=[("ariblk",16,LS+"LiberationSans-Bold.ttf",20),
     ("ariblk",27,LS+"LiberationSans-Bold.ttf",36),
     ("courbd",21,LS+"LiberationMono-Bold.ttf",24),
     ("courbd",30,LS+"LiberationMono-Bold.ttf",40)]
def ch(c):
    if c<32 or c==127: return None
    if 128<=c<160:
        try: return bytes([c]).decode("cp1252")
        except: return None
    return bytes([c]).decode("latin-1")
for name,pt,ttf,E in CFG:
    f=ImageFont.truetype(ttf,E)
    scale=(52.0 if name=="ariblk" else 48.0)/E
    pages=[Image.new("RGBA",(256,256),(255,255,255,0))]
    x=y=1; rowh=0
    glyphs=[]
    for c in range(256):
        s=ch(c)
        if s is None:
            glyphs.append((0,1,0,0,E//2,0,0,0,0,0,0,0)); continue
        adv=int(round(f.getlength(s)))
        if s==" ":
            glyphs.append((0,1,0,0,adv,0,0,0,0,0,0,0)); continue
        l,t,r,b=f.getbbox(s,anchor="ls")  # relative to baseline origin
        l=min(l,0) if l<0 else l
        left=max(l,0)
        w=r-0 if left>=0 else r
        w=max(r,1); h=b-t
        im=Image.new("L",(w,h),0)
        ImageDraw.Draw(im).text((0,-t),s,font=f,fill=255,anchor="ls")
        if w+2>256 or h+2>256: raise SystemExit("glyph too big")
        if x+w+1>256: x=1; y+=rowh+1; rowh=0
        if y+h+1>256:
            pages.append(Image.new("RGBA",(256,256),(255,255,255,0))); x=y=1; rowh=0
        rgba=Image.new("RGBA",(w,h),(255,255,255,0)); rgba.putalpha(im)
        pages[-1].paste(rgba,(x,y))
        desc=max(b,0)
        bottom=-(b)*64 if b>0 else 0
        glyphs.append((h,-t,bottom,left,adv,w,h,x/256,y/256,(x+w)/256,(y+h)/256,len(pages)-1))
        x+=w+1; rowh=max(rowh,h)
    dat=b""
    for g in glyphs:
        h,top,bot,pitch,xs,w,hh,s,t,s2,t2,pg=g
        sh=("fonts/%s_%d_%d.tga"%(name,pg,pt)).encode()
        dat+=struct.pack("<7i4fi32s",h,top,bot,pitch,xs,w,hh,s,t,s2,t2,0,sh)
    dat+=struct.pack("<f",scale)+name.encode().ljust(64,b"\0")
    open("%s/fonts/%s_%d.dat"%(OUT,name,pt),"wb").write(dat)
    for i,p in enumerate(pages):
        hdr=bytes.fromhex("000002000000000000000000000100012000")
        open("%s/fonts/%s_%d_%d.tga"%(OUT,name,i,pt),"wb").write(hdr+p.transpose(Image.FLIP_TOP_BOTTOM).tobytes())
        p.save("%s/prev_%s_%d_%d.png"%(OUT,name,i,pt))
    print(name,pt,len(pages),"pages",len(dat))
