#!/usr/bin/env node
// Link neutral puppet overlay using exact, already successful immutable R10 build objects.
// Recompile game TU only; no game execution, installed game paths, or baseline writes.
import fs from 'node:fs';import path from 'node:path';import crypto from 'node:crypto';import {spawnSync} from 'node:child_process';
const fail=m=>{throw Error(m)};
const h=b=>crypto.createHash('sha256').update(b).digest('hex');
const read=p=>fs.readFileSync(p);
const hash=p=>h(read(p));
const slash=p=>p.replaceAll('\\','/');
const contains=(p,c)=>{const a=path.relative(p,c);return a===''||(!path.isAbsolute(a)&&a!=='..'&&!a.startsWith('..'+path.sep))};
function once(s,a,b){if(s.split(a).length!==2)fail('Ambiguous immutable build response: '+a.slice(-90));return s.replace(a,b)}
function manifest(stage,kind){const f=path.join(stage,'stage-manifest.json');const m=JSON.parse(read(f));if(m.kind!==kind||m.target!=='SafeHouse 0.5.469'||m.upstream!=='41f2b459de3a3154715b363acc5fa35119e57ddb')fail('Wrong manifest');for(const [rel,w] of Object.entries(m.files)){const p=fs.realpathSync(path.join(stage,rel));if(!contains(stage,p)||hash(p)!==w)fail('Stage file mismatch '+rel)}return m}
function run(){
 const arg={};for(let i=2;i<process.argv.length;i++){const k=process.argv[i],v=process.argv[++i];if(!['--build','--r10-stage','--r10-linked','--puppet-stage','--out'].includes(k)||!v||arg[k])fail('Invalid argument '+k);arg[k]=v}
 const base=fs.realpathSync(arg['--build']||fail('Missing baseline build'));const r10=fs.realpathSync(arg['--r10-stage']||fail('Missing base stage'));const linked=fs.realpathSync(arg['--r10-linked']||fail('Missing successful R10 link directory'));const stage=fs.realpathSync(arg['--puppet-stage']||fail('Missing puppet stage'));const target=path.resolve(arg['--out']||fail('Missing new output'));const out=path.join(fs.realpathSync(path.dirname(target)),path.basename(target));
 if(fs.existsSync(out)||[base,r10,linked,stage].some(p=>contains(p,out)||contains(out,p)))fail('Output must be an unused standalone candidate directory');
 const m=manifest(r10,'R10 single bus roots/control only');const n=manifest(stage,'R10 isolated native-neutral puppet visual-only');if(n.parentManifest!==hash(path.join(r10,'stage-manifest.json')))fail('Puppet stage parent mismatch');
 const modified=new Set(['game.cpp','open-sly-presence/adapter.inc','avatar-v05469/native_clip.hpp']);
 for(const [rel,w] of Object.entries(m.files))if(!modified.has(rel)&&n.files[rel]!==w)fail('Non-game object source changed '+rel);
 const compiler=fs.realpathSync(read(path.join(base,'CMakeCache.txt')).toString('utf8').match(/^CMAKE_CXX_COMPILER:[^=]+=(.+)$/m)?.[1]?.trim()||'');if(!/x86_64-w64-mingw32-clang\+\+\.exe$/i.test(compiler))fail('Wrong baseline compiler');
 const oldGame=path.join(linked,'objects/game.cpp.obj');const newGame=path.join(out,'game.cpp.obj');const oldExe=path.join(linked,'Sly2-Release.exe');
 for(const f of [oldGame,oldExe,path.join(linked,'objects/render.cpp.obj'),path.join(linked,'objects/net_transport.cpp.obj'),path.join(linked,'objects/pose_codec.cpp.obj'),path.join(linked,'objects/coop_state.cpp.obj')])if(!fs.statSync(f).isFile()||fs.statSync(f).size<1)fail('Missing completed R10 artifact');
 let cc=read(oldGame+'.rsp').toString('utf8');if(!cc.includes(' -std=gnu++20')&&!cc.includes('-std=gnu++20'))fail('Unknown compile response');
 if(!cc.includes(slash(r10))||!cc.includes(slash(oldGame)))fail('Response not from chosen R10 linked stage');
 cc=cc.replaceAll(slash(r10),slash(stage));cc=once(cc,'"'+slash(oldGame)+'"','"'+slash(newGame)+'"');
 let ld=read(oldExe+'.rsp').toString('utf8');ld=once(ld,'"'+slash(oldGame)+'"','"'+slash(newGame)+'"');
 const before={r10Exe:hash(oldExe),game:hash(oldGame),render:hash(path.join(linked,'objects/render.cpp.obj')),net:hash(path.join(linked,'objects/net_transport.cpp.obj')),pose:hash(path.join(linked,'objects/pose_codec.cpp.obj')),state:hash(path.join(linked,'objects/coop_state.cpp.obj'))};
 fs.mkdirSync(out);const cr=newGame+'.rsp',cl=newGame+'.log',exe=path.join(out,'Sly2-Release.exe'),lr=exe+'.rsp',ll=exe+'.link.log';fs.writeFileSync(cr,cc,{flag:'wx'});fs.writeFileSync(lr,ld,{flag:'wx'});
 const env={...process.env,PATH:path.dirname(compiler)+';'+process.env.PATH};
 function run(args,log){const fd=fs.openSync(log,'wx');let r;try{r=spawnSync(compiler,args,{cwd:base,env,windowsHide:true,stdio:['ignore',fd,fd]})}finally{fs.closeSync(fd)}if(r.error||r.status!==0)fail('Native tool failed; read '+log)}
 run(['@'+cr],cl);if(!fs.statSync(newGame).size)fail('Empty game OBJ');console.log('Puppet game.cpp compiled: '+fs.statSync(newGame).size+' bytes');
 run(['-O1','-DNDEBUG','@'+lr,'-o',exe,'-Wl,--out-implib,'+exe+'.import.a','-Wl,--major-image-version,0,--minor-image-version,0'],ll);if(!fs.statSync(exe).size)fail('Empty executable');
 if(before.r10Exe!==hash(oldExe)||before.game!==hash(oldGame)||before.render!==hash(path.join(linked,'objects/render.cpp.obj'))||before.net!==hash(path.join(linked,'objects/net_transport.cpp.obj'))||before.pose!==hash(path.join(linked,'objects/pose_codec.cpp.obj'))||before.state!==hash(path.join(linked,'objects/coop_state.cpp.obj')))fail('R10 artifacts changed unexpectedly');
 fs.writeFileSync(path.join(out,'build-evidence.json'),JSON.stringify({kind:n.kind,parent:before,gameObj:hash(newGame),exe:hash(exe),runtimeTested:false},null,2),{flag:'wx'});console.log('Linked isolated puppet candidate SHA256 '+hash(exe)+'; NOT runtime-tested.');
}
try{run()}catch(e){console.error(e.message);process.exitCode=1;}
