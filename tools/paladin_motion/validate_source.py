"""Validate the user-supplied action bundle and compare its bind measurements with MU."""
import numpy as np
from source import sample, path, clips, bind, index, grip, equipment, _rotation, raw, bones

def check():
    frames=0
    anchors=0
    worst_marker=worst_join=worst_axis=worst_normal=worst_norm=0
    duration=0
    anchored=0
    for name, meta in clips().items():
        p, r, markers = sample(name)
        assert p.shape == (meta['frames']+1, 66, 3)
        assert r.shape == (len(p), 66, 3, 3) and np.isfinite(r).all()
        worst_norm=max(worst_norm, np.max(abs(np.linalg.det(r)-1)))
        frames+=len(p)
        duration+=meta['seconds']
        for i, j in [(47,2),(46,3),(4,4),(63,5),(57,6)]:
            worst_marker=max(worst_marker, np.linalg.norm(p[:,i]-markers[:,j],axis=1).max())
        for i,(label,parent) in enumerate(bones):
            if parent<0 or i in (47,65) or label.startswith('finger'):continue
            subject=p[:,parent]+r[:,parent]@(bind[i]-bind[parent])
            worst_join=max(worst_join,np.linalg.norm(subject-p[:,i],axis=1).max())
        base,tip,shield,normal,up=equipment(name)
        if path(name) is not None:
            anchors+=len(path(name)[0])
            anchored+=1
            worst_axis=max(worst_axis,np.linalg.norm((tip-base)/.72+r[:,65,:,0],axis=1).max())
            worst_normal=max(worst_normal,np.linalg.norm(_rotation(grip(name)[:,3:].astype(float))[:,:,2]-normal,axis=1).max())
    print(f'{len(clips())} clips, {frames} samples, {duration:.5f}s, {len(raw())} floats, {anchored} detailed paths with {anchors} keys.')
    print(f'Worst marker {worst_marker:.5g}, reconstructed joint {worst_join:.5g}, blade axis {worst_axis:.5g}, shield normal {worst_normal:.5g}, rotation determinant {worst_norm:.5g}.')
    assert max(worst_marker,worst_join,worst_axis,worst_normal)<2.e-5

if __name__ == '__main__':
    check()
