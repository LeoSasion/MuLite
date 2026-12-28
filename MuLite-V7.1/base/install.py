#!/usr/bin/env python3
"""MuLite V7. Run in a Mu-Linux checkout. Preview by default."""
import argparse,hashlib,json,subprocess,sys,tempfile
from pathlib import Path

HERE=Path(__file__).resolve().parent
PATCH=HERE/'classic.patch'
ROOT=Path('client/bin/Client')
PLAYER='Content/player/base/player.bmd'
MODEL=ROOT/PLAYER
V6=Path('server/MuServer/Data/Message_Chs.txt')
MARK=Path('client/tools/mulite-v7-player.json')
ENTRY=Path('client/src/game/item/ArmorSetBonus.h')
TOOLS=Path('client/tools')
def need(ok,msg):
    if not ok: raise ValueError(msg)
def safe(p):
    need(not p.is_absolute() and '..' not in p.parts and not p.is_symlink() and p.resolve()==p.absolute(),f'路径异常 {p}')
    return p
def git(*args):
    return subprocess.check_output(['git','--literal-pathspecs',*args])
def read(n):
    return json.loads((HERE/n).read_text('utf8'))
def digest(p):
    data=p.read_bytes()
    return hashlib.sha1(b'blob %d\0'%len(data)+data).hexdigest()
def tree():
    files=read('client.json')
    rec=json.loads(safe(MARK).read_text('utf8'))
    need(rec['slots']==[68,69,70,71,73] and rec['actions']>131,'动作校验记录不完整')
    files[PLAYER]=rec['player']
    return files
def removed():
    files={safe(Path(k)):h for k,h in read('remove.json').items()}
    before=read('base/client.json')
    kept=read('client.json')
    need(len(files)==111 and len(kept)==2080 and files=={ROOT/k:h for k,(n,h) in before.items() if k not in kept},'资源清单不匹配')
    return files
def check_assets(files):
    paths=[*files,MODEL]
    byname={}
    for row in git('ls-files','--stage','-z','--',*paths).split(b'\0'):
        if row:
            meta,name=row.split(b'\t',1)
            mode,sha,stage=meta.split()
            need(stage==b'0' and mode.startswith(b'100'),f'索引异常 {name!r}')
            byname[Path(name.decode())]=sha.decode()
    for p,h in {**files,MODEL:read('base/client.json')[PLAYER][1]}.items():
        need(safe(p).is_file() and digest(p)==h,f'资源缺失或被改动，停止 {p}')
        # The previous version generates the text sidecar outside the index.
        if p.name!='CustomAnim.txt':
            need(byname.get(p)==h,f'索引版本不符 {p}')
    git('diff','--cached','--quiet','HEAD','--',*[p for p in paths if p.name!='CustomAnim.txt'])
    for folder in ['Content/skin','Content/npc/unused']:
        for p in safe(ROOT/folder).rglob('*'):
            need(not p.is_symlink() and (p.is_dir() or p in files),f'存在自定义文件，停止 {p}')

def prepare(work):
    # Use only the pinned checkout's own model editor, before retiring it.
    for k,h in read('tools.json').items():
        need(k in ('gen_customanim.py','patch_player_actions.py'),'无效工具名')
        src=safe(TOOLS/k)
        (work/k).write_bytes(src.read_bytes())
        need(digest(work/k)==h,f'模型工具版本不符 {src}')
    out=work/'clean.bmd'
    cmd=[sys.executable,'-I','-S','-B','-c',"""
import sys,runpy,json
from pathlib import Path
sys.path.insert(0,str(Path.cwd()))
import gen_customanim as model
src,dst=sys.argv[1:]
slots=[68,69,70,71,73]
# Keep indices stable. Slot 1 is the original idle placeholder in these gaps.
a,b=model.load(src)
if len(a)<=131 or not b: raise ValueError('Unexpected player skeleton')
sys.argv=['patch_player_actions.py',src,src,','.join(str(i)+':1' for i in slots),dst]
runpy.run_path('patch_player_actions.py',run_name='__main__')
c,d=model.load(dst)
if len(c)!=len(a) or len(b)!=len(d): raise ValueError('Action or bone count changed')
for i in range(len(a)):
    j=1 if i in slots else i
    if a[j]!=c[i]: raise ValueError('Action mismatch '+str(i))
    for x,y in zip(b,d):
        if (x is None)!=(y is None) or (x and (x[:2]!=y[:2] or x[2][j]!=y[2][i])):
            raise ValueError('Bone mismatch '+str(i))
print(len(a))
""",str(MODEL.resolve()),str(out.resolve())]
    count=int(subprocess.check_output(cmd,cwd=work,text=True).splitlines()[-1])
    return out,dict(player=[out.stat().st_size,digest(out)],slots=[68,69,70,71,73],actions=count)
def installed(files):
    need(safe(ENTRY).is_file() and safe(MARK).is_file(),'V7 安装不完整')
    need([safe(MODEL).stat().st_size,digest(MODEL)]==tree()[PLAYER],'玩家模型与安装记录不匹配')
    for p in files: need(not p.exists(),f'资源仍在 {p}')
    git('apply','--reverse','--check','--whitespace=nowarn',PATCH)

def apply(files,work,out,rec):
    moved=[]
    git('apply','--whitespace=error-all',PATCH)
    try:
        for p,h in {**files,MODEL:read('base/client.json')[PLAYER][1]}.items():
            need(safe(p).is_file() and digest(p)==h,f'执行期间内容变化 {p}')
            dest=work/'old'/p
            dest.parent.mkdir(exist_ok=True,parents=True)
            p.rename(dest)
            moved.append((p,dest))
        out.rename(MODEL)
        MARK.write_text(json.dumps(rec,indent=2)+'\n','utf8')
        installed(files)
        for base in [ROOT/'Content/skin',ROOT/'Content/npc/unused']:
            for d in sorted(base.rglob('*'),key=lambda t:-len(t.parts)):
                if d.is_dir() and not any(d.iterdir()):d.rmdir()
            if base.is_dir() and not any(base.iterdir()):base.rmdir()
        tracked = [Path(v.decode()) for v in git('ls-files','-z','--',*files).split(b'\0') if v]
        git('add','-f','-A','--',*tracked,MODEL,MARK)
    except BaseException:
        MARK.unlink(missing_ok=True)
        for p,dest in reversed(moved):
            p.parent.mkdir(exist_ok=True,parents=True)
            dest.replace(p)
        git('apply','--reverse','--whitespace=nowarn',PATCH)
        raise

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--apply',action='store_true')
    opt=parser.parse_args()
    need(sys.version_info>=(3,11),'需要 Python 3.11+')
    need(Path(git('rev-parse','--show-toplevel').decode().strip()).resolve()==Path.cwd(),'请从仓库根目录运行')
    files=removed()
    if safe(ENTRY).exists() or safe(MARK).exists():
        installed(files)
        print('V7 已安装，源码补丁和动作记录校验通过。')
        return
    if not safe(V6).exists():
        subprocess.run([sys.executable,HERE/'base/install.py']+(['--apply'] if opt.apply else []),check=True)
        if not opt.apply:
            print('基础预检完成。应用时逐阶段安装，V6 完成后再次检查 V7。')
            return
    git('apply','--check','--whitespace=error-all',PATCH)
    check_assets(files)
    with tempfile.TemporaryDirectory(prefix='.mulite-v7-',dir='.') as tmp:
        out,rec=prepare(Path(tmp))
        size=sum(n for n,h in read('client.json').values())-MODEL.stat().st_size+out.stat().st_size
        print(f"动作槽 {rec['actions']} 个，回填 5 个扩展槽。移除 111 个资源，预计剩余 {size:,} 字节，{size/1048576:.2f} MiB。")
        if not opt.apply:
            print('预检通过。加 --apply 执行。')
            return
        apply(files,Path(tmp),out,rec)
    print('V7 完成。请执行 verify.py 并重新构建双端。')

if __name__=='__main__':
    try:main()
    except (OSError,ValueError,KeyError,subprocess.CalledProcessError) as e:
        sys.exit('安装停止，请检查上方错误。'+(str(e)[:180] if not isinstance(e,subprocess.CalledProcessError) else ''))
