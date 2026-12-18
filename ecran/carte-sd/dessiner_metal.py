#!/usr/bin/env python3
"""Redessine les écussons GoalDock « métal » : python3 ecran/carte-sd/dessiner_metal.py
(demande Pillow, numpy et opencv-python). Dessin original : plaque inclinée, anneau qui se
remplit avec le rang, 1 à 3 barres pour le niveau, plaques superposées pour les hauts rangs."""
import pathlib
import numpy as np, cv2
from PIL import Image, ImageDraw
K,N=4,240; S=N*K
R=[("Bronze",(196,112,48)),("Silver",(176,184,200)),("Gold",(250,188,40)),("Platinum",(70,205,205)),("Diamond",(60,130,250)),("Champion",(160,70,245)),("Grand_champion",(245,45,75)),("Supersonic_legend",(206,212,232))]
rng=np.random.default_rng(3)
BR=cv2.GaussianBlur(rng.normal(0,1,(S,S)).astype(np.float32),(0,0),sigmaX=26,sigmaY=.8); BR/=BR.std()
M=cv2.getRotationMatrix2D((S/2,S/2),14,1.3); BR=cv2.warpAffine(BR,M,(S,S),borderMode=cv2.BORDER_REFLECT)
Y,X=np.mgrid[0:S,0:S].astype(np.float32)/S
L=np.array([-.5,-.65,.57]);L/=np.linalg.norm(L)
def mask(f):
    im=Image.new("L",(S,S));f(ImageDraw.Draw(im));return np.asarray(im)
def poly(p): return mask(lambda d:d.polygon([(x*K,y*K) for x,y in p],fill=255))
def plate(g=0,dx=0,dy=0):                         # plaque inclinee, agrandie de g
    return poly([(66-g*1.0+dx,14-g+dy),(228+g*1.25+dx,14-g+dy),(174+g+dx,226+g+dy),(12-g*1.25+dx,226+g+dy)])
def metal(m,c,bev=5,flat=.5,brush=.05,gloss=.9):  # relief : distance au bord -> normales -> lumiere
    d=cv2.distanceTransform(m,cv2.DIST_L2,5);b=bev*K;t=np.clip(d/b,0,1);h=np.sin(t*np.pi/2)*b*.75
    h=cv2.GaussianBlur(h,(0,0),2.2);gx=cv2.Sobel(h,cv2.CV_32F,1,0,ksize=3)/8;gy=cv2.Sobel(h,cv2.CV_32F,0,1,ksize=3)/8
    n=1/np.sqrt(gx*gx+gy*gy+1);df=np.clip((-gx*L[0]-gy*L[1]+L[2])*n,0,1)
    sp=np.clip((-gx*L[0]-gy*L[1]+(L[2]+1))*n/np.sqrt(2+2*L[2]),0,1)**38
    sweep=np.exp(-((X+.28*Y-.52)/.10)**2)*.35+np.exp(-((X+.28*Y-.80)/.035)**2)*.22
    k=flat*.55+df*.95+BR*brush+sweep*gloss-.22*Y
    o=np.asarray(c,np.float32)[None,None]*k[...,None]+255*(sp*gloss*.85)[...,None]+90*np.clip(k-1,0,1)[...,None]
    return np.clip(o,0,255)
class C:
    def __init__(s): s.rgb=np.zeros((S,S,3),np.float32);s.a=np.zeros((S,S),np.float32)
    def put(s,rgb,m,o=1.):
        a=m.astype(np.float32)/255*o;A=a+s.a*(1-a);s.rgb=(rgb*a[...,None]+s.rgb*(s.a*(1-a))[...,None])/np.maximum(A,1e-4)[...,None];s.a=A
    def shadow(s,m,r=5,o=.6,dy=3): s.put(np.zeros((S,S,3),np.float32),cv2.GaussianBlur(np.roll(m,dy*K,0),(0,0),r*K/2),o)
    def light(s,m,c,r,o): g=cv2.GaussianBlur(m,(0,0),r*K).astype(np.float32)/255*o*s.a;s.rgb=np.clip(s.rgb+np.asarray(c,np.float32)*g[...,None],0,255)
def draw(i,c,n):
    k=C();dk=(34,36,84) if i==7 else tuple(v*.30+10 for v in c);steel=(120,128,148);cx,cy,r=122,98,52
    if i>=4:                                      # plaques superposees pour les hauts rangs
        for q in ([2] if i<6 else [2,1]):
            m=plate(0 if q==1 else 2,dx=(q*5 if q==2 else -8),dy=(-3 if q==2 else 4));k.shadow(m,4,.5);k.put(metal(m,steel if i!=7 else (205,170,90),5,.4,.06),m)
    P=plate(-6 if i>=4 else 0);I=plate(-17 if i>=4 else -11);k.shadow(P);k.put(metal(P,c,6,.55,.06),P)
    k.put(metal(255-I,(40,44,60),3,.3,0)*.25,I);k.put(metal(I,dk,4,.5,.09,.45),I,.96)
    if i>=3:                                      # stries lumineuses derriere l'anneau
        f=np.zeros((S,S),np.uint8)
        for a in np.linspace(0,np.pi*2,8+4*(i-3),endpoint=False)+.12:
            q=np.array([[cx+np.cos(a)*62,cy+np.sin(a)*62],[cx+np.cos(a-.05)*130,cy+np.sin(a-.05)*130],[cx+np.cos(a+.05)*130,cy+np.sin(a+.05)*130]])*K;cv2.fillPoly(f,[q.astype(np.int32)],255)
        f=cv2.bitwise_and(cv2.GaussianBlur(f,(0,0),3),I);k.put(np.full((S,S,3),(255,205,110) if i==7 else c,np.float32),f,.10+.05*(i-3))
    bx=lambda q:[(cx-q)*K,(cy-q)*K,(cx+q)*K,(cy+q)*K]
    tr=mask(lambda d:d.arc(bx(r+3),0,360,fill=255,width=22*K));k.shadow(tr,3,.45,1);k.put(metal(tr,(52,56,74),4,.35,.03,.5),tr)
    ar=mask(lambda d:d.arc(bx(r-1),-90,-90+360*(i+1)/8,fill=255,width=14*K));k.put(metal(ar,c,6,.75,.02),ar)
    ce=mask(lambda d:d.ellipse(bx(19),fill=255));k.shadow(ce,3,.6,2);k.put(metal(ce,steel,4,.5,.03),ce)
    co=mask(lambda d:d.ellipse(bx(13),fill=255));k.put(metal(co,c,13,.6,0),co)
    bars=np.zeros((S,S),np.uint8)
    for j in range(n):
        x=96-(n*34-10)/2+j*34;bars|=poly([(x+8,168),(x+33,168),(x+25,201),(x,201)])
    k.shadow(bars,3,.6,2);k.put(metal(bars,c,6,.7,.03),bars)
    if i>=2:                                      # rivets
        rv=np.zeros((S,S),np.uint8)
        for x,y in ((80,33),(202,33),(38,208),(160,208)): rv|=mask(lambda d:d.ellipse([(x-4)*K,(y-4)*K,(x+4)*K,(y+4)*K],fill=255))
        k.shadow(rv,2,.6,1);k.put(metal(rv,steel,4,.6,0),rv)
    g=(255,190,80) if i==7 else c
    if i>=5: k.light(ar,g,7,.45);k.light(co,g,9,.6);k.light(bars,g,5,.3)
    out=np.dstack([k.rgb,k.a*255]).clip(0,255).astype(np.uint8)
    pm=out.astype(np.float32);pm[...,:3]*=pm[...,3:]/255;pm=cv2.resize(pm,(N,N),interpolation=cv2.INTER_AREA);pm[...,:3]/=np.maximum(pm[...,3:]/255,1e-3)
    return Image.fromarray(pm.clip(0,255).astype(np.uint8))
if __name__ == "__main__":
    D = pathlib.Path(__file__).resolve().parent / "icons"
    D.mkdir(exist_ok=True)
    for i, (nom, c) in enumerate(R):
        for n in ([3] if i == 7 else [1, 2, 3]):
            draw(i, c, n).save(D / (f"{nom}.png" if i == 7 else f"{nom}{n}.png"))
    print(len(list(D.glob("*.png"))), "écussons")
