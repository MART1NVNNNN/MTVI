#!/usr/bin/env python3
"""MTVI neon gauge skins: three shapes (arch, dial, bar) in seven colours. Original artwork by MTVI, GPL-3.0-or-later. Usage: make_neon.py <skins folder>"""
import cairocffi as C, math, os, sys
from PIL import Image, ImageFilter, ImageChops
W,H=900,450; CX,CY,R=450,650,606; N=40
COL={'purple':(178,92,255),'blue':(70,140,255),'cyan':(34,226,255),'green':(52,240,138),'red':(255,62,78),'orange':(255,154,44),'pink':(255,92,200)}
def draw(fn,w=W,h=H,ox=0,oy=0):
    s=C.ImageSurface(C.FORMAT_ARGB32,w,h); c=C.Context(s); c.translate(-ox,-oy); c.set_line_cap(C.LINE_CAP_ROUND); c.set_line_join(C.LINE_JOIN_ROUND); fn(c); s.flush()
    b=Image.frombuffer('RGBa',(w,h),bytes(s.get_data()),'raw','BGRa',s.get_stride(),1); return b.convert('RGBA')
def glow(im,rad,k=1.0): # the light around: blurred alpha in the same colour, under the sharp drawing
    p=im.convert('RGBa'); w,h=p.size; q=p.resize((max(1,w//4),max(1,h//4)),Image.BOX).filter(ImageFilter.GaussianBlur(rad/4)).resize((w,h),Image.BILINEAR)
    q=q.point(lambda v:min(255,int(v*k))); a=q.getchannel(3); inv=ImageChops.invert(p.getchannel(3)); ch=[ImageChops.add(x,ImageChops.multiply(y,inv)) for x,y in zip(p.split(),q.split())]; return Image.merge('RGBa',ch).convert('RGBA')
def save(im,p,n=0): (im.quantize(n,method=Image.Quantize.FASTOCTREE,dither=Image.Dither.NONE).convert('RGBA') if n else im).save(p)
def save2(im,p,a,b): # two colours at full smoothness of the glow: 128 steps of see-through for each
    import numpy as np
    x=np.asarray(im).astype(int); d=lambda c:((x[...,:3]-np.array(c))**2).sum(2); i=(x[...,3]+1)//2; i=np.minimum(i,127)+128*(d(b)<d(a)); q=Image.fromarray(i.astype('uint8'),'P'); q.putpalette(list(a)*128+list(b)*128); q.info['transparency']=bytes([min(255,k*2) for k in range(128)]*2); q.convert('RGBA').save(p)
def f(c): return tuple(v/255 for v in c)
def ang(i): return math.radians(-90-37+74*i/N) # along the arch
def seg(c,i,r0=548,r1=582):
    a0=ang(i+.16); a1=ang(i+.84); c.new_path(); c.arc(CX,CY,r1,a0,a1); c.arc_negative(CX,CY,r0,a1,a0); c.close_path()
def body(c):
    a=math.radians(41.6); c.new_path(); c.arc(CX,CY,R,-math.pi/2-a,-math.pi/2+a); x1=CX+R*math.sin(a); c.line_to(x1-6,372); c.curve_to(x1-10,408,x1-28,424,x1-62,424); c.line_to(2*CX-x1+62,424); c.curve_to(2*CX-x1+28,424,2*CX-x1+10,408,2*CX-x1+6,372); c.close_path()
def ic_pump(c,x,y): c.rectangle(x-8,y-9,11,18); c.fill(); c.set_line_width(2.4); c.move_to(x+4,y-5); c.line_to(x+8,y-1); c.line_to(x+8,y+6); c.stroke()
def ic_temp(c,x,y): c.set_line_width(4.5); c.move_to(x,y-9); c.line_to(x,y+3); c.stroke(); c.arc(x,y+5,5,0,7); c.fill()
def ic_car(c,x,y): c.move_to(x-12,y+5); c.line_to(x-12,y); c.line_to(x-7,y-1); c.line_to(x-3,y-7); c.line_to(x+5,y-7); c.line_to(x+9,y-1); c.line_to(x+12,y+1); c.line_to(x+12,y+5); c.close_path(); c.fill(); [ (c.arc(x+d,y+6,3.2,0,7),c.fill()) for d in (-6,7)]
def ic_l(c,x,y,d=-1): c.move_to(x+13*d,y); c.line_to(x+1*d,y-11); c.line_to(x+1*d,y-5); c.line_to(x-11*d,y-5); c.line_to(x-11*d,y+5); c.line_to(x+1*d,y+5); c.line_to(x+1*d,y+11); c.close_path(); c.fill()
def ic_beam(c,x,y,hi):
    c.new_path(); c.arc(x+1,y,9,-math.pi/2,math.pi/2); c.close_path(); c.fill(); c.set_line_width(2.2)
    for k in range(3): yy=y-6+6*k; c.move_to(x-3,yy); c.line_to(x-13,yy+(0 if hi else 3.5)); c.stroke()
def ic_hb(c,x,y): c.set_line_width(2.2); c.arc(x,y,8.5,0,7); c.stroke(); c.arc(x,y,12.5,math.radians(130),math.radians(230)); c.stroke(); c.arc(x,y,12.5,math.radians(-50),math.radians(50)); c.stroke(); c.move_to(x-2.5,y+5); c.line_to(x-2.5,y-4.5); c.line_to(x+1,y-4.5); c.curve_to(x+5,y-4.5,x+5,y+.8,x+1,y+.8); c.line_to(x-2.5,y+.8); c.stroke()
def ic_tyre(c,x,y): c.set_line_width(2.4); c.arc(x,y-1,10,math.radians(-240),math.radians(60)); c.stroke(); c.move_to(x-9,y+10); c.line_to(x+9,y+10); c.stroke(); c.move_to(x,y-6); c.line_to(x,y+1); c.stroke(); c.arc(x,y+5,1.4,0,7); c.fill()
def ic_eng(c,x,y): c.set_line_width(2.2); c.arc(x,y+1,9,math.radians(-55),math.radians(235)); c.stroke(); c.move_to(x,y-11); c.line_to(x,y-2); c.stroke()
def ic_bolt(c,x,y): c.move_to(x+3,y-12); c.line_to(x-7,y+2); c.line_to(x-1,y+2); c.line_to(x-3,y+12); c.line_to(x+7,y-2); c.line_to(x+1,y-2); c.close_path(); c.fill()
G=(60,226,110); B=(76,141,255); RD=(255,64,56); AM=(255,176,32); TY=394
LAMP={'indicator_left':(318,lambda c,x,y:ic_l(c,x,y,-1),G,'indicator_left'),'headlights':(366,lambda c,x,y:ic_beam(c,x,y,False),G,'headlights'),'high_beam':(408,lambda c,x,y:ic_beam(c,x,y,True),B,'high_beam'),'handbrake':(450,ic_hb,RD,'handbrake'),'tyre':(492,ic_tyre,AM,'tyre_flat'),'engine_off':(534,ic_eng,RD,'engine_off'),'indicator_right':(582,lambda c,x,y:ic_l(c,x,y,1),G,'indicator_right')}
BARS=[(150,'fuel_level',ic_pump,'fuel_low'),(206,'temp_level',ic_temp,'overheat'),(262,'body_level',ic_car,'body_low')]; BY,BH=232,112; GX,GY=726,290
def make(root,name,col):
    d=os.path.join(root,'neon-arch-'+name); os.makedirs(d,exist_ok=True); k=f(col); top=(255,70,60) if name not in('red','orange') else (255,255,255)
    def glass(c):
        body(c); g=C.LinearGradient(0,40,0,430); g.add_color_stop_rgba(0,.075,.08,.10,.93); g.add_color_stop_rgba(1,.02,.022,.03,.90); c.set_source(g); c.fill()
        c.set_line_width(1.2)
        for i in range(N): seg(c,i); c.set_source_rgba(*(f(top) if i>=N*.86 else k),.13); c.fill()
        for x,_,ic,_2 in BARS:
            for j in range(10): c.rectangle(x-13,BY+BH-(j+1)*BH/10+1.5,26,BH/10-3); c.set_source_rgba(*k,.13); c.fill()
            c.set_source_rgba(.78,.80,.86,.85); ic(c,x,BY+BH+22)
        c.set_source_rgba(1,1,1,.10)
        for x,ic,_,_2 in LAMP.values(): ic(c,x,TY)
        ic_bolt(c,632,250); c.rectangle(624,268,16,76); c.fill()
    def lines(c):
        c.set_source_rgba(*k,1); c.set_line_width(3.2); a=math.radians(39.5); c.new_path(); c.arc(CX,CY,R-7,-math.pi/2-a,-math.pi/2+a); c.stroke()
        for s in(-1,1): c.move_to(CX+s*150,417); c.line_to(CX+s*318,417); c.stroke()
        c.set_line_width(4); c.arc(GX,GY,56,math.radians(125),math.radians(415)); c.stroke()
    base=draw(glass); base.alpha_composite(glow(draw(lines),16,1.5)); save(base,d+'/panel.png')
    ax,ay,aw,ah=60,44,780,190
    for n in range(N+1):
        def on(c):
            for i in range(n):
                hot=i>=N*.86; q=f(top) if hot else k; seg(c,i); c.set_source_rgba(*q,1); c.fill()
        save2(glow(draw(on,aw,ah,ax,ay),12,1.15),f'{d}/rpm_{n:02d}.png',col,top)
    for n in range(21):
        def bar(c):
            for j in range(10):
                p=min(1,max(0,n/2-j)); 
                if p>0: c.rectangle(17,20+BH-(j+1)*BH/10+1.5,26,BH/10-3); c.set_source_rgba(*k,p); c.fill()
        save(glow(draw(bar,60,int(BH+40)),8,1),f'{d}/bar_{n:02d}.png',64)
        def nb(c):
            h=76*n/20; c.rectangle(22,20+76-h,16,h); c.set_source_rgba(.45,.85,1,1); c.fill()
        save(glow(draw(nb,60,116),8,1),f'{d}/nos_{n:02d}.png',48)
    for nm,(x,ic,cc,_) in LAMP.items(): save(glow(draw(lambda c:(c.set_source_rgba(*f(cc),1),ic(c,30,30)),60,60),8,1.1),f'{d}/lamp_{nm}.png',64)
    for (x,_,ic,_2),nm in zip(BARS,('fuel','temp','body')): save(glow(draw(lambda c:(c.set_source_rgba(*f(RD),1),ic(c,30,30)),60,60),8,1.1),f'{d}/low_{nm}.png',64)
    save(glow(draw(lambda c:(c.set_source_rgba(.45,.85,1,1),ic_bolt(c,30,30)),60,60),8,1.1),d+'/lamp_nitro.png',64)
    def sh(c):
        c.set_source_rgba(1,1,1,1); c.set_line_width(5); a=math.radians(39.5); c.arc(CX,CY,R-7,-math.pi/2-a,-math.pi/2+a); c.stroke()
    save(glow(draw(sh,W,260),18,1.6),d+'/shift.png',0)
    L=[dict(Image='panel.png'),dict(Frames='rpm_%02d.png',Count=N+1,Value='rpm_frac',Scale=N,Blend=0,X=ax,Y=ay,W=aw,H=ah),dict(Image='shift.png',Visible='shift',X=0,Y=0,W=W,H=260)]
    for (x,v,_,low),nm in zip(BARS,('fuel','temp','body')):
        b=dict(Frames='bar_%02d.png',Count=21,Value=v,Scale=20,X=x-30,Y=BY-20,W=60,H=int(BH+40)); 
        if v=='fuel_level': b['Visible']='fuel_on'
        L+=[b,dict(Image=f'low_{nm}.png',Visible=low,X=x-30,Y=BY+BH+22-30,W=60,H=60)]
    L+=[dict(Frames='nos_%02d.png',Count=21,Value='nitro_level',Scale=20,Visible='nitro',X=602,Y=248,W=60,H=116),dict(Image='lamp_nitro.png',Visible='nitro',X=602,Y=220,W=60,H=60)]
    for nm,(x,_,_2,v) in LAMP.items(): L.append(dict(Image=f'lamp_{nm}.png',Visible=v,X=x-30,Y=TY-30,W=60,H=60))
    fw='..\\fonts\\montserrat-white'
    L+=[dict(Text='%.0f',Value='speed',Font=fw,X=450,Y=168,Size=150,Color='FFFFFFFF'),dict(Names='km/h,mph',Value='mph',Font=fw,X=450,Y=316,Size=32,Color='FFFFFFFF'),
        dict(Names='R,N,1,2,3,4,5,6,7,8,9,10',Value='gear',Font=fw,AltFont='..\\fonts\\montserrat-red',AltWhen='shift_on',X=GX,Y=GY-42,Size=84,Color='FFFFFFFF',AltColor='FF4038FF'),dict(Names='AUTO,MANUAL',Value='manual',Font='..\\fonts\\montserrat-grey',X=GX,Y=350,Size=22,Color='C8CCD8FF')]
    write(d,'Neon arch '+name,W,H,L)

# ---- the two slim shapes. Pictures that do not take the colour live once, in neon-common
IT='..\\fonts\\mtvi-slant'; MW='..\\fonts\\montserrat-white'; MG='..\\fonts\\montserrat-grey'; MR='..\\fonts\\montserrat-red'; CM='..\\neon-common\\'
def write(d,title,w,h,L):
    with open(d+'/skin.ini','w',newline='') as o:
        o.write('; MTVI neon gauge (original artwork, GPL-3.0-or-later). Made by source/make_neon.py.\r\n[Skin]\r\nName=%s\r\nWidth=%d\r\nHeight=%d\r\n'%(title,w,h))
        for i,l in enumerate(L,1): o.write('\r\n[Layer%d]\r\n'%i+''.join('%s=%s\r\n'%kv for kv in l.items()))
def shade(w,h,shape,rad,op): # soft dark patch, so thin lines read on a bright road
    im=draw(lambda c:(c.set_source_rgba(.02,.025,.035,op),shape(c),c.fill()),w,h); a=im.getchannel('A').resize((w//4,h//4),Image.BOX).filter(ImageFilter.GaussianBlur(rad/4)).resize((w,h),Image.BICUBIC); o=Image.new('RGBA',(w,h),(5,6,9,255)); o.putalpha(a); return o
def slant_font(root): # Montserrat's figures, narrowed and leaned
    from PIL import ImageFont,ImageDraw
    here=os.path.dirname(os.path.abspath(__file__)); p=os.environ.get('MONTSERRAT') or os.path.join(here,'Montserrat-wght.ttf'); d=root+'/fonts/mtvi-slant'; os.makedirs(d,exist_ok=True); LH=144; f0=ImageFont.truetype(p,150); f0.set_variation_by_axes([700]); a=f0.getbbox('0'); capt,capb=a[1],a[3]; wd={}
    lean=.21; nar=.80
    for ch in '0123456789':
        x0,_,x1,_=f0.getbbox(ch); w0=f0.getbbox('0'); w=w0[2]-w0[0]; x0-=(w-(x1-x0))//2; g=Image.new('L',(w+4,LH),0); ImageDraw.Draw(g).text((2-x0,(LH-(capb-capt))//2-capt),ch,255,f0); n=int(w*nar)+4; g=g.resize((n,LH),Image.LANCZOS); cap=capb-capt; ov=int(lean*cap)+7; W2=n+ov; bot=(LH+cap)//2
        g2=g.crop((0,0,W2,LH)).transform((W2,LH),Image.AFFINE,(1,lean,-lean*bot,0,1,0),Image.BICUBIC); o=Image.new('RGBA',(W2,LH),(255,255,255,0)); o.putalpha(g2); o.save('%s/%04X.png'%(d,ord(ch))); wd[ch]=(W2,ov)
    # figures keep one width so the number does not jump; the lean of one runs into the next
    with open(d+'/font.ini','w',newline='') as o: o.write('; Montserrat (SIL Open Font License 1.1) narrowed and leaned for MTVI by make_neon.py\r\n[Font]\r\nLineHeight=%d\r\nOverhang=%.4f\r\n[Widths]\r\n'%(LH,ov/LH)+''.join('%04X=%.4f\r\n'%(ord(k),(v[0]-v[1]+6)/LH) for k,v in wd.items()))
LP=['indicator_left','headlights','high_beam','handbrake','tyre','engine_off','indicator_right']
DC=(270,250); DR=205; A0,A1=math.radians(150),math.radians(390); DN=60
def common(root):
    d=root+'/neon-common'; os.makedirs(d,exist_ok=True)
    for nm in LP:
        ic,cc=LAMP[nm][1:3]; save(glow(draw(lambda c:(c.set_source_rgba(*f(cc),1),ic(c,30,30)),60,60),8,1.1),f'{d}/on_{nm}.png'); save(draw(lambda c:(c.set_source_rgba(1,1,1,.16),ic(c,30,30)),60,60),f'{d}/off_{nm}.png')
    for nm,ic in (('fuel',ic_pump),('temp',ic_temp),('body',ic_car),('nitro',ic_bolt)):
        for k,col in (('',(205,210,220)),('low_',(255,64,56))): save(draw(lambda c:(c.set_source_rgba(*f(col),1),ic(c,20,20)),40,40),f'{d}/ic_{k}{nm}.png')
    for n in range(DN*2+1):
        a=A0+(A1-A0)*n/(DN*2)
        def nd(c):
            c.translate(230,230); c.rotate(a); c.set_source_rgba(1,1,1,1); c.move_to(62,-2.6); c.line_to(DR-10,-.9); c.line_to(DR-10,.9); c.line_to(62,2.6); c.close_path(); c.fill()
        save(glow(draw(nd,460,460),7,.8),f'{d}/needle_{n:03d}.png')
def hbars(d,k,w,h=7): # thin level bars, coloured
    for n in range(21):
        def b(c):
            c.set_line_width(h); c.set_source_rgba(1,1,1,.14); c.move_to(14,20); c.line_to(14+w,20); c.stroke()
            if n: c.set_source_rgba(*k,1); c.move_to(14,20); c.line_to(14+w*n/20,20); c.stroke()
        save(glow(draw(b,w+28,40),7,.9),f'{d}/lv_{n:02d}.png')
def levels(L,pos,w): # icon, bar
    for (nm,v,vis,low),(x,y) in zip((('fuel','fuel_level','fuel_on','fuel_low'),('temp','temp_level','','overheat'),('body','body_level','','body_low'),('nitro','nitro_level','nitro','')),pos):
        a=dict(Visible=vis) if vis else {}
        L.append(dict(Image=CM+f'ic_{nm}.png',X=x-20,Y=y-20,W=40,H=40,**a)); L.append(dict(Frames='lv_%02d.png',Count=21,Value=v,Scale=20,X=x+8,Y=y-20,W=w+28,H=40,**a))
        if low: L.append(dict(Image=CM+f'ic_low_{nm}.png',Visible=low,X=x-20,Y=y-20,W=40,H=40))
def lamps(L,x,y,step,s=60):
    for i,nm in enumerate(LP): p=dict(X=x+i*step-s//2,Y=y-s//2,W=s,H=s); L.append(dict(Image=CM+f'off_{nm}.png',**p)); L.append(dict(Image=CM+f'on_{nm}.png',Visible=LAMP[nm][3],**p))
def dial(root,name,col):
    d=root+'/neon-dial-'+name; os.makedirs(d,exist_ok=True); k=f(col); hot=(1,.27,.24) if name not in('red','orange') else (1,1,1); w,h=800,520; cx,cy=DC; ah=A0+(A1-A0)*.86
    def lines(c):
        c.set_line_width(2); c.set_source_rgba(1,1,1,.30); c.arc(cx,cy,DR-26,A0,A1); c.stroke()
        c.set_line_width(9); c.set_line_cap(C.LINE_CAP_BUTT); c.set_source_rgba(*k,.16); c.arc(cx,cy,DR,A0,ah); c.stroke(); c.set_source_rgba(*hot,.24); c.arc(cx,cy,DR,ah,A1); c.stroke()
        for i in range(41):
            a=A0+(A1-A0)*i/40; big=i%5==0; c.set_line_width(3 if big else 1.4); c.set_source_rgba(*(hot if a>ah else (1,1,1)),.9 if big else .45); r=DR-34 if big else DR-26; c.move_to(cx+r*math.cos(a),cy+r*math.sin(a)); c.line_to(cx+(DR-16)*math.cos(a),cy+(DR-16)*math.sin(a)); c.stroke()
    base=shade(w,h,lambda c:(c.arc(cx,cy,190,0,7),c.rectangle(130,330,540,90)),40,.80); base.alpha_composite(draw(lines,w,h))
    def hub(c): c.set_source_rgba(.03,.035,.05,.85); c.arc(cx,cy,56,0,7); c.fill(); c.set_source_rgba(*k,1); c.set_line_width(4); c.arc(cx,cy,56,0,7); c.stroke()
    base.alpha_composite(glow(draw(hub,w,h),12,1.2)); u=draw(lambda c:(c.set_source_rgba(*k,1),c.set_line_width(4),c.move_to(500,411),c.line_to(728,411),c.stroke()),w,h); base.alpha_composite(glow(u,10,1.2)); save(base,d+'/panel.png')
    for n in range(DN+1):
        def arc(c):
            if not n: return
            c.set_line_cap(C.LINE_CAP_BUTT); c.set_line_width(9); a=A0+(A1-A0)*n/DN; c.set_source_rgba(*k,1); c.arc(cx,cy,DR,A0,min(a,ah)); c.stroke()
            if a>ah: c.set_source_rgba(*hot,1); c.arc(cx,cy,DR,ah,a); c.stroke()
        save2(glow(draw(arc,480,360,cx-240,cy-240),12,1.1),f'{d}/arc_{n:02d}.png',col,tuple(int(v*255) for v in hot))
    def sh(c): c.set_source_rgba(1,1,1,1); c.set_line_width(5); c.arc(cx,cy,DR+10,A0,A1); c.stroke()
    save(glow(draw(sh,w,h),16,1.5),d+'/shift.png'); hbars(d,k,96)
    L=[dict(Image='panel.png'),dict(Frames='arc_%02d.png',Count=DN+1,Value='rpm_frac',Scale=DN,Blend=0,X=cx-240,Y=cy-240,W=480,H=360),dict(Frames=CM+'needle_%03d.png',Count=DN*2+1,Value='rpm_frac',Scale=DN*2,Blend=0,X=cx-230,Y=cy-230,W=460,H=460),dict(Image='shift.png',Visible='shift')]
    L+=[dict(Names='R,N,1,2,3,4,5,6,7,8,9,10',Value='gear',Font=MW,AltFont=MR,AltWhen='shift_on',X=cx,Y=cy-37,Size=74,Color='FFFFFFFF',AltColor='FF4038FF'),dict(Text='%.0f',Value='rpm',Font=MW,X=cx,Y=cy+72,Size=34,Color='FFFFFFFF'),dict(Text='rpm',Font=MG,X=cx,Y=cy+102,Size=22,Color='C8CCD8FF'),dict(Names='AUTO,MANUAL',Value='manual',Font=MG,X=cx,Y=cy-112,Size=22,Color='C8CCD8FF'),
        dict(Text='%.0f',Value='speed',Font=IT,X=716,Y=286,Size=136,Color='FFFFFFFF',Align='right'),dict(Names='km/h,mph',Value='mph',Font=MW,X=728,Y=416,Size=32,Color='FFFFFFFF',Align='right')]
    lamps(L,150,424,40,54); levels(L,[(60,478),(212,478),(364,478),(516,478)],96); write(d,'Neon dial '+name,w,h,L)
def bar(root,name,col):
    d=root+'/neon-bar-'+name; os.makedirs(d,exist_ok=True); k=f(col); hot=(1,.27,.24) if name not in('red','orange') else (1,1,1); w,h=820,400; M=36; X0,BW,Y0,TH=62,692,226,26
    def sg(c,i): p=BW/M; x=X0+i*p; c.move_to(x+8,Y0); c.line_to(x+8+p-5,Y0); c.line_to(x+p-5,Y0+TH); c.line_to(x,Y0+TH); c.close_path()
    def lines(c):
        for i in range(M): sg(c,i); c.set_source_rgba(*(hot if i>=M*.86 else k),.17); c.fill()
    def box(c): c.set_line_width(4); c.move_to(86,88); c.line_to(176,88); c.line_to(150,204); c.line_to(60,204); c.close_path(); c.set_source_rgba(.03,.035,.05,.8); c.fill_preserve(); c.set_source_rgba(*k,1); c.stroke()
    base=shade(w,h,lambda c:c.rectangle(110,120,600,170),40,.80); base.alpha_composite(draw(lines,w,h)); base.alpha_composite(glow(draw(box,w,h),12,1.2)); save(base,d+'/panel.png')
    for n in range(M+1):
        def on(c):
            for i in range(n): sg(c,i); c.set_source_rgba(*(hot if i>=M*.86 else k),1); c.fill()
        save2(glow(draw(on,w,74,0,Y0-24),10,1),f'{d}/seg_{n:02d}.png',col,tuple(int(v*255) for v in hot))
    def sh(c): c.set_source_rgba(1,1,1,1); c.set_line_width(4); c.move_to(X0+8,Y0-9); c.line_to(X0+BW+4,Y0-9); c.stroke()
    save(glow(draw(sh,w,74,0,Y0-24),12,1.4),d+'/shift.png'); hbars(d,k,116)
    L=[dict(Image='panel.png'),dict(Frames='seg_%02d.png',Count=M+1,Value='rpm_frac',Scale=M,Blend=0,X=0,Y=Y0-24,W=w,H=74),dict(Image='shift.png',Visible='shift',X=0,Y=Y0-24,W=w,H=74),
       dict(Names='R,N,1,2,3,4,5,6,7,8,9,10',Value='gear',Font=MW,AltFont=MR,AltWhen='shift_on',X=118,Y=98,Size=96,Color='FFFFFFFF',AltColor='FF4038FF'),dict(Text='%.0f',Value='speed',Font=IT,X=490,Y=66,Size=168,Color='FFFFFFFF',Align='right'),
       dict(Names='km/h,mph',Value='mph',Font=MW,X=524,Y=164,Size=36,Color='FFFFFFFF',Align='left'),dict(Text='%.0f',Value='rpm',Font=MW,X=752,Y=118,Size=42,Color='FFFFFFFF',Align='right'),dict(Text='rpm',Font=MG,X=752,Y=164,Size=28,Color='C8CCD8FF',Align='right'),dict(Names='AUTO,MANUAL',Value='manual',Font=MG,X=524,Y=126,Size=24,Color='C8CCD8FF',Align='left')]
    levels(L,[(74,286),(250,286),(426,286),(602,286)],116); lamps(L,236,334,58); write(d,'Neon bar '+name,w,h,L)
if __name__=='__main__':
    r=sys.argv[1]; common(r); slant_font(r)
    for n,c in COL.items(): make(r,n,c); dial(r,n,c); bar(r,n,c)
