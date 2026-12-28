// Stage only original single-TU edits in a fresh external scratch directory.
// Never edits the supplied checkout, installation, reference binary or a save.
import fs from 'node:fs'; import path from 'node:path'; import {spawnSync} from 'node:child_process';import {fileURLToPath} from 'node:url';
const here=path.dirname(fileURLToPath(import.meta.url)), repo=path.resolve(here,'../..');
const [srcarg,barg,outarg]=process.argv.slice(2);
if(!srcarg||!barg||!outarg||process.platform!=='win32')throw Error('node stage-candidate.mjs LOCAL_SOURCE CMAKE_BUILD NEW_SCRATCH_SUBDIRECTORY');
const src=fs.realpathSync(srcarg),build=fs.realpathSync(barg),out=path.resolve(outarg);
const inside=(dir,p)=>{const a=path.relative(dir,p);return a===''||(!path.isAbsolute(a)&&a!=='..'&&!a.startsWith('..'+path.sep));};
if(inside(src,out)||inside(build,out)||inside(repo,out)||fs.existsSync(out))throw Error('Choose a new, empty scratch directory outside project, checkout and build');
fs.mkdirSync(out);const game=path.join(src,'Sly2-Release','game.cpp');let text=fs.readFileSync(game,'utf8');
function once(a,b){if(text.split(a).length!==2)throw Error('Unexpected game revision/bridge: '+a);text=text.replace(a,b);}
once('#include "open-sly-presence/adapter.inc"','#include "open-sly-presence/adapter.inc"\n#include "session.hpp"');
once('open_sly_presence::Session openPresence;','open_sly_presence::Session openPresence;\n    slycoop::mission05469::Session missionRoom;');
once('openPresence.step(psw.get());','openPresence.step(psw.get());\n        missionRoom.step(psw.get());');
const staged=path.join(out,'game.cpp'),obj=path.join(out,'game.cpp.obj'),rsp=path.join(out,'compile.rsp');fs.writeFileSync(staged,text);
const ninja=fs.readFileSync(path.join(build,'build.ninja'),'utf8').replaceAll('\r','').split('\n'), ix=ninja.findIndex(s=>s.startsWith('build runtime/CMakeFiles/Sly2-Release.dir/game.cpp.obj: CXX_COMPILER__'));
if(ix<0)throw Error('Missing native game.cpp compile row');const props=Object.fromEntries(ninja.slice(ix+1,ix+10).map(s=>s.match(/^  ([A-Z_]+) = (.*)$/)).filter(Boolean).map(m=>[m[1],m[2]]));
const cache=fs.readFileSync(path.join(build,'CMakeCache.txt'),'utf8'), compiler=cache.match(/^CMAKE_CXX_COMPILER:[^=]+=(.+)$/m)?.[1]?.trim();if(!compiler||!props.DEFINES||!props.FLAGS||!props.INCLUDES)throw Error('Unexpected build manifest');
const q=p=>'"'+p.replaceAll('\\','/')+'"';fs.writeFileSync(rsp,[props.DEFINES,props.FLAGS,props.INCLUDES,'-I'+q(here),'-c',q(staged),'-o',q(obj)].join('\n'));
function run(exe,args,cwd){const r=spawnSync(exe,args,{cwd,stdio:'inherit',windowsHide:true});if(r.status!==0)throw Error('Failed: '+exe+' ('+r.status+')');}
run(compiler,['@'+rsp],build);run(process.execPath,[path.join(repo,'tools','build-v05469','link-candidate.mjs'),'--build',build,'--output',path.join(out,'Sly2-Release.exe'),'--replace','game.cpp='+obj],out);
