"""Each F4 deathclaw clip: length, extracted root motion (x,y,yaw), speed, annotations."""
import sys,os,struct,glob,re
import numpy as np
import tp_hkxref as R
from graph_events import sections,cstr
def annots(p):
    d=open(p,"rb").read(); out=[]
    S=sections(d); da=S["data"]; base=da["start"]
    # annotation: f32 time, ptr text (local fixup at +8)
    for o in range(base+da["lf"],base+da["gf"],8):
        src,dst=struct.unpack_from("<ii",d,o)
        if src<0: continue
        t=cstr(d,base+dst) if base+dst<len(d) else ""
        if 2<len(t)<80 and re.match(r"^[A-Za-z0-9_. :/|]+$",t) and src>=8:
            v,pad=struct.unpack_from("<fI",d,base+src-8)
            if 0<=v<60 and (v==0 or v>1e-4): out.append((round(v,3),t))
    return sorted(set(out))
if __name__=="__main__":
    B="f4/Meshes/Actors/Deathclaw/Animations/"
    for p in sorted(glob.glob(B+"**/*.hkx",recursive=True)):
        n=p[len(B):-4]
        r=R.samples(p)
        if r:
            dur,fw,S=r; d=S[-1]-S[0]
            path=np.sum(np.linalg.norm(np.diff(S[:,:2],axis=0),axis=1))
            m="root (%.1f %.1f %.1f) yaw %.0f path %.1f speed %.1f"%(d[0],d[1],d[2],np.degrees(d[3]),path,path/dur if dur else 0)
        else:
            dur=0; m="no root motion"
        A=[a for a in annots(p) if not a[1].startswith(("Ragdoll","LArm","RArm"))]
        print("%-52s len %.3f %s\n      %s"%(n,dur,m,A))
