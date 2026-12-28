import json,tomllib,tempfile,shutil,subprocess
from pathlib import Path as P
from install import read, ROOT
base=P.cwd()
d=read('base/client.json')
a={k[8:]:t[8:] for k,t in read('remove.json').items() if t}
with tempfile.TemporaryDirectory(dir=base) as tmp:
 root=P(tmp)
 game=root/'Content'
 game.mkdir()
 shutil.copy(ROOT/'Content/alias.toml',game)
 cases=[]
 for i,(old,new) in enumerate(a.items()):
  target=game/new
  target.parent.mkdir(parents=True,exist_ok=True)
  target.write_bytes(d['Content/'+old][1].encode())
  assert d['Content/'+new]==d['Content/'+old]
  tail=P(old).name
  if old=='ui/login/WideEarth.ozj':source='Logo'
  else:
   directory=(game/old).parent
   directory.mkdir(parents=True,exist_ok=True)
   toml=ROOT/'Content'/P(old).parent/(old.split('/')[0]+'.toml')
   shutil.copy(toml,directory)
   source=tomllib.loads(toml.read_text('utf8'))['source']
  cases.append([old,new,source,tail])
 text=r'''
#include "platform/ContentLayers.h"
#include <cassert>
#include <filesystem>
#include <iostream>
#include <fstream>
using namespace Platform::ContentLayers;
namespace fs=std::filesystem;
std::string actual(const std::string&p){
 for(auto& c:Candidates(p.c_str())) if(fs::is_regular_file(c.path))return c.path;
 return "";
}
void check(std::string old,std::string dest,std::string source,std::string file){
 const auto target="Content/"+dest;
 const auto legacy="Data/"+source+"/"+file;
 if(actual(legacy)!=target)std::cerr<<legacy<<" -> "<<actual(legacy)<<" expected "<<target<<"\n";
 assert(actual(legacy)==target);
 assert(actual("Data/"+old)==target);
 assert(actual("Content/"+old)==target);
 bool seen=false;
 for(auto item:List(("Data/"+source).c_str()))if(item.name==file){assert(item.path==target);seen=true;}
 if(!seen)std::cerr<<"missing "<<legacy<<"\n";
 assert(seen);
}
int main(){Init();
'''+''.join('check('+','.join(map(json.dumps,x))+');\n' for x in cases)+r'''
 fs::create_directories("Packs/test/ui/login");
 std::ofstream("Packs/test/ui/login/WideEarth.ozj")<<"user";
 Init();
 assert(actual("Data/Logo/WideEarth.ozj")=="Packs/test/ui/login/WideEarth.ozj");
 std::cout<<"47 shared resources + overrides OK\n";
}
'''
 (root/'check.cpp').write_text(text)
 subprocess.run(['g++','-std=c++17','-Iclient/src',root/'check.cpp','client/src/platform/ContentLayers.cpp','-o',root/'check'],check=True)
 subprocess.run(['./check'],check=True,cwd=root)
