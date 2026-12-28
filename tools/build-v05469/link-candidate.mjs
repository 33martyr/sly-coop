#!/usr/bin/env node
// Original local incremental link helper for the CMake/Ninja Windows runtime.
// Uses only existing object files; never writes baseline build, installs or runs a game.
import fs from 'node:fs';
import path from 'node:path';
import {spawnSync} from 'node:child_process';
const usage='node link-candidate.mjs --build C:\\build\\b --output C:\\candidate\\Sly2-Release.exe [--replace game.cpp=path-to-object] [--extra path-to-object] [--dry-run]';
const bad=m=>{throw new Error(m)};
function words(s) { // the limited Ninja path grammar used by CMake's explicit input edges
  const result=[]; let w='';
  for(let i=0;i<s.length;i++){
    const c=s[i];
    if(c==='$'){const q=s[++i];if(!['$',':',' '].includes(q))bad('Unsupported Ninja escape');w+=q}
    else if(/\s/.test(c)){ if(w){result.push(w);w=''} }
    else w+=c;
  }
  if(w)result.push(w);return result;
}
function inside(parent,child) {
  const relative=path.relative(parent,child);
  return relative===''||(!path.isAbsolute(relative)&&relative!=='..'&&!relative.startsWith('..'+path.sep));
}
function existing(p) {
  const r=fs.realpathSync(path.resolve(p));
  if(!fs.statSync(r).isFile())bad('Expected a file: '+p);return r;
}
function quote(p){ if(/["\r\n]/.test(p))bad('Unsafe response argument');return '"'+p.replaceAll('\\','/')+'"' }
function run(){
  const cfg={replace:new Map(),extra:[],dry:false};
  for(let i=2;i<process.argv.length;i++){
    const key=process.argv[i];
    if(key==='--dry-run'){cfg.dry=true;continue;}
    const v=process.argv[++i];if(!v)bad(usage);
    if(key==='--build'||key==='--output'){const k=key.slice(2);if(cfg[k])bad('Duplicate '+key);cfg[k]=v;}
    else if(key==='--replace'){
      const at=v.indexOf('='),name=v.slice(0,at);
      if(at<=0||!/^[-a-zA-Z0-9_]+\.cpp$/.test(name)||cfg.replace.has(name))bad('Bad/duplicate replacement file name');
      cfg.replace.set(name,existing(v.slice(at+1)));
    }else if(key==='--extra')cfg.extra.push(existing(v));
    else bad(usage);
  }
  if(process.platform!=='win32'||!cfg.build||!cfg.output)bad(usage);
  const b=fs.realpathSync(path.resolve(cfg.build)), requested=path.resolve(cfg.output), parent=fs.realpathSync(path.dirname(requested)),out=path.join(parent,path.basename(requested));
  if(!/^Sly2-Release\.exe$/i.test(path.basename(out)))bad('Candidate output must be named Sly2-Release.exe, in its own directory.');
  const rsp=out+'.rsp',log=out+'.link.log',implib=out+'.import.a';
  if(inside(b,out)||inside(path.dirname(b),out))bad('Candidate path must be outside baseline workspace.');
  for(const p of [out,rsp,log,implib])if(fs.existsSync(p))bad('Refusing to overwrite: '+p);
  const lines=fs.readFileSync(path.join(b,'build.ninja'),'utf8').replace(/\r/g,'').split('\n');
  const edgeIndexes=lines.flatMap((l,i)=>l.startsWith('build runtime/Sly2-Release.exe: CXX_EXECUTABLE_LINKER__Sly2-Release_Release ')?[i]:[]);
  if(edgeIndexes.length!==1)bad('Expected one Release Sly2 runtime link edge');
  const at=edgeIndexes[0],edge=words(lines[at]),sep=edge.indexOf('|');
  if(sep<3)bad('Malformed runtime edge');
  const inputs=edge.slice(3,sep);
  if(inputs.length<100)bad('Incomplete runtime inputs');
  const props=new Map();
  for(let i=at+1;i<lines.length&&lines[i].startsWith(' ');i++){
    const m=/^  ([A-Z_]+) = (.*)$/.exec(lines[i]);if(m)props.set(m[1],m[2]);
  }
  for(const k of ['FLAGS','LINK_PATH','LINK_LIBRARIES'])if(!props.has(k))bad('Incomplete link edge: '+k);
  // Constrain to the known rule shape; if CMake's generated semantics change, fail closed.
  const rules=fs.readFileSync(path.join(b,'CMakeFiles','rules.ninja'),'utf8').replace(/\r/g,'');
  const rule=rules.match(/rule CXX_EXECUTABLE_LINKER__Sly2-Release_Release\n([\s\S]*?)\n\n/);
  if(!rule||!rule[1].includes('rspfile_content = $in $LINK_PATH $LINK_LIBRARIES')||
     !rule[1].includes('-Wl,--major-image-version,0,--minor-image-version,0'))bad('Unexpected CMake linker rule');
  const cache=fs.readFileSync(path.join(b,'CMakeCache.txt'),'utf8');
  const m=/^CMAKE_CXX_COMPILER:[^=]+=(.+)$/m.exec(cache);
  if(!m)bad('Compiler missing in baseline cache');
  const cc=existing(m[1].trim());
  if(!/x86_64-w64-mingw32-clang\+\+\.exe$/i.test(cc))bad('Wrong baseline compiler');
  const remaining=new Map(cfg.replace);
  const objects=inputs.map(item=>{
    if(!item.startsWith('runtime/CMakeFiles/Sly2-Release.dir/')||!/(\.obj|\.res)$/.test(item))bad('Unexpected link input: '+item);
    const original=existing(path.join(b,item)), base=path.basename(item).replace(/\.obj$/,'');
    if(remaining.has(base)&&item==='runtime/CMakeFiles/Sly2-Release.dir/'+base+'.obj'){
      const candidate=remaining.get(base);remaining.delete(base);
      if(inside(b,candidate))bad('Replacements must be outside baseline build');
      return quote(candidate);
    }
    return quote(original);
  });
  if(remaining.size)bad('Replacement not found: '+[...remaining.keys()].join(','));
  for(const p of cfg.extra){if(inside(b,p))bad('Extra objects must be outside baseline build');objects.push(quote(p));}
  const linkFlags=props.get('LINK_FLAGS')||'';
  if(linkFlags.trim())bad('Nonstandard link flags: verify baseline rule before extending this helper');
  const flags=props.get('FLAGS').trim().split(/\s+/);
  if(flags.join(' ')!=='-O1 -DNDEBUG')bad('Unexpected compiler flags (this helper targets the documented native build)');
  for(const k of ['LINK_PATH','LINK_LIBRARIES']) if(/[\r\n$]/.test(props.get(k)))bad('Unsupported variable in link metadata');
  const response=objects.join('\n')+'\n'+props.get('LINK_PATH')+'\n'+props.get('LINK_LIBRARIES')+'\n';
  const args=[...flags,'@'+rsp,'-o',out,'-Wl,--out-implib,'+implib,'-Wl,--major-image-version,0,--minor-image-version,0'];
  console.log((cfg.dry?'DRY RUN: ':'')+objects.length+' objects/resources; '+cfg.replace.size+' replacements; '+cfg.extra.length+' extra.');
  console.log('Candidate: '+out);
  if(cfg.dry)return;
  fs.writeFileSync(rsp,response,{flag:'wx'});
  const fd=fs.openSync(log,'wx');
  let result;
  try {result=spawnSync(cc,args,{cwd:b,env:{...process.env,PATH:path.dirname(cc)+';'+process.env.PATH},stdio:['ignore',fd,fd],windowsHide:true})}
  finally{fs.closeSync(fd);}
  if(result.error||result.status!==0)bad('Candidate link failed: '+(result.error||'exit '+result.status)+'; inspect '+log);
  if(!fs.existsSync(out)||fs.statSync(out).size===0)bad('Candidate executable missing');
  console.log('Linked candidate; no baseline file changed. Log: '+log);
}
try {run()} catch(e){console.error(e.message);process.exitCode=1}
