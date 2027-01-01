# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Sly2 Open Co-op contributors
# Our own icon: python icon.py  -> big.svg/small.svg, PNGs (Edge draws them), launcher.ico, sheet.png
import subprocess,os,io,struct,tempfile
from PIL import Image
H=os.path.dirname(os.path.abspath(__file__));N='#0b1230'
def both(s):return s+f'<g transform="matrix(-1 0 0 1 512 0)">{s}</g>'
def head(o):
    ear=f'<path d="M318 178C330 118 366 74 412 62C432 112 424 184 386 236Z" fill="#7d8aa8" stroke="{N}" stroke-width="{o}" stroke-linejoin="round"/><path d="M346 176C356 138 376 112 398 102C406 138 400 176 378 206Z" fill="{N}"/>'
    half='C306 142 350 156 380 190C410 226 422 262 458 300L416 306L432 350L384 350C352 396 304 428 256 436'
    left='C208 428 160 396 128 350L80 350L96 306L54 300C90 262 102 226 132 190C162 156 206 142 256 142Z'
    face=f'<path d="M256 142{half}{left}" fill="url(#fur)" stroke="{N}" stroke-width="{o}" stroke-linejoin="round"/>'
    pale=both('<path d="M256 262C276 214 338 196 378 226C404 246 418 276 440 298L404 304L416 338L372 338C340 380 300 408 256 416Z" fill="#eef3ff"/>')
    mask=both(f'<path d="M256 270C282 232 334 220 368 244C392 262 404 286 420 304C392 336 338 350 304 330C282 318 272 304 256 304Z" fill="{N}"/>')
    stripe=f'<path d="M228 142L284 142L264 262L248 262Z" fill="#46527a"/>'
    eye=both(f'<path d="M286 288L370 258C374 294 346 318 318 314C300 312 288 302 286 288Z" fill="#ffc92e"/><ellipse cx="331" cy="288" rx="10" ry="17" fill="{N}"/><circle cx="337" cy="280" r="5" fill="#fff"/>')
    nose=f'<path d="M222 336C240 324 272 324 290 336C290 358 270 370 256 370C242 370 222 358 222 336Z" fill="{N}"/><path d="M256 366V384M206 380C236 398 284 398 316 368" fill="none" stroke="{N}" stroke-width="9" stroke-linecap="round"/>'
    return both(ear)+face+pale+stripe+mask+eye+nose
defs='<defs><linearGradient id="fur" x2="0" y2="1"><stop stop-color="#a9b6d2"/><stop offset="1" stop-color="#74819f"/></linearGradient><linearGradient id="bg" x2="0" y2="1"><stop stop-color="#3f8dff"/><stop offset="1" stop-color="#1a3fb0"/></linearGradient><linearGradient id="au" x1="0" y1="1" x2="0" y2="0"><stop stop-color="#ffe071"/><stop offset="1" stop-color="#f0a818"/></linearGradient></defs>'
cane='M424 482L150 118C122 78 70 74 48 108C32 134 44 160 66 166'
def canes():
    c=f'<path d="{cane}" fill="none" stroke="{N}" stroke-width="58" stroke-linecap="round"/><path d="{cane}" fill="none" stroke="url(#au)" stroke-width="32" stroke-linecap="round"/>'
    return '<g transform="matrix(1 0 0 -1 0 520)">'+both(c)+'</g>'
svg=lambda b:f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" width="512" height="512">{defs}{b}</svg>'
disc=f'<circle cx="256" cy="262" r="226" fill="url(#bg)" stroke="{N}" stroke-width="16"/>'
big=svg(disc+canes()+f'<g transform="translate(256 262) scale(.86) translate(-256 -256)">{head(18)}</g>')
small=svg('<circle cx="256" cy="256" r="248" fill="url(#bg)"/>'+f'<g transform="translate(256 268) scale(1.12) translate(-256 -250)">{head(22)}</g>')
edge=[p for p in(r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe',r'C:\Program Files\Microsoft\Edge\Application\msedge.exe') if os.path.exists(p)][0]
def draw(n,s):
    open(f'{H}/{n}.svg','w').write(s);html=f'{H}/{n}.html';open(html,'w').write('<style>*{margin:0;overflow:hidden}</style>'+s)
    subprocess.run([edge,'--headless=new','--disable-gpu','--hide-scrollbars','--default-background-color=00000000','--force-device-scale-factor=2','--window-size=512,512',f'--user-data-dir={tempfile.gettempdir()}/slyicon',f'--screenshot={H}/{n}.png','file:///'+html.replace('\\','/')],capture_output=True,timeout=60);os.remove(html)
    return Image.open(f'{H}/{n}.png').convert('RGBA')
B,S=draw('big',big),draw('small',small);print(B.size,B.getpixel((2,2)))
im={n:(S if n<=24 else B).resize((n,n),Image.LANCZOS) for n in(16,20,24,32,40,48,64,128,256)}
data=[]
for n,i in im.items():
    if n==256:b=io.BytesIO();i.save(b,'PNG');d=b.getvalue()
    else:
        px=i.transpose(Image.FLIP_TOP_BOTTOM).tobytes('raw','BGRA');d=struct.pack('<IiiHHIIiiII',40,n,n*2,1,32,0,0,0,0,0,0)+px+bytes(((n+31)//32*4)*n)
    data.append((n,d))
o=6+16*len(data);out=struct.pack('<HHH',0,1,len(data))
for n,d in data:out+=struct.pack('<BBBBHHII',n%256,n%256,0,0,1,32,len(d),o);o+=len(d)
open(f'{H}/launcher.ico','wb').write(out+b''.join(d for _,d in data))
sh=Image.new('RGBA',(1180,620),'#202020');sh.paste('#f3f3f3',(0,310,1180,620))
for r in(0,310):
    x=20
    for n in(256,128,64,48,40,32,24,20,16):sh.alpha_composite(im[n],(x,r+20));x+=n+20
    x=700
    for n in(16,24,32):q=im[n].resize((n*5,n*5),0);sh.alpha_composite(q,(x,r+110));x+=n*5+10
sh.save(f'{H}/sheet.png')
