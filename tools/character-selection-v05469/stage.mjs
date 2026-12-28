// Private exact-version build. Original checkout and installed game are read only.
import fs from 'node:fs';import path from 'node:path';import {spawnSync} from 'node:child_process';import {fileURLToPath} from 'node:url';
const here=path.dirname(fileURLToPath(import.meta.url)),repo=path.resolve(here,'../..');
const [s,b,o]=process.argv.slice(2);if(!s||!b||!o||process.platform!=='win32')throw Error('node stage.mjs SAFEHOUSE_SOURCE CMAKE_BUILD NEW_SCRATCH_SUBDIRECTORY');
const src=fs.realpathSync(s),build=fs.realpathSync(b),out=path.resolve(o);
const inside=(d,p)=>{const a=path.relative(d,p);return a===''||(!path.isAbsolute(a)&&a!=='..'&&!a.startsWith('..'+path.sep));};
if(inside(src,out)||inside(build,out)||inside(repo,out)||fs.existsSync(out))throw Error('Need new, external scratch directory');
fs.mkdirSync(out);let text=fs.readFileSync(path.join(src,'Sly2-Release','debugmenu.cpp'),'utf8');
function once(a,z){if(text.split(a).length!==2)throw Error('Native source shape does not match pinned revision: '+a);text=text.replace(a,z);}
once('#include "pccharacter.h"','#include "pccharacter.h"\n#include "native_selection.hpp"');
once('    OnPcWorldStep(psw, true);','    static slycoop::select05469::Startup isolatedSelection;\n    isolatedSelection.step(psw,[](SW* w,LO* actor){SwitchCharacter(w,actor);});\n    OnPcWorldStep(psw, true);');
const staged=path.join(out,'debugmenu.cpp'),obj=path.join(out,'debugmenu.cpp.obj'),rsp=path.join(out,'compile.rsp');fs.writeFileSync(staged,text);
const ninja=fs.readFileSync(path.join(build,'build.ninja'),'utf8').replaceAll('\r','').split('\n'), ix=ninja.findIndex(s=>s.startsWith('build runtime/CMakeFiles/Sly2-Release.dir/debugmenu.cpp.obj: CXX_COMPILER__'));
if(ix<0)throw Error('Missing native debug menu compile row');const props=Object.fromEntries(ninja.slice(ix+1,ix+10).map(s=>s.match(/^  ([A-Z_]+) = (.*)$/)).filter(Boolean).map(m=>[m[1],m[2]]));
const cache=fs.readFileSync(path.join(build,'CMakeCache.txt'),'utf8'), compiler=cache.match(/^CMAKE_CXX_COMPILER:[^=]+=(.+)$/m)?.[1]?.trim();if(!compiler||!props.DEFINES||!props.FLAGS||!props.INCLUDES)throw Error('Unexpected build manifest');
const q=p=>'"'+p.replaceAll('\\','/')+'"';fs.writeFileSync(rsp,[props.DEFINES,props.FLAGS,props.INCLUDES,'-I'+q(here),'-c',q(staged),'-o',q(obj)].join('\n'));
function run(exe,args,cwd){const r=spawnSync(exe,args,{cwd,stdio:'inherit',windowsHide:true});if(r.status!==0)throw Error('Failed: '+exe+' ('+r.status+')');}
run(compiler,['@'+rsp],build);run(process.execPath,[path.join(repo,'tools','build-v05469','link-candidate.mjs'),'--build',build,'--output',path.join(out,'Sly2-Release.exe'),'--replace','debugmenu.cpp='+obj],out);
