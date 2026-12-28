#!/usr/bin/env node
// Original helper for immutable staged native TUs; reuses only the exact existing CMake/Ninja flags.
// No shell evaluation; compile outputs and response/logs are in a distinct candidate directory.
import fs from 'node:fs';
import path from 'node:path';
import {spawnSync} from 'node:child_process';
const usage='node compile-stage.mjs --build BASELINE_BUILD --stage STAGED_Sly2-Release --out NEW_OBJECT_DIR --unit game.cpp [--unit render.cpp] [--dry-run]';
const bad=m=>{throw Error(m)};
const inside=(p,c)=>{const a=path.relative(p,c);return a===''||(!path.isAbsolute(a)&&a!=='..'&&!a.startsWith('..'+path.sep));};
const q=p=>{if(/["\r\n]/.test(p))bad('Unsafe response argument');return '"'+p.replaceAll('\\','/')+'"';};
function plain(p){const a=fs.realpathSync(p);if(!fs.statSync(a).isFile())bad('Missing file '+p);return a;}
function run(){
 const c={units:[],dry:false};
 for(let i=2;i<process.argv.length;i++){
  const k=process.argv[i];if(k==='--dry-run'){c.dry=true;continue;}
  const v=process.argv[++i];if(!v)bad(usage);
  if(k==='--unit'){if(!/^[-a-zA-Z0-9_]+\.cpp$/.test(v)||c.units.includes(v))bad('Bad/duplicate unit');c.units.push(v);}
  else if(['--build','--stage','--out'].includes(k)){const n=k.slice(2);if(c[n])bad('Duplicate '+k);c[n]=v;}
  else bad(usage);
 }
 if(process.platform!=='win32'||!c.build||!c.stage||!c.out||!c.units.length)bad(usage);
 const b=fs.realpathSync(c.build),stage=fs.realpathSync(c.stage),request=path.resolve(c.out),parent=fs.realpathSync(path.dirname(request)),out=path.join(parent,path.basename(request));
 if(inside(path.dirname(b),out)||inside(path.dirname(b),stage)||inside(stage,out)||fs.existsSync(out))bad('Use a NEW isolated object directory outside stage and baseline workspace');
 const base=fs.realpathSync(path.join(path.dirname(b),'source','Sly2-Release'));
 const cache=fs.readFileSync(path.join(b,'CMakeCache.txt'),'utf8'),compiler=plain(cache.match(/^CMAKE_CXX_COMPILER:[^=]+=(.+)$/m)?.[1]?.trim()||'');
 if(!/x86_64-w64-mingw32-clang\+\+\.exe$/i.test(compiler))bad('Wrong baseline compiler');
 const lines=fs.readFileSync(path.join(b,'build.ninja'),'utf8').replace(/\r/g,'').split('\n');
 const jobs=[];
 for(const unit of c.units){
  const edge='build runtime/CMakeFiles/Sly2-Release.dir/'+unit+'.obj: CXX_COMPILER__Sly2-Release_unscanned_Release ';
  const indexes=lines.flatMap((l,i)=>l.startsWith(edge)?[i]:[]);
  if(indexes.length!==1)bad('Expected one native compile edge for '+unit);
  const props=new Map();for(let i=indexes[0]+1;i<lines.length&&lines[i].startsWith(' ');i++){const m=/^  ([A-Z_]+) = (.*)$/.exec(lines[i]);if(m)props.set(m[1],m[2]);}
  for(const k of ['DEFINES','FLAGS','INCLUDES'])if(!props.has(k)||/[\r\n$]/.test(props.get(k)))bad('Unexpected compile metadata '+k);
  if(!props.get('FLAGS').includes('-std=gnu++20')||!props.get('FLAGS').includes('sly_win32_compat.h'))bad('Unexpected native compiler flags');
  const source=plain(path.join(stage,unit));if(!inside(stage,source))bad('Stage source resolves outside stage');
  const obj=path.join(out,unit+'.obj');
  const response=[props.get('DEFINES'),props.get('INCLUDES'),props.get('FLAGS'),'-iquote '+q(stage),'-iquote '+q(base),'-c '+q(source),'-o '+q(obj)].join('\n')+'\n';
  jobs.push({obj,response,unit,rsp:obj+'.rsp',log:obj+'.log'});
 }
 console.log((c.dry?'DRY RUN: ':'')+jobs.length+' isolated native compile unit(s)');
 if(c.dry)return;
 fs.mkdirSync(out);
 for(const j of jobs){
  fs.writeFileSync(j.rsp,j.response,{flag:'wx'});
  const fd=fs.openSync(j.log,'wx');let result;
  try {result=spawnSync(compiler,['@'+j.rsp],{cwd:b,stdio:['ignore',fd,fd],windowsHide:true,env:{...process.env,PATH:path.dirname(compiler)+';'+process.env.PATH}})}
  finally{fs.closeSync(fd);}
  if(result.error||result.status!==0)bad('Compile failed: '+j.unit+'; see '+j.log);
  if(!fs.existsSync(j.obj)||fs.statSync(j.obj).size===0)bad('Missing object '+j.obj);
  console.log(j.unit+' compiled: '+fs.statSync(j.obj).size+' bytes. Log '+j.log);
 }
}
try{run()}catch(e){console.error(e.message);process.exitCode=1}
