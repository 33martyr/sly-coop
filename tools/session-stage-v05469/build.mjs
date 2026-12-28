#!/usr/bin/env node
// Original exact-edge compile/link driver for an isolated R10 source stage.
// No native execution, install, publication, or baseline writes.
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import {spawnSync} from 'node:child_process';
const bad=m=>{throw Error(m)};
const inside=(p,c)=>{const a=path.relative(p,c);return a===''||(!path.isAbsolute(a)&&a!=='..'&&!a.startsWith('..'+path.sep))};
const q=p=>{if(/["\r\n]/.test(p))bad('Unsafe response argument');return '"'+p.replaceAll('\\','/')+'"'};
const file=p=>{const a=fs.realpathSync(p);if(!fs.statSync(a).isFile())bad('Missing file '+p);return a};
const hash=p=>crypto.createHash('sha256').update(fs.readFileSync(p)).digest('hex');
function words(s){const result=[];let w='';for(let i=0;i<s.length;i++){const c=s[i];if(c==='$'){const x=s[++i];if(!['$',':',' '].includes(x))bad('Unsupported Ninja escape');w+=x}else if(/\s/.test(c)){if(w){result.push(w);w=''}}else w+=c}if(w)result.push(w);return result}
function properties(lines,index){const p=new Map();for(let i=index+1;i<lines.length&&lines[i].startsWith(' ');i++){const m=/^  ([A-Z_]+) = (.*)$/.exec(lines[i]);if(m)p.set(m[1],m[2])}return p}
function run(){
 const arg={dry:false};for(let i=2;i<process.argv.length;i++){
  const k=process.argv[i];if(k==='--dry-run'){arg.dry=true;continue}
  const v=process.argv[++i];if(!v||!['--build','--stage','--out'].includes(k)||arg[k])bad('Invalid argument '+k);arg[k]=v;
 }
 const build=fs.realpathSync(arg['--build']||bad('Supply --build')),stage=fs.realpathSync(arg['--stage']||bad('Supply --stage'));
 const desired=path.resolve(arg['--out']||bad('Supply --out NEW_CANDIDATE_DIR')),out=path.join(fs.realpathSync(path.dirname(desired)),path.basename(desired));
 const base=fs.realpathSync(path.join(path.dirname(build),'source','Sly2-Release'));
 if(inside(path.dirname(build),out)||inside(stage,out)||inside(path.dirname(build),stage)||fs.existsSync(out))bad('Use NEW isolated stage/output outside baseline');
 const manifest=JSON.parse(fs.readFileSync(path.join(stage,'stage-manifest.json'),'utf8'));
 if(manifest.target!=='SafeHouse 0.5.469'||manifest.kind!=='R10 single bus roots/control only')bad('Unexpected stage manifest');
 for(const [rel,want] of Object.entries(manifest.files)){const p=file(path.join(stage,rel));if(!inside(stage,p)||hash(p)!==want)bad('Stage hash mismatch: '+rel)}
 for(const [name,want] of [['pickup.cpp',manifest.pinned.pickup],['update.cpp',manifest.pinned.update]])
  if(hash(path.join(base,name))!==want)bad('Baseline independent world hook unexpectedly present');
 for(const k of ['pickup.cpp','update.cpp','open-sly-clues','open-sly-mission','open-sly-motor'])
  if(fs.existsSync(path.join(stage,k)))bad('Unexpected legacy stage path '+k);
 const cache=fs.readFileSync(path.join(build,'CMakeCache.txt'),'utf8');
 const compiler=file(cache.match(/^CMAKE_CXX_COMPILER:[^=]+=(.+)$/m)?.[1]?.trim()||'');
 if(!/x86_64-w64-mingw32-clang\+\+\.exe$/i.test(compiler))bad('Wrong baseline compiler');
 const lines=fs.readFileSync(path.join(build,'build.ninja'),'utf8').replace(/\r/g,'').split('\n');
 const prefix='runtime/CMakeFiles/Sly2-Release.dir/';
 const plan=[
  {name:'game.cpp',source:'game.cpp',edge:'game.cpp.obj',replace:true},
  {name:'render.cpp',source:'render.cpp',edge:'render.cpp.obj',replace:true},
  {name:'net_transport.cpp',source:'session-bus-v05469/net_transport.cpp',edge:'open-sly-presence/src/net_transport.cpp.obj',replace:true},
  {name:'pose_codec.cpp',source:'session-runtime-v05469/pose_codec.cpp',edge:'open-sly-presence/src/game_bridge.cpp.obj',replace:true},
  {name:'coop_state.cpp',source:'session-runtime-v05469/coop_state.cpp',edge:'open-sly-presence/src/game_bridge.cpp.obj',replace:false}
 ];
 const objectsDir=path.join(out,'objects'),newObjects=new Map(),jobs=[];
 for(const a of plan){
  const starts='build '+prefix+a.edge+': CXX_COMPILER__Sly2-Release_unscanned_Release ';
  const indexes=lines.flatMap((l,i)=>l.startsWith(starts)?[i]:[]);
  if(indexes.length!==1)bad('Expected exact compile edge '+a.edge);
  const p=properties(lines,indexes[0]);
  for(const k of ['DEFINES','FLAGS','INCLUDES'])if(!p.has(k)||/[\r\n$]/.test(p.get(k)))bad('Unexpected compile properties '+k);
  if(!p.get('FLAGS').includes('-std=gnu++20')||!p.get('FLAGS').includes('sly_win32_compat.h'))bad('Unexpected native compiler flags');
  const obj=path.join(objectsDir,a.name+'.obj'),src=file(path.join(stage,a.source));
  const result={...a,obj,rsp:obj+'.rsp',log:obj+'.log'};
  // Stage headers are authoritative: quoted net_transport.hpp in TCP source,
  // then shared include and the same single motor helper directory.
  result.response=[p.get('DEFINES'),
   '-I'+q(path.join(stage,'shared-include')),
   '-I'+q(path.join(stage,'session-bus-v05469')),
   '-I'+q(path.join(stage,'session-runtime-v05469')),
   p.get('INCLUDES'),p.get('FLAGS'),'-iquote '+q(stage),'-iquote '+q(base),'-c '+q(src),'-o '+q(obj)].join('\n')+'\n';
  jobs.push(result);if(a.replace)newObjects.set(prefix+a.edge,obj);
 }
 const ix=lines.flatMap((l,i)=>l.startsWith('build runtime/Sly2-Release.exe: CXX_EXECUTABLE_LINKER__Sly2-Release_Release ')?[i]:[]);
 if(ix.length!==1)bad('Expected one runtime link edge');
 const edge=words(lines[ix[0]]),sep=edge.indexOf('|'),inputs=edge.slice(3,sep);
 if(sep<3||inputs.length<100)bad('Unexpected link inputs');
 const props=properties(lines,ix[0]);
 for(const k of ['FLAGS','LINK_PATH','LINK_LIBRARIES'])if(!props.has(k)||/[\r\n$]/.test(props.get(k)))bad('Unexpected link properties '+k);
 if(props.get('FLAGS').trim()!=='-O1 -DNDEBUG'||(props.get('LINK_FLAGS')||'').trim())bad('Unexpected runtime link flags');
 const rules=fs.readFileSync(path.join(build,'CMakeFiles/rules.ninja'),'utf8').replace(/\r/g,'');
 const rule=rules.match(/rule CXX_EXECUTABLE_LINKER__Sly2-Release_Release\n([\s\S]*?)\n\n/);
 if(!rule||!rule[1].includes('rspfile_content = $in $LINK_PATH $LINK_LIBRARIES')||!rule[1].includes('-Wl,--major-image-version,0,--minor-image-version,0'))bad('Unexpected linker rule');
 if(inputs.some(x=>x.endsWith('/coop_state.cpp.obj')))bad('Legacy state object already present; do not duplicate');
 const used=new Set();
 const actual=inputs.map(item=>{
  if(!item.startsWith(prefix)||!/\.(obj|res)$/.test(item))bad('Unexpected link input: '+item);
  if(newObjects.has(item)){used.add(item);return newObjects.get(item)}
  return file(path.join(build,item));
 });
 if(used.size!==newObjects.size)bad('Expected exact nested replacement unavailable');
 actual.push(jobs.find(x=>!x.replace).obj);
 if(actual.filter(p=>p.endsWith('net_transport.cpp.obj')).length!==1||actual.filter(p=>p.endsWith('coop_state.cpp.obj')).length!==1||
    actual.some(p=>p.endsWith('game_bridge.cpp.obj')))bad('Duplicate transport/state or legacy bridge still in link');
 // Baseline original pickup/update objects used (not R9 combined patched TUs).
 if(!actual.includes(file(path.join(build,prefix+'pickup.cpp.obj')))||!actual.includes(file(path.join(build,prefix+'update.cpp.obj'))))bad('Pristine baseline world objects not retained');
 console.log((arg.dry?'DRY RUN: ':'')+jobs.length+' isolated compile jobs, '+actual.length+' link objects/resources, exact nested net/bridge replaced, no legacy PresenceRoom impl, one coop_state extra.');
 if(arg.dry){console.log('Output candidate: '+path.join(out,'Sly2-Release.exe'));return}
 fs.mkdirSync(out);fs.mkdirSync(objectsDir);
 const env={...process.env,PATH:path.dirname(compiler)+';'+process.env.PATH};
 for(const j of jobs){
  fs.writeFileSync(j.rsp,j.response,{flag:'wx'});
  const fd=fs.openSync(j.log,'wx');let result;
  try{result=spawnSync(compiler,['@'+j.rsp],{cwd:build,env,windowsHide:true,stdio:['ignore',fd,fd]})}finally{fs.closeSync(fd)}
  if(result.error||result.status!==0||!fs.existsSync(j.obj)||!fs.statSync(j.obj).size)bad('Compile failed '+j.name+'; inspect '+j.log);
  console.log(j.name+' compiled: '+fs.statSync(j.obj).size+' bytes');
 }
 const exe=path.join(out,'Sly2-Release.exe'),rsp=exe+'.rsp',implib=exe+'.import.a',log=exe+'.link.log';
 fs.writeFileSync(rsp,actual.map(q).join('\n')+'\n'+props.get('LINK_PATH')+'\n'+props.get('LINK_LIBRARIES')+'\n',{flag:'wx'});
 const fd=fs.openSync(log,'wx');let result;
 try{result=spawnSync(compiler,['-O1','-DNDEBUG','@'+rsp,'-o',exe,'-Wl,--out-implib,'+implib,'-Wl,--major-image-version,0,--minor-image-version,0'],{cwd:build,env,windowsHide:true,stdio:['ignore',fd,fd]})}finally{fs.closeSync(fd)}
 if(result.error||result.status!==0||!fs.existsSync(exe)||!fs.statSync(exe).size)bad('Link failed; inspect '+log);
 console.log('Linked isolated candidate SHA256 '+hash(exe)+'; NOT runtime-tested.');
}
try{run()}catch(e){console.error(e.message);process.exitCode=1}
