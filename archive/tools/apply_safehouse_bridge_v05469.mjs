#!/usr/bin/env node
// Original, opt-in adapter installer. Operates on a separate local source checkout only.
// Requires Node.js 18+; offline, no network/child processes/build/installation.
import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {createHash, randomUUID} from 'node:crypto';
const usage='Usage: node tools/apply_safehouse_bridge_v05469.mjs [--check|--apply|--remove] PATH_TO_SAFEHOUSE_0.5.469';
const mode=process.argv[2], target=process.argv[3];
if(!['--check','--apply','--remove'].includes(mode) || !target || process.argv.length!==4) {
  console.error(usage);process.exit(2);
}
const srcRoot=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'..');
const sha=x=>createHash('sha256').update(x).digest('hex');
const adapter=fs.readFileSync(path.join(srcRoot,'tools','safehouse_presence_adapter.inc'),'utf8').replace(/\r\n/g,'\n');
const cmake=" # Open Sly presence: separately pinned v0.5.469, Windows desktop only. Opt-in at runtime.\nif(NOT WIN32)\n  message(FATAL_ERROR \"This presence adapter is validated for Windows only; remove it before building other targets.\")\nendif()\ntarget_sources(Sly2-Release PRIVATE\n  \"${CMAKE_CURRENT_SOURCE_DIR}/open-sly-presence/src/game_bridge.cpp\"\n  \"${CMAKE_CURRENT_SOURCE_DIR}/open-sly-presence/src/net_transport.cpp\")\ntarget_include_directories(Sly2-Release PRIVATE \"${CMAKE_CURRENT_SOURCE_DIR}/open-sly-presence/include\")\nif(WIN32)\n  target_link_libraries(Sly2-Release PRIVATE ws2_32)\nendif()\n";
const originals={
  'game.cpp':'21085aafe1d76d34149c7a7035a98960c34116e8d5727ad40a8f38d3b00c4245',
  'CMakeLists.txt':'dcdf7a3df77a6f9f5c15133b44d67d6f111d27ded1133603080eced0515f91ea',
};
// Insert at verified, tag-pinned source line boundaries, not in a binary. No existing game source embedded.
const after=new Map([[130,'#include "open-sly-presence/adapter.inc"'],[575,'    open_sly_presence::Session openPresence;'],
 [1698,'        openPresence.step(psw.get());'],[2192,'                if (!fEyes && !fVr) openPresence.draw(cam, g_gl.renderWidth, g_gl.renderHeight);']]);
const start='\n# >>> open-sly-presence (local opt-in)\n', end='# <<< open-sly-presence\n';
function edit(name,s,remove) {
  if(name==='CMakeLists.txt') {
    const addition=start+cmake+end;
    if(remove){if(!s.endsWith(addition)) throw Error('CMake adapter block missing/changed');return s.slice(0,-addition.length);}
    return s+addition;
  }
  if(remove) {
    for(const text of after.values()) {
      const row='\n'+text+'\n';
      if(s.split(row).length!==2) throw Error('Pinned source insertion missing/ambiguous: '+text.trim());
      s=s.replace(row,'\n');
    }
    return s;
  }
  const lines=s.split('\n');for(const [line,text] of [...after].reverse()) lines.splice(line,0,text);return lines.join('\n');
}
function plainDir(f){const s=fs.lstatSync(f);if(!s.isDirectory()||s.isSymbolicLink())throw Error('Not a plain directory: '+f);}
function plainFile(f){const s=fs.lstatSync(f);if(!s.isFile()||s.isSymbolicLink()||s.nlink!==1)throw Error('Not an ordinary independent file: '+f);}
function atomic(f,b){
  const tmp=f+'.opensly-'+randomUUID()+'.tmp';
  try {fs.writeFileSync(tmp,b,{flag:'wx',mode:fs.statSync(f).mode});fs.renameSync(tmp,f);}
  finally{if(fs.existsSync(tmp))fs.unlinkSync(tmp);}
}
function main() {
  const parent=fs.realpathSync(path.resolve(target)), game=path.join(parent,'Sly2-Release');plainDir(game);
  const added=path.join(game,'open-sly-presence');
  const files=new Map([['adapter.inc',Buffer.from(adapter,'utf8')]]);
  for(const name of ['include/game_bridge.hpp','include/coop_state.hpp','include/net_transport.hpp','src/game_bridge.cpp','src/net_transport.cpp']){
    const source=path.join(srcRoot,name);plainFile(source);files.set(name,fs.readFileSync(source));
  }
  const installed=fs.existsSync(added);
  if(installed) {
    for(const d of [added,path.join(added,'include'),path.join(added,'src')]) plainDir(d);
    const listed=[];
    for(const d of fs.readdirSync(added)) {
      if(d==='src'||d==='include'){for(const name of fs.readdirSync(path.join(added,d)))listed.push(d+'/'+name);}
      else listed.push(d);
    }
    if(listed.length!==files.size||listed.some(k=>!files.has(k)))throw Error('Adapter folder has unknown entries; leaving it untouched.');
    for(const [name,b] of files){const f=path.join(added,name);plainFile(f);if(!b.equals(fs.readFileSync(f)))throw Error('Adapter file differs from this release: '+name);}
  }
  const saved=new Map(), ready=new Map();
  for(const [name,sum] of Object.entries(originals)) {
    const f=path.join(game,name);plainFile(f);const buf=fs.readFileSync(f);saved.set(f,buf);
    const raw=buf.toString('utf8'), crlf=raw.includes('\r\n'), current=raw.replace(/\r\n/g,'\n');
    const original=installed?edit(name,current,true):current;
    if(sha(original)!==sum || (installed && edit(name,original,false)!==current))
      throw Error('Expected unmodified SafeHouse v0.5.469 source (41f2b45): '+name);
    const next=installed?original:edit(name,original,false);
    ready.set(f,Buffer.from(crlf?next.replace(/\n/g,'\r\n'):next,'utf8'));
  }
  if(mode==='--check'){console.log(installed?'OK: original pinned sources + this adapter verified.':'OK: unmodified SafeHouse v0.5.469 sources match; no files changed.');return;}
  if((mode==='--apply' && installed)||(mode==='--remove' && !installed)){console.log(installed?'Already applied.':'Already absent.');return;}
  const written=[], changed=[];
  try {
    if(!installed) {
      fs.mkdirSync(added);fs.mkdirSync(path.join(added,'include'));fs.mkdirSync(path.join(added,'src'));
      for(const [name,b] of files){const f=path.join(added,name);fs.writeFileSync(f,b,{flag:'wx'});written.push(f);}
    }
    for(const [f,b] of ready){atomic(f,b);changed.push(f);}
    if(installed){for(const name of files.keys())fs.unlinkSync(path.join(added,name));
      for(const d of ['include','src',''])fs.rmdirSync(path.join(added,d));}
  } catch(e) {
    for (const f of changed) atomic(f,saved.get(f));
    if(!installed) {
      for(const f of written) if(fs.existsSync(f)) fs.unlinkSync(f);
      for(const d of ['include','src','']){try{fs.rmdirSync(path.join(added,d));}catch{}}
    } else {
      for(const d of ['','include','src']) if(!fs.existsSync(path.join(added,d))) fs.mkdirSync(path.join(added,d));
      for(const [name,b] of files) {const f=path.join(added,name);if(!fs.existsSync(f)) fs.writeFileSync(f,b,{flag:'wx'});}
    }
    throw e;
  }
  console.log(installed?'Removed. Pinned upstream source restored.':'Applied to local source. Rebuild Sly2-Release. No game executable or assets supplied.');
}
try{main();}catch(e){console.error('Adapter: '+e.message);process.exitCode=1;}
