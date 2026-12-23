# pictures of the installer and of the guide (run by hand when an effect changes its face)
from PIL import Image, ImageDraw, ImageFilter, ImageFont
import math, os, sys
S='/tmp/snaps/'; H='/home/claude/'
SRC={'potal':H+'compresseur/docs/screenshot.png','laabal':H+'eq/docs/screenshot.png','cellal':'/tmp/cs/cellal.png','denoise':H+'denoise/docs/screenshot.png','deesser':S+'diagnostic-musique-deesser/snapshots/deesser.png',
'koravox':'/mnt/user-data/outputs/KoraVox 2 - page Autotune.png','yowell':H+'YO WELL 1.3.png','kossam':S+'kodde-e-kossam/snapshots/kossam_foule.png','tempo':S+'diagnostic-musique-tempo/snapshots/tempo.png','mbaawka':H+'MBAAWKA 1.1 blanc.png'}
exec(open('/tmp/compose.py').read().split("\nmake('cellal'")[0])
os.makedirs('docs/images',exist_ok=True)
im={k:Image.open(v).convert('RGB') for k,v in SRC.items()}
for k,a in im.items():
    b=a.copy(); b.thumbnail((900,900),Image.LANCZOS); b.save(f'docs/images/{k}.jpg',quality=86)
F=lambda s,b=True: ImageFont.truetype('/usr/share/fonts/truetype/google-fonts/Poppins-Bold.ttf' if b else '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',s)
COL=['#7db8ff','#f0c869','#ff9a3d','#b48cff','#4fd1b5','#39a9f0','#ffb21f','#c8324f','#e08a4a','#f2f2f2']
def icon():
    n=4; t=brushed(256,256,(0x50,0x53,0x59),(0x14,0x15,0x18)).resize((1024,1024),Image.LANCZOS); d=ImageDraw.Draw(t); c=512; R=400
    d.ellipse([c-R-34,c-R-34,c+R+34,c+R+34],fill=(12,13,15))
    for i,k in enumerate(COL): d.arc([c-R,c-R,c+R,c+R],-90+i*36+3,-90+(i+1)*36-3,fill=k,width=78)
    p=im['potal']; kn=p.crop((95,295,310,522)); kn=kn.resize((600,int(600*kn.height/kn.width)),Image.LANCZOS)
    m=Image.new('L',kn.size,0); ImageDraw.Draw(m).ellipse([8,8,kn.width-8,kn.height-8],fill=255); m=m.filter(ImageFilter.GaussianBlur(5)); t.paste(kn,(c-kn.width//2,c-kn.height//2),m)
    t=t.resize((256,256),Image.LANCZOS); o=Image.new('RGBA',(256,256),(0,0,0,0)); o.paste(t,(0,0),rmask((256,256),54)); ImageDraw.Draw(o).rounded_rectangle([1,1,254,254],54,outline=(0x9a,0xa0,0xaa,255),width=3); return o
ic=icon(); A='installer/assets/'; ic.save(A+'pack.ico',sizes=[(n,n) for n in (16,20,24,32,40,48,64,96,128,256)])
for s in (55,64,69,83,92,110,119,138):
    a=Image.new('RGB',(s,s),(255,255,255)); i=ic.resize((s,s),Image.LANCZOS); a.paste(i,(0,0),i); a.save(A+f'small_{s}.bmp')
k=2; bg=brushed(410,785,(0x34,0x36,0x3b),(0x0b,0x0c,0x0e),7).resize((820,1570),Image.NEAREST); d=ImageDraw.Draw(bg)
i=ic.resize((230,230),Image.LANCZOS); bg.paste(i,(295,34),i)
def ctext(y,t,f,fill):
    w=d.textlength(t,font=f); d.text(((820-w)/2+2,y+3),t,font=f,fill=(0,0,0)); d.text(((820-w)/2,y),t,font=f,fill=fill)
ctext(276,'DIAGNOSTIC MUSIC',F(62),(244,246,250)); ctext(356,'10 effets   ·   Made By Khus',F(30),(0x9c,0xca,0xff))
for x in range(-20,840,30):   # Sahel band
    y=432; d.line([(x,y),(x+15,y-9),(x+30,y),(x+15,y+9),(x,y)],fill=(0xf0,0xc8,0x69),width=2); d.ellipse([x+12,y-3,x+18,y+3],fill=(0x7d,0xb8,0xff))
order=['potal','laabal','koravox','yowell','kossam','denoise','deesser','tempo','cellal','mbaawka']
for n,q in enumerate(order):
    a=im[q]; w=370; a=a.resize((w,int(w*a.height/a.width)),Image.LANCZOS); a=a.crop((0,0,w,205)); x=26+(n%2)*398; y=466+(n//2)*220
    sh=Image.new('RGBA',(w+30,235),(0,0,0,0)); ImageDraw.Draw(sh).rounded_rectangle([12,14,w+18,221],14,fill=(0,0,0,150)); sh=sh.filter(ImageFilter.GaussianBlur(6)); bg.paste(sh,(x-15,y-12),sh); bg.paste(a,(x,y),rmask(a.size,12))
for w,h in ((164,314),(205,393),(246,471),(287,550),(328,628),(410,785)): bg.resize((w,h),Image.LANCZOS).save(A+f'wizard_{w}.bmp')
p=Image.new('RGB',(1080,800),(60,62,66)); p.paste(bg.resize((410,785),Image.LANCZOS),(0,8)); p.paste(ic,(450,30),ic)
for j,s in enumerate((64,48,32,16)): q=ic.resize((s,s),Image.LANCZOS); p.paste(q,(450+j*70,310),q)
p.save('/tmp/art.png'); bg.resize((820,1570)).save('/tmp/pack_visuel.png')
