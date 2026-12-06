"""Previews of rooms with balconies and pits: each room seen twice, from the floor looking at its level,
and from above.   ./build/delve_tests --levels3d levels.json 2 && python3 render_levels.py levels.json levels.png [indices]"""
import json, math, sys, numpy as np
from PIL import Image, ImageDraw, ImageFont
import render_rooms as rr

def inside(room, P, margin=120.0):
    from matplotlib.path import Path as MPath
    O=np.array(room["outline"]); path=MPath(O)
    if not path.contains_point(P): return False
    for k in range(len(O)):
        A=O[k]; B=O[(k+1)%len(O)]; AB=B-A; t=np.clip(np.dot(P-A,AB)/max(np.dot(AB,AB),1e-9),0,1)
        if np.linalg.norm(P-(A+AB*t))<margin: return False
    return True

def crosses(room, P, Q):
    O=np.array(room["outline"])
    def cr(a,b,c): return (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
    for k in range(len(O)):
        A=O[k]; B=O[(k+1)%len(O)]
        if (cr(P,Q,A)>0)!=(cr(P,Q,B)>0) and (cr(A,B,P)>0)!=(cr(A,B,Q)>0): return True
    return False

def standoff(room, C, Dir, Side, near, far, look):
    """A spot inside the room, as far out as it can be (between near and far), that sees Look past no wall."""
    for ang in (25,-25,45,-45,10,-10,60,-60):
        a=math.radians(ang); D=Dir*math.cos(a)+Side*math.sin(a)
        for d in np.arange(far, near-1, -50.0):
            P=C+D*d
            if inside(room, P) and not crosses(room, P, look): return P
    return C+Dir*near

def views(room):
    lv=room["levels"][0]; C=np.array(lv["c"]); U=np.array(lv["u"]); V=np.array([-U[1],U[0]])
    out=[]
    if lv["kind"]=="balcony":
        # From out on the floor, facing the balcony's face from a little to one side, at head height.
        eye=standoff(room, C, V, U, lv["hv"]+350, lv["hv"]+1500, C+V*lv["hv"])
        out.append(((eye[0],eye[1],230.0),(C[0],C[1],120.0)))
        # From up on the balcony, looking out over the room.
        e2=C-V*(lv["hv"]-80)-U*lv["hu"]*0.7; t2=C+V*900+U*300
        out.append(((e2[0],e2[1],lv["z"]+180.0),(t2[0],t2[1],40.0)))
    else:
        # From the rim, looking down into the pit; then from inside it, looking up at the stairs.
        eye=standoff(room, C, -V, U, lv["hv"]+150, lv["hv"]+900, C)
        out.append(((eye[0],eye[1],380.0),(C[0],C[1],-120.0)))
        e2=C+V*(lv["hv"]-120)+U*(lv["hu"]-120); t2=C-V*lv["hv"]-U*200
        out.append(((e2[0],e2[1],lv["z"]+170.0),(t2[0],t2[1],lv["z"]+120)))
    return out

if __name__=="__main__":
    data=json.load(open(sys.argv[1]))["rooms"]
    which=[int(a) for a in sys.argv[3].split(',')] if len(sys.argv)>3 and sys.argv[3] else range(len(data))
    only=sys.argv[4] if len(sys.argv)>4 else "both"   # "near", "far" or both views
    f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',16)
    ims=[]
    for i in which:
        room=data[i]
        for k,(eye,tgt) in enumerate(views(room)):
            if (only=="near" and k==1) or (only=="far" and k==0): continue
            im=rr.render(room,eye,tgt,560,400,fov=70)
            ImageDraw.Draw(im).text((10,8),f'{room["theme"]}: {room["label"]}'+((" (from up on it)" if room["levels"][0]["kind"]=="balcony" else " (from down in it)") if k else ""),fill=(240,225,190),font=f)
            ims.append(im)
    cols=2; rows=(len(ims)+1)//2
    sheet=Image.new('RGB',(560*cols,400*rows))
    for k,im in enumerate(ims): sheet.paste(im,((k%cols)*560,(k//cols)*400))
    sheet.save(sys.argv[2]); print('ok')
