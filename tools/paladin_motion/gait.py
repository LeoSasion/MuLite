"""Compile every Sword & Shield clip to the MuLite player rig.

The game owns planar travel. Foot anchors move in the opposite direction
within a stride. Pelvis offsets are small visual weight shifts only.
"""
from pathlib import Path
import struct

import numpy as np
from scipy.spatial.transform import Rotation
from scipy.ndimage import gaussian_filter1d

import bake as b

# This order is the binary interface to PaladinSword.h. Never infer IDs
# from the directory order of an input archive.
DIRS = ['fwd', 'fl', 'l', 'bl', 'bwd', 'br', 'r', 'fr']
CLIPS = [
    'dmg_a_big', 'idle_a', 'jump_loop', 'jump_start', 'dmg_a',
    'dmg_down_f_fall_loop', 'dmg_die', 'guard_start', 'jump_guard',
    'guard_parrying', 'dodge_front', 'dodge_left', 'dodge_back', 'dodge_right',
    'dodge_back_rolling', 'atk_3combo_b_all', 'atk_aircombo_all', 'skill_k',
    'skill_l_all', 'skill_d_all', 'skill_h_all', 'skill_b', 'skill_g_all',
    *['stride_walk_'+d for d in DIRS], *['stride_jog_'+d for d in DIRS],
    'stride_jog_wide_l', 'stride_jog_wide_r', 'stride_sprint',
    'jump_end', 'guard_end', 'atk_3combo_b_1', 'atk_3combo_b_2'
]

# MU units per full cycle, from source metre speeds, periods and leg scale.
UNIT = 114.195
PERIOD = [UNIT*1.3667*1.68]*8 + [UNIT*.8333*4.04]*8 + [UNIT*.8333*3.85]*2 + [UNIT*.5*7.16]
# Per-clip plant offsets from the Sword & Shield set. Apply once when
# resampling so every direction shares one contact clock in the client.
STRIKE = [.237]*3 + [.239]*3 + [.237]*2 + [.381]*3 + [.238,.238,.233] + [.381]*2 + [.204,.205,.337]
LEG = 49.43047
BOOT = np.array([[11.50,-9.94,-4.], [11.50,-9.94,6.4], [11.62,-2.6,-6.4],
                 [11.62,-2.6,7.8], [11.62,16.5,-5.4], [11.62,16.5,7.3],
                 [11.62,21.4,.25], [.5,4,0]])
UP = np.array([0.,0.,1.])
def rotate(a, v):
    return np.einsum('...ij,...j->...i', a, v)

def world(q):
    g = {}
    for k,(i,j) in enumerate(zip(b.ids,b.parent)):
        r = Rotation.from_quat(q[:,k]).as_matrix()
        g[i] = r if j<0 else g[j]@r
    return g

def local(g):
    return b.poseQuat(np.stack([g[i] if j<0 else b.inv(g[j])@g[i]
                                for i,j in zip(b.ids,b.parent)],axis=1))

def aim(r, delta):
    a = r[:,:,0]
    dest = b.unit(delta)
    axis = np.cross(a,dest)
    theta = np.arctan2(np.linalg.norm(axis,axis=1,keepdims=True), b.dot(a,dest))
    return Rotation.from_rotvec(b.unit(axis)*theta).as_matrix()@r

def solve_leg(g, i, hip, ankle, forward):
    # Equal femur and shin lengths. Use the captured knee as the bend
    # plane and keep twist when redirecting the two segments.
    u = g[i][:,:,0]
    v = g[i+1][:,:,0]
    d = ankle-hip
    axis = b.unit(d)
    pole = u-v + forward*.10
    pole = b.unit(pole-axis*b.dot(pole,axis))
    half = d*.5
    height = np.sqrt(np.maximum(0.,LEG*LEG-b.dot(half,half)))
    knee = half+pole*height
    g[i] = aim(g[i],knee)
    g[i+1] = aim(g[i+1],d-knee)

def sole(g, i):
    return (g[i+2][:,2,:]@(BOOT*[1,1,1 if i==3 else -1]).T).min(axis=1)

def periodic(x, width):
    return gaussian_filter1d(x,width,axis=0,mode='wrap')

def gait(slot, z, q):
    # Left and right phases are half a cycle apart. Do all filtering
    # without the duplicate endpoint so the velocity crosses the seam.
    index = slot-23
    walk = slot < 31
    wide = slot in (39,40)
    angle = (2 if slot==39 else 6 if slot==40 else 0 if slot==41 else index%8)*np.pi/4
    direction = np.array([np.sin(angle), -np.cos(angle), 0.])
    across = np.array([-direction[1],direction[0],0.])
    backward = index%8 in (3,4,5) and not wide
    length = PERIOD[index]
    n = 72
    t = np.arange(n)/n
    at = ((t+STRIKE[index])%1)*(len(z)-1)
    k = at.astype(int)
    g = world(b.blend(q[k],q[k+1],(at-k)[:,None,None]))
    old_height = np.interp(at,np.arange(len(z)),z)
    # Shift towards the support foot. Double support in walking switches
    # to a genuine flight interval when running.
    duty = .511 if walk else .28 if wide else .255 if slot==41 else .264
    local_t = (t-.5*duty)
    lateral = (3.9 if walk else 2.0)*np.cos(2*np.pi*local_t)
    if backward: lateral = -lateral
    root = lateral[:,None]*across + (1.65*np.sin(4*np.pi*local_t))[:,None]*direction
    low, high = (92.,103.5) if walk else (87.,108.) if wide else (88.,109.) if slot!=41 else (94.,111.)
    height = low+(high-low)*(.5+(.5 if walk else -.5)*np.cos(4*np.pi*local_t))
    legs = []
    for i,sg,offset in [(3,1,0),(10,-1,.5)]:
        phase = (t-offset+(1-duty)*.5)%1-(1-duty)*.5
        active = (phase>=0)&(phase<=duty)
        u = phase/duty
        hip = 10.28154*sg*g[2][:,:,2]
        ankle = hip+LEG*(g[i][:,:,0]+g[i+1][:,:,0])
        raw = ankle + old_height[:,None]*UP
        # Heel strike, a flat sole during weight transfer, then toe-off.
        # Rotate around the actual heel/ball pivot rather than the ankle.
        f = g[i+2][active,:,1].mean(0)
        f[2]=0
        f = b.unit(f)
        facing = float(f@direction)
        roll = (b.ease((.19-u)/.19)*.19 - b.ease((u-.68)/.32)*.93
                if facing>0 else b.ease((.31-u)/.31)*-.68 + b.ease((u-.76)/.24)*.36)
        roll *= abs(facing)
        pivot = np.where(roll<0,21.4,-9.94)
        c,s = np.cos(roll)[:,None],np.sin(roll)[:,None]
        flat = b.tri(-UP*c+f*s,f*c+UP*s,np.broadcast_to(np.cross(-UP,f),c.shape[:-1]+(3,)))
        delta = f*(pivot[:,None]*(1-c)-11.62*s)
        # Short ease only outside support. Exactly constant ground-space
        # position in the loaded portion of the step.
        gap = np.maximum(-phase,phase-duty)
        w = 1-b.ease(gap/(.135 if walk else .12))
        orig = g[i+2]
        g[i+2] = Rotation.from_quat(b.blend(b.poseQuat(orig),b.poseQuat(flat),w[:,None])).as_matrix()
        side = np.clip(np.median(raw[active]@across),-23.,23.)
        if abs(side)<7: side=7*sg*(-1 if backward else 1)
        drift = -10.5*facing if walk else -9.*facing
        planted = direction*(drift-length*(phase-duty*.5))[:,None] + across*side + delta
        floor = .30-sole(g,i)
        planted[:,2] = floor
        # Horizontal swing starts and ends tangent to the planted track.
        target = raw*(1-w[:,None])+planted*w[:,None]
        target[:,2] = np.maximum(target[:,2],floor+np.where(gap>0,
            (9 if walk else 16)*b.ease(gap/.115),0))
        # Limit extension during *swing* without pulling the opposite
        # loaded leg out of the ground.
        xy = target[:,:2]-hip[:,:2]-root[:,:2]
        radius = np.linalg.norm(xy,axis=1)
        cap = np.minimum(radius,96.)
        target[:,:2] += xy*((cap-radius)/np.maximum(radius,1e-6))[:,None]
        max_z = np.sqrt(np.maximum(0.,(2*LEG-.70)**2-cap**2))
        limit = target[:,2]-hip[:,2]+max_z
        scale = b.ease(gap/.068)
        target[:,2] += np.maximum(height-limit,0)*scale
        height = np.minimum(height, target[:,2]-hip[:,2]+max_z)
        legs.append((i,hip,target,f))
    root[:,2] = np.minimum(height,periodic(height,1.25)+.12)
    for i,hip,target,f in legs:
        solve_leg(g,i,hip+root,target,f)
    return np.vstack([root,root[0]]),local({i:np.concatenate([r,r[:1]]) for i,r in g.items()})

def grounded(slot,z,q):
    g = world(q)
    floor = []
    for sg,i in [(1,3),(-1,10)]:
        ankle = sg*10.28154*g[2][:,2,2]+LEG*(g[i][:,2,0]+g[i+1][:,2,0])
        floor.append(.30-ankle-sole(g,i))
    support = np.maximum(*floor)
    # Air, rolling and knockdown poses cannot have a planted-foot
    # constraint at every frame. Retain the captured elevation.
    air = np.clip((z-support-2.)/7.,0.,1.)
    if slot in (0,1,4,7,9,10,11,12,13,15,43,44,45):
        air[:] = 0.
    root = np.zeros((len(z),3))
    h = np.maximum(support,(1-air)*support+air*z)
    if slot in (5,6,14,18):
        h = np.maximum(h,15.)
    root[:,2] = np.maximum(support-.12,b.smooth(h,.77))
    return root,q

def compile_clip(slot):
    name = CLIPS[slot]
    z,q = b.convert(name,sword=True)
    if 23<=slot<=41:
        return gait(slot,z,q)
    if slot in (1,2,5,8):
        z,q = b.loop((z,q))
    return grounded(slot,z,q)

def write(pack):
    if set(b.src.clips()) != {'sword_shield_'+n for n in CLIPS}:
        raise ValueError('Expected all 46 Sword & Shield clips')
    pack.parent.mkdir(parents=True,exist_ok=True)
    with pack.open('wb') as f:
        f.write(struct.pack('<4sHH',b'PLS1',len(CLIPS),60))
        for i,name in enumerate(CLIPS):
            root,q=compile_clip(i)
            values=np.column_stack([root[:,[2,0,1]]*64,q.reshape(len(q),-1)*32767])
            if not np.isfinite(values).all() or abs(values).max()>32767.01:
                raise ValueError(name)
            f.write(struct.pack('<4H',i,len(q),len(b.ids),0)+bytes(b.ids))
            f.write(np.rint(values).astype('<i2').tobytes())
    print(len(CLIPS),'clips,',pack.stat().st_size,'bytes')

if __name__=='__main__':
    write(b.HERE/'pack/Packs/PaladinSword/player/paladin-sword.bin')
