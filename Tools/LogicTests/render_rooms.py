"""3D previews of rooms and room pieces, shaded with the game's surface textures.

    ./build/delve_tests --surfaces surfaces   (once: the textures)
    ./build/delve_tests --room3d rooms3d.json && python3 render_rooms.py rooms3d.json rooms.png
    ./build/delve_tests --pieces pieces.json && python3 render_pieces.py pieces.png pieces.json
"""
import json, math, os, sys, numpy as np
from PIL import Image, ImageDraw, ImageFont

def srgb2lin(c): c=np.asarray(c,float); return np.where(c<=0.04045,c/12.92,((c+0.055)/1.055)**2.4)
def lin2srgb(c): c=np.clip(c,0,1); return np.where(c<=0.0031308,c*12.92,1.055*c**(1/2.4)-0.055)

# unit meshes (centred, 1 unit)
def cube():
    v=np.array([[x,y,z] for x in(-.5,.5) for y in(-.5,.5) for z in(-.5,.5)])
    f=[(0,1,3),(0,3,2),(4,6,7),(4,7,5),(0,4,5),(0,5,1),(2,3,7),(2,7,6),(0,2,6),(0,6,4),(1,5,7),(1,7,3)]
    return v[np.array(f)]
def cyl(n=16):
    T=[]
    for i in range(n):
        a0,a1=2*math.pi*i/n,2*math.pi*(i+1)/n
        p0=(.5*math.cos(a0),.5*math.sin(a0)); p1=(.5*math.cos(a1),.5*math.sin(a1))
        T.append([(p0[0],p0[1],-.5),(p1[0],p1[1],-.5),(p1[0],p1[1],.5)]); T.append([(p0[0],p0[1],-.5),(p1[0],p1[1],.5),(p0[0],p0[1],.5)])
        T.append([(0,0,.5),(p0[0],p0[1],.5),(p1[0],p1[1],.5)]); T.append([(0,0,-.5),(p1[0],p1[1],-.5),(p0[0],p0[1],-.5)])
    return np.array(T)
def sph(nu=14,nv=8):
    T=[]
    def P(i,j):
        u=2*math.pi*i/nu; v=math.pi*j/nv-math.pi/2
        return (.5*math.cos(v)*math.cos(u),.5*math.cos(v)*math.sin(u),.5*math.sin(v))
    for i in range(nu):
        for j in range(nv):
            a,b,c,d=P(i,j),P(i+1,j),P(i+1,j+1),P(i,j+1)
            T.append([a,b,c]); T.append([a,c,d])
    return np.array(T)
def cone(n=16):
    T=[]
    for i in range(n):
        a0,a1=2*math.pi*i/n,2*math.pi*(i+1)/n
        p0=(.5*math.cos(a0),.5*math.sin(a0),-.5); p1=(.5*math.cos(a1),.5*math.sin(a1),-.5)
        T.append([p0,p1,(0,0,.5)]); T.append([(0,0,-.5),p1,p0])
    return np.array(T)
UNIT=[cube(),cyl(),sph(),cone()]

def rotm(p,y,r):
    SP,CP=math.sin(math.radians(p)),math.cos(math.radians(p)); SY,CY=math.sin(math.radians(y)),math.cos(math.radians(y)); SR,CR=math.sin(math.radians(r)),math.cos(math.radians(r))
    AX=np.array([CP*CY,CP*SY,SP]); AY=np.array([SR*SP*CY-CR*SY,SR*SP*SY+CR*CY,-SR*CP]); AZ=np.array([-(CR*SP*CY+SR*SY),CY*SR-CR*SP*SY,CR*CP])
    return np.stack([AX,AY,AZ],1)  # columns

SURF=["Plain","Stone","Wood","Metal","Cloth","Leather","Skin","Hair","Bone","Brick","Rock","Earth","Flame","Water"]
TILE={"Plain":40,"Stone":140,"Wood":70,"Metal":45,"Cloth":9,"Leather":22,"Skin":8,"Hair":6,"Bone":28,"Brick":120,"Rock":170,"Earth":90,"Flame":30,"Water":400}
RGH={"Plain":.55,"Stone":.88,"Wood":.72,"Metal":.38,"Cloth":.92,"Leather":.58,"Skin":.5,"Hair":.45,"Bone":.62,"Brick":.85,"Rock":.9,"Earth":.95,"Flame":1.0,"Water":.05}
TEX={}
for i,n in enumerate(SURF):
    a=np.fromfile(os.path.join(os.environ.get("DELVE_SURFACES", os.path.join(os.path.dirname(os.path.abspath(__file__)), "surfaces")), f"s{i}_0.raw"),np.uint8).reshape(256,256,4).astype(np.float32)/255
    t=srgb2lin(a[...,[2,1,0]])*2
    pyr=[t]
    while pyr[-1].shape[0]>1:
        q=pyr[-1]; pyr.append((q[0::2,0::2]+q[1::2,0::2]+q[0::2,1::2]+q[1::2,1::2])/4)
    TEX[n]=pyr
def samp(pyr,uv,lod):
    out=np.zeros((len(uv),3)); lv=np.clip(np.round(lod).astype(int),0,len(pyr)-1)
    for L in np.unique(lv):
        m=lv==L; img=pyr[L]; h=img.shape[0]
        x=((uv[m,0]%1)*h).astype(int)%h; y=((uv[m,1]%1)*h).astype(int)%h
        out[m]=img[y,x]
    return out

def render(room, eye, target, W, H, fov=60, ss=2, exposure=1.2, falloff=1800.0, near=350.0, sun=None, sky=None, bg=(0.004,0.004,0.005)):
    tris=[]; info=[]
    for (sh,x,y,z,p,yw,r,sx,sy,sz,cr,cg,cb,su) in room["parts"]:
        U=UNIT[int(sh)]
        M=rotm(p,yw,r)
        if int(sh)==0 and max(sx,sy,sz)>3.0:
            # Big boxes (a pit's floor, a balcony) in pieces, so the camera can stand on or next to them
            # (the rasterizer drops any triangle that reaches behind the camera).
            n=[max(1,int(math.ceil(q/2.0))) for q in (sx,sy,sz)]
            for i in range(n[0]):
                for j in range(n[1]):
                    for k in range(n[2]):
                        o=np.array([(i+.5)/n[0]-.5,(j+.5)/n[1]-.5,(k+.5)/n[2]-.5])*np.array([sx,sy,sz])*100
                        v=(U*np.array([sx/n[0],sy/n[1],sz/n[2]])*100+o)@M.T+np.array([x,y,z])
                        tris.append(v); info+=[(cr,cg,cb,int(su))]*len(v)
            continue
        v=(U*np.array([sx,sy,sz])*100)@M.T+np.array([x,y,z])
        tris.append(v); info+= [(cr,cg,cb,int(su))]*len(v)
    for (v,cr,cg,cb,su) in room.get("tris",[]):   # loose triangles (e.g. a model from Tools/ModelBuilder for scale)
        tris.append(np.asarray(v,float).reshape(1,3,3)); info.append((cr,cg,cb,int(su)))
    # floor quad
    O=np.array(room["outline"]); mn=O.min(0)-100; mx=O.max(0)+100
    from matplotlib.path import Path as MPath
    path=MPath(O); st=room.get("floorStep",100.0); fl=[]
    if "floorTris" in room:   # the floor exactly as built (a boss room's has holes for its stairwells)
        fl=[[[a[0],a[1],0],[a[2],a[3],0],[a[4],a[5],0]] for a in room["floorTris"]]
    holes=[MPath(np.array(h)) for h in room.get("holes",[])]   # pits: no floor over them
    for x in (np.arange(mn[0],mx[0],st) if "floorTris" not in room else []):
        for y in np.arange(mn[1],mx[1],st):
            if not path.contains_point((x+st/2,y+st/2),radius=0) : continue
            if any(h.contains_point((x+st/2,y+st/2)) for h in holes): continue
            fl.append([[x,y,0],[x+st,y,0],[x+st,y+st,0]]); fl.append([[x,y,0],[x+st,y+st,0],[x,y+st,0]])
    if fl:
        fl=np.array(fl); tris.append(fl); fc=room["floor"]; info+=[(fc[0],fc[1],fc[2],room.get("floorSurf",1))]*len(fl)
    T=np.concatenate(tris); INFO=np.array(info)
    W2,H2=W*ss,H*ss
    eye=np.array(eye,float); target=np.array(target,float)
    f=target-eye; f/=np.linalg.norm(f); rr=np.cross(f,[0,0,1.]); rr/=np.linalg.norm(rr); u=np.cross(rr,f)
    # NB: Unreal is left-handed (Y right). Mirror the image so it reads correctly.
    foc=0.5*H2/math.tan(math.radians(fov)/2)
    rel=T-eye; cx=-(rel@rr); cy=rel@u; cz=rel@f
    sx_=W2/2+foc*cx/np.maximum(cz,1e-3); sy_=H2/2-foc*cy/np.maximum(cz,1e-3)
    zb=np.full((H2,W2),np.inf); pid=np.full((H2,W2),-1,np.int64); bary=np.zeros((H2,W2,3),np.float32)
    for t in range(len(T)):
        if (cz[t]<5).any(): continue
        xs,ys,zs=sx_[t],sy_[t],cz[t]
        x0,x1=max(int(xs.min()),0),min(int(math.ceil(xs.max())),W2-1); y0,y1=max(int(ys.min()),0),min(int(math.ceil(ys.max())),H2-1)
        if x0>x1 or y0>y1: continue
        px,py=np.meshgrid(np.arange(x0,x1+1)+.5,np.arange(y0,y1+1)+.5)
        d=(ys[1]-ys[2])*(xs[0]-xs[2])+(xs[2]-xs[1])*(ys[0]-ys[2])
        if abs(d)<1e-9: continue
        l0=((ys[1]-ys[2])*(px-xs[2])+(xs[2]-xs[1])*(py-ys[2]))/d; l1=((ys[2]-ys[0])*(px-xs[2])+(xs[0]-xs[2])*(py-ys[2]))/d; l2=1-l0-l1
        ins=(l0>=0)&(l1>=0)&(l2>=0)
        if not ins.any(): continue
        z=1/(l0/zs[0]+l1/zs[1]+l2/zs[2]); sub=zb[y0:y1+1,x0:x1+1]; m=ins&(z<sub)
        if not m.any(): continue
        sub[m]=z[m]; pid[y0:y1+1,x0:x1+1][m]=t
        b=np.stack([l0/zs[0],l1/zs[1],l2/zs[2]],-1)*z[...,None]; bary[y0:y1+1,x0:x1+1][m]=b[m]
    img=np.zeros((H2,W2,3))+np.array(bg)
    hit=pid>=0; t=pid[hit]; b=bary[hit].astype(float)
    P=np.einsum('ki,kij->kj',b,T[t]); A,B,C=T[t,0],T[t,1],T[t,2]
    N=np.cross(B-A,C-A); N/=np.maximum(np.linalg.norm(N,axis=1,keepdims=True),1e-9)
    V=eye-P; V/=np.linalg.norm(V,axis=1,keepdims=True); N[(N*V).sum(1)<0]*=-1
    col=INFO[t,:3]; su=INFO[t,3].astype(int)
    tint=np.ones((len(t),3))
    dist=np.linalg.norm(P-eye,axis=1)
    for k,n in enumerate(SURF):
        m=su==k
        if not m.any(): continue
        w=np.abs(N[m])**4; w/=w.sum(1,keepdims=True); Pl=P[m]/TILE[n]
        lod=np.log2(np.maximum(dist[m]*(2*math.tan(math.radians(fov)/2)/H)/TILE[n]*256,1))
        tint[m]=samp(TEX[n],Pl[:,[1,2]],lod)*w[:,:1]+samp(TEX[n],Pl[:,[0,2]],lod)*w[:,1:2]+samp(TEX[n],Pl[:,[0,1]],lod)*w[:,2:3]
    base=col*tint
    torch=np.array(room["torch"])
    acc=base*0.09*(0.5+0.5*np.clip(N[:,2],0,1))[:,None]   # a little bounce light, so unlit corners aren't pitch black
    if sky is not None:
        acc=base*np.array(sky)[None]*(0.55+0.45*np.clip(N[:,2],0,1))[:,None]
    if sun is not None:
        Ls=np.array(sun[0],float); Ls/=np.linalg.norm(Ls)
        ndl=np.clip(N@Ls,0,1); Hh=Ls[None]+V; Hh/=np.linalg.norm(Hh,axis=1,keepdims=True)
        spec=np.clip((N*Hh).sum(1),0,1)**30*0.12
        acc=acc+(base*ndl[:,None]+spec[:,None])*np.array(sun[1])[None]*sun[2]
    for (lx,ly,lz) in room["lights"]:
        L=np.array([lx,ly,lz])-P; d=np.linalg.norm(L,axis=1); Ln=L/d[:,None]
        ndl=np.clip((N*Ln).sum(1),0,1); fall=(1-np.clip(d/falloff,0,1)**4)**2/(1+(d/near)**2)
        Hh=Ln+V; Hh/=np.linalg.norm(Hh,axis=1,keepdims=True); spec=np.clip((N*Hh).sum(1),0,1)**24*0.15
        acc+=(base*ndl[:,None]*1.6+spec[:,None])*torch*fall[:,None]
    glow=np.array(room.get("glow",{"12":6.0}).get("12",6.0)) if isinstance(room.get("glow"),dict) else 6.0
    acc[su==12]+=base[su==12]*glow*0.35   # fire glows by itself
    acc=acc*exposure; acc=acc/(1+acc)*1.15
    img[hit]=acc
    im=Image.fromarray((lin2srgb(img)*255).astype(np.uint8))
    return im.resize((W,H),Image.LANCZOS)

if __name__=="__main__":
    data=json.load(open(sys.argv[1]))["rooms"]
    which=[int(a) for a in sys.argv[3].split(',')] if len(sys.argv)>3 else range(len(data))
    ims=[]
    f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',16)
    for i in which:
        room=data[i]
        O=np.array(room["outline"]); c=O.mean(0)
        # stand just inside the farthest corner, head-height-and-a-bit, looking across the room
        far=O[np.argmax(np.linalg.norm(O-c,axis=1))]
        eye=tuple(list(far+(c-far)*0.22)+[300.0]); tgt=(c[0]+(c[0]-far[0])*0.25,c[1]+(c[1]-far[1])*0.25,70)
        im=render(room,eye,tgt,560,400,fov=70)
        ImageDraw.Draw(im).text((10,8),room["theme"],fill=(240,225,190),font=f)
        ims.append(im)
    cols=2; rows=(len(ims)+1)//2
    sheet=Image.new('RGB',(560*cols,400*rows))
    for k,im in enumerate(ims): sheet.paste(im,((k%cols)*560,(k//cols)*400))
    sheet.save(sys.argv[2]); print('ok')
