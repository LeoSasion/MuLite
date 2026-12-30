"""Bake authorised sword+shield input tracks into local MU joints (XY axis travel is gameplay-owned)."""
from pathlib import Path
import numpy as np
import struct,json
from scipy.spatial.transform import Rotation
from scipy.ndimage import gaussian_filter1d
from functools import lru_cache
import source as src

HERE=Path(__file__).resolve().parent
PACK=HERE/'pack/Packs/PaladinMotion/player/paladin-motion.bin'
PACK.parent.mkdir(parents=True,exist_ok=True)
M=np.array([[1.,0,0],[0,0,-1],[0,1,0]]) # animated +Z forward
B=np.array([[0.,0,-1],[-1,0,0],[0,1,0]]) # bind +X forward
side,back,up=np.eye(3);front=-back
ids=[0,2,3,4,5,6,10,11,12,13,17,18,19,20,25,26,27,28,33,34,35,36,37,42]
parent=[-1,0,2,3,4,5,2,10,11,12,2,17,18,19,19,25,26,27,28,19,34,35,36,37]
def dot(a,b): return np.sum(a*b,axis=-1,keepdims=True)
def unit(a): return a/np.maximum(np.linalg.norm(a,axis=-1,keepdims=True),1e-9)
def tri(x,y,z): return np.stack([x,y,z],axis=-1)
def xy(x,y):
    x=unit(x);z=unit(np.cross(x,y));return tri(x,np.cross(z,x),z)
def xz(x,z):
    x=unit(x);y=unit(np.cross(z,x));return tri(x,y,np.cross(x,y))
def rotate(r,v): return (r@v[...,None])[...,0]
def inv(r): return r.swapaxes(-1,-2)
def blend(q1,q2,t):
    return unit((1-t)*q1+t*np.where(dot(q1,q2)<0,-q2,q2))
def ease(t):
    t=np.clip(t,0.,1.);return t*t*(3.-2.*t)
def smooth(t,v=1.):
    return gaussian_filter1d(t,v,axis=0,mode='nearest')
def poseQuat(x):
    return Rotation.from_matrix(x.reshape(-1,3,3)).as_quat().reshape(*x.shape[:-2],4)
@lru_cache(None)
def convert(name, sword=False):
    p,r,a=src.sample(name)
    p=p@M.T
    R=M@r@B.T
    n=len(p)
    grip=M@src._rotation(src.grip(name)[:,3:])
    G={}
    # Root faces the same way as native action 0, local pivots retain their lengths.
    G[0]=np.broadcast_to(tri(front,side,up),(n,3,3))
    spine=tri(up,front,side)
    G[2]=R[:,47]@spine
    for th,hip,knee,ankle,toe in [(3,43,44,63,64),(10,6,7,57,58)]:
        G[th]=xy(p[:,knee]-p[:,hip],R[:,hip]@front)
        G[th+1]=xy(p[:,ankle]-p[:,knee],R[:,knee]@front)
        G[th+2]=R[:,ankle]@tri(-up,front,-side)
        G[th+3]=R[:,toe]@tri(-up,front,-side)
    # Aim the spine between measured joints, not the compact skinning centres.
    G[17]=xz(p[:,48]-p[:,47],R[:,1]@side)
    G[18]=xz(p[:,2]-p[:,48],R[:,10]@side)
    G[19]=xz(unit(p[:,4]-p[:,46])+.62*(R[:,4]@up),p[:,11]-p[:,9])
    G[20]=R[:,4]@spine
    bind=src.bind@B.T
    for sg,k,shoulder,elbow,wrist in [(-1,25,9,13,14),(1,34,11,12,29)]:
        axis=p[:,shoulder]-p[:,46]-.105*G[19][:,:,0]-.056*sg*G[19][:,:,2]
        G[k]=xy(axis,R[:,shoulder-1 if sg==-1 else 45]@back)
        upper,lower=p[:,elbow]-p[:,shoulder],p[:,wrist]-p[:,elbow]
        pole=-unit(np.cross(bind[elbow]-bind[shoulder],bind[wrist]-bind[elbow]))
        G[k+1]=xz(upper,R[:,shoulder]@pole)
        G[k+2]=xz(lower,grip[:,:,2] if sg==1 else R[:,elbow]@pole)
        G[k+3]=xy(lower,R[:,wrist]@back)
    # Contact correction is applied after all cutting, blending and leg overrides.
    z=(p[:,47,2]-.049)*114.195
    # The weapon track is the measured -X axis of compact track 65.
    blade=-M@r[:,65,:,0,None]
    blade=blade[...,0]
    if name.startswith('stride') and not sword:
        # Calm vertical sword pumping for the long dragon lance.
        blade=unit(smooth(blade,1.5)*.44+np.array([-.18,-.58,.06]))
    G[33]=xy(blade,(M@r[:,65,:,1,None])[:,:,0])@tri(back,-side,up)
    G[42]=grip
    # World orientations to local rotations of the BMD hierarchy.
    out=np.stack([G[i] if j<0 else inv(G[j])@G[i] for i,j in zip(ids,parent)],axis=1)
    q=poseQuat(out)
    assert np.isfinite(q).all() and np.isfinite(z).all()
    return z,q

used=set()
def section(name,points=None,count=None):
    used.add(name)
    z,q=convert(name)
    duration=src.clips()['sword_shield_'+name]['seconds']
    if points is None:points=[(0,0),(1,duration)]
    if count is None:count=int(round(40*(points[-1][1]-points[0][1])))+1
    x,y=zip(*points)
    times=np.interp(np.linspace(0,1,count),x,y)
    idx=np.clip(times/duration,0,1)*(len(q)-1)
    i=idx.astype(int);j=np.minimum(i+1,len(q)-1)
    return np.interp(idx,np.arange(len(z)),z),blend(q[i],q[j],(idx-i)[:,None,None])
def join(*seq):
    return tuple(np.concatenate(items,axis=0) for items in zip(*seq))
def repeat(clip,k,times):
    return tuple(np.repeat(a[k,None],times,axis=0) for a in clip)
def mask(a,b,t):
    return ((1-t)*a[0]+t*b[0],blend(a[1],b[1],t[:,None,None]))
def loop(a):
    n=len(a[0]);t=np.linspace(0,1,n)
    target=mask(repeat(a,0,n),repeat(a,-1,n),np.ones(n)*.5)
    return mask(a,target,ease((abs(2*t-1)-.84)/.16))
idle=loop(section('idle_a'))
def ends(a,entry=.13,exit=.19):
    n=len(a[0]);t=np.linspace(0,1,n)
    weight=ease(t/entry)*ease((1-t)/exit)
    return mask(repeat(idle,0,n),a,weight)
def bless():
    # New stationary rally, from the authored raised guard. Lift the blade in salute.
    n=52;t=np.linspace(0,1,n)
    a=section('guard_start',[(0,0),(.34,.42),(.74,.42),(1,0)],n)
    z,q=a
    rise=ease(t/.32)*ease((1-t)/.30)
    # Keep the feet planted, layer just the first five raised-shield keys.
    parry=section('guard_parrying',[(0,0),(.34,.118),(.70,.118),(1,0)],n)
    j=ids.index(34)
    q[:,j:]=blend(q[:,j:],parry[1][:,j:],(.76*rise)[:,None,None])
    for bone,vec in [(33,[0.,0.,-1.0]),(27,[0.,0.,-.46])]:
        j=ids.index(bone)
        q[:,j]=(Rotation.from_quat(q[:,j])*Rotation.from_rotvec(rise[:,None]*np.array(vec))).as_quat()
    return ends((z,q))
def finish(clip,slot):
    # Evaluate FK after all the blends. Compute boot contact in the target
    # space and rotate the long lance about its grip to avoid digging into the floor.
    srcZ,q=clip
    q=q.copy()
    g={}
    for col,(i,j) in enumerate(zip(ids,parent)):
        r=Rotation.from_quat(q[:,col]).as_matrix()
        g[i]=r if j<0 else g[j]@r
    soles=[]
    # Heel, forefoot, toe and ankle envelope in BMD ankle space. Mirrored boots.
    proxy=np.array([[12.18,-15.6,0],[10.8,-1.8,8.7],[10.8,-1.8,-7.7],
                    [10.8,22.2,8.0],[10.8,22.2,-6.5],[7.8,34.4,.5],
                    [6.7,2.6,-9.5],[5.3,1.8,9.6],[-9.,-17,7.],[-9.,-17,-7.]])
    for sg,t in [(1,3),(-1,10)]:
        ankle=sg*10.28154*g[2][:,2,2]+49.43047*(g[t][:,2,0]+g[t+1][:,2,0])
        soles.append(ankle+(g[t+2][:,2,:]@(proxy*[1,1,sg]).T).min(axis=1))
    contact=-np.minimum(*soles)
    z=contact.copy()
    if slot in (61,62,66,22):
        lift=np.clip(srcZ-contact-2.,0,40. if slot!=22 else 8.)
        z+=smooth(lift,.85)
    if slot==131: z=np.maximum(np.maximum(z,srcZ),20.)
    z=np.maximum(z-.22,smooth(z,.55))
    gripZ=z.copy()
    for i,t in [(2,[3.59854,-.01576,0]),(17,[19.80148,-.02071,0]),(18,[26.00976,-.004,0]),
                (19,[0,.004,-6.47737]),(25,[13.40017,0,0]),(26,[37.63044,0,0]),
                (27,[27.4736,0,0]),(28,[9.02614,3.66696,.2611])]:
        gripZ+=g[i][:,2,:]@t
    blade=-g[33][:,:,1]
    horizontal=np.linalg.norm(blade[:,:2],axis=1)
    # Preserve a unique direction through vertically downward stabs. The
    # shortest lifting axis alone can flip sides near the vertical pole.
    low=np.arcsin(np.clip((13.-gripZ)/241.79009,-1.,1.))
    lift=np.maximum(0,low-np.arctan2(blade[:,2],horizontal))
    axis=unit(np.cross(blade,up))
    raised=Rotation.from_rotvec(axis*lift[:,None]).as_matrix()@g[33]
    if slot==131:
        raw=-raised[:,:,1]
        yaw=smooth(np.unwrap(np.arctan2(raw[:,1],raw[:,0])),2.4)
        h=np.clip(np.maximum(smooth(raw[:,2],1.45),np.sin(low)+.045),-.99,.99)
        x,y=np.sqrt(1-h*h)*np.array([np.cos(yaw),np.sin(yaw)])
        direction=np.column_stack([x,y,h])
        change=np.cross(raw,direction)
        radians=np.arctan2(np.linalg.norm(change,axis=-1,keepdims=True),dot(raw,direction))
        raised=Rotation.from_rotvec(unit(change)*radians).as_matrix()@raised
    q[:,ids.index(33)]=poseQuat(inv(g[28])@raised)
    return z,q

def write():
    bank={};refs=[]
    def add(slots,a,label):
        a=finish(a,slots[0])
        for i in slots:
            assert i not in bank
            bank[i]=a
        refs.append([slots,label,len(a[0])])
    add([1,3,4,6,78],idle,'idle_a')
    add([13,15,16,18,79],loop(section('stride_walk_fwd')),'stride_walk_fwd')
    add([22,23,24,25,26,80],loop(section('stride_jog_fwd')),'stride_jog_fwd')
    add([34,35,37,39,43,81,84],ends(section('atk_3combo_b_1',[(0,0),(.47,.28),(1,1.03)],63)), 'atk_3combo_b_1')
    add([36,38,40,44,60,85],ends(section('atk_3combo_b_2',[(0,0),(.50,.36),(1,1.05)],42)), 'atk_3combo_b_2')
    add([41,45],ends(section('atk_3combo_b_all',[(0,1.06),(.48,1.55),(1,2.10)],45)), 'atk_3combo_b_all III')
    # Uppercut uses the upward swing of the air combo on a planted stance.
    cut=section('atk_aircombo_all',[(0,1.58),(.33,1.72),(.51,1.796),(.73,1.90),(1,2.03)],49)
    steady=repeat(idle,0,49)
    cut[1][:,:10]=steady[1][:,:10]
    add([58],ends(cut,.31,.34),'atk_aircombo_all + idle_a')
    add([61,59],ends(section('skill_b',count=92)),'skill_b')
    add([62,56],ends(section('skill_d_all',[(0,0),(.43,.58),(1,1.79)],70)),'skill_d_all')
    add([63],bless(),'guard_start + guard_parrying + lance salute')
    add([66,57],ends(section('skill_k',[(0,.66),(.39,1.08),(.69,1.31),(1,1.95)],56),.16,.28),'skill_k thrust')
    add([67],ends(section('atk_3combo_b_all',[(0,1.08),(.43,1.52),(.68,1.85),(1,2.40)],57)),'atk_3combo_b_all thrust')
    add([130],ends(section('dmg_a')),'dmg_a')
    add([131],section('dmg_die'),'dmg_die')
    raised=section('guard_start',count=12)
    add([201],join(raised,repeat(raised,-1,24),section('guard_end',count=14)),'guard_start + hold + guard_end')
    add([202],ends(section('skill_h_all',[(0,.30),(.343,.398),(.56,.49),(1,.70)],32),.23,.36),'skill_h_all bash')
    dash=section('skill_k',[(0,.53),(.36,.574),(.615,.665),(.78,.765),(1,.89)],34)
    stride=section('stride_sprint',count=34)
    w=ease((.66-np.linspace(0,1,34))/.34)
    dash[1][:,2:10]=blend(dash[1][:,2:10],stride[1][:,2:10],w[:,None,None])
    add([203],ends(dash,.2,.27),'stride_sprint + skill_k')
    stored={}
    with PACK.open('wb') as f:
        f.write(struct.pack('<4sHH',b'PLM1',len(bank),60))
        for slot,(z,q) in sorted(bank.items()):
            if id(q) in stored:
                f.write(struct.pack("<4H",slot,stored[id(q)],0,1))
                continue
            stored[id(q)]=slot
            n=len(z); f.write(struct.pack('<4H',slot,n,len(ids),0)+bytes(ids))
            data=np.column_stack((z*64,q.reshape(n,-1)*32767))
            assert np.isfinite(data).all() and abs(data).max()<=32767.01
            f.write(np.rint(data).astype('<i2').tobytes())
    print('slots',len(bank),'frames',sum(len(z) for z,q in bank.values()),'bytes',PACK.stat().st_size)
    (HERE/'mapping.json').write_text(json.dumps(dict(sourceClips=sorted(used),tracks=ids,slots=refs),indent=2)+'\n')
if __name__=='__main__':write()
