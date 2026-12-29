"""New Vegas skeleton.nif: bones, hierarchy, rest pose, collision bodies."""
import sys,warnings,logging; warnings.filterwarnings("ignore"); logging.disable(50)
import numpy as np
from pyffi.formats.nif import NifFormat as N
def nm(b):
    n=b.name; return n.decode("cp1252") if isinstance(n,bytes) else str(n)
def load(p):
    d=N.Data(); f=open(p,"rb"); d.read(f); f.close(); return d
def mat(b):
    r=b.rotation; R=np.array([[r.m_11,r.m_12,r.m_13],[r.m_21,r.m_22,r.m_23],[r.m_31,r.m_32,r.m_33]],float).T
    M=np.eye(4); M[:3,:3]=R*b.scale; t=b.translation; M[:3,3]=[t.x,t.y,t.z]; return M
def skel(p):
    d=load(p); root=d.roots[0]; order=[];par={};loc={};wor={};blk={}
    def go(b,P,pn):
        n=nm(b); M=mat(b); W=P@M; order.append(n);par[n]=pn;loc[n]=M;wor[n]=W;blk[n]=b
        for c in getattr(b,"children",[]) or []:
            if c is not None and isinstance(c,N.NiNode): go(c,W,n)
    go(root,np.eye(4),None)
    return order,par,loc,wor,blk
if __name__=="__main__":
    order,par,loc,wor,blk=skel(sys.argv[1])
    dep={}
    for n in order:
        dep[n]=0 if par[n] is None else dep[par[n]]+1
        t=wor[n][:3,3]; l=np.linalg.norm(loc[n][:3,3]); b=blk[n]; c=b.collision_object
        s=""
        if c is not None:
            body=c.body; sh=body.shape; s="  [%s %s layer %d mass %.2f %s]"%(type(c).__name__,type(sh).__name__,body.havok_layer if hasattr(body,"havok_layer") else -1,body.mass, "")
            if hasattr(sh,"radius"): s+=" r=%.3f"%sh.radius
            if hasattr(sh,"dimensions"): s+=" half=(%.2f %.2f %.2f)"%(sh.dimensions.x,sh.dimensions.y,sh.dimensions.z)
        print("%s%-24s len %6.2f  world (%7.2f %7.2f %7.2f)%s"%("  "*dep[n],n,l,*t,s))
    d=load(sys.argv[1])
    for b in d.blocks:
        if type(b).__name__ in("BSBound","NiStringExtraData","BSXFlags","NiControllerSequence","bhkBlendController"): 
            print(type(b).__name__, [ (a.name,str(getattr(b,"_"+a.name+"_value_",getattr(b,a.name,"")))[:120].replace("\n"," ")) for a in []], nm(b) if hasattr(b,"name") else "", str(b)[:300].replace("\n"," | ") if "BSBound" in type(b).__name__ else "")
