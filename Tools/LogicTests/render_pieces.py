import json, numpy as np, sys
sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__)))
from render_rooms import render
from PIL import Image, ImageDraw, ImageFont
P=json.load(open(sys.argv[2] if len(sys.argv) > 2 else 'pieces.json'))['pieces']
f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',15)
C=270; cols=6; rows=(len(P)+cols-1)//cols
sheet=Image.new('RGB',(C*cols,C*rows),(6,6,7))
for k,p in enumerate(P):
    parts=[[a[0],a[1],a[2],a[3],a[4],a[5],a[6],a[7],a[8],a[9],a[10],a[11],a[12],a[13]] for a in p['parts']]
    R=max(p['depth'],p['width'],60)
    wallish=p['place'] in (0,3)
    hmax=max(a[3]+a[9]*50 for a in parts)
    if wallish or p['name'] in('Pilaster',):
        w=p['wall']; parts.append([0,-p['depth']-15,0,max(hmax,200)/2+10,0,0,0,0.3,R*2.6/100,max(hmax,200)/100+0.2,w[0]*1.3,w[1]*1.3,w[2]*1.3,1])
    S=max(R*1.5,120)
    room={"parts":parts,"outline":[[-S,-S],[S,-S],[S,S],[-S,S]],"floor":p['floor'],"torch":p['torch'],
          "lights":[[S*0.9,-S*0.7,max(hmax,120)*1.3+60]]}
    zs=[a[3] for a in p['parts']]; zlo=min(zs); zhi=max(zs); zc=(zlo+zhi)/2
    span=max(R*2.4, (zhi-zlo)*1.8, 200)
    hung=p['place']==3
    dist=span
    eye=(dist*0.85,-dist*0.55,(zc if hung else 0)+dist*0.45); tgt=(0,0,zc if hung else min(hmax,250)*0.42)
    im=render(room,eye,tgt,C,C,fov=40,exposure=1.6,falloff=max(dist*3,800),near=max(dist*0.9,250))
    ImageDraw.Draw(im).text((8,6),p['name'],fill=(240,225,190),font=f)
    sheet.paste(im,((k%cols)*C,(k//cols)*C))
sheet.save(sys.argv[1]); print('ok')
