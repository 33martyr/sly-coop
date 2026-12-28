#!/usr/bin/env node
// Original source overlay on a separately version-pinned SafeHouse checkout. Never changes the game install.
import fs from 'node:fs'; import path from 'node:path'; import {fileURLToPath} from 'node:url'; import {createHash,randomUUID} from 'node:crypto';
const self=path.dirname(fileURLToPath(import.meta.url));
const dirName='open-sly-shared-world';
const sources={
 'pickup.cpp':{digest:'84d2b149d26c0d5e556cddc62e9c5a21367f94fa874f5d743b35fd8a1b4a2ce2',ins:[[0,'#include "open-sly-shared-world/native_api.hpp"'],[505,'    if (n == 1 && OpenSlySharedWorldClueBlock(plo)) return;']],end:'#include "open-sly-shared-world/native.inc"'},
 'pocket.cpp':{digest:'4df78b663159754179692d42a1c41ae1422f96559b5c473b6e24a12007f0923c',ins:[],end:'#include "open-sly-shared-world/pocket_native.inc"'}
};
const names=['registry.hpp','wire.hpp','bus_adapter.hpp','native_api.hpp','native.inc','pocket_native.inc'];
const sum=x=>createHash('sha256').update(x).digest('hex');
function plain(f,dir=false){const s=fs.lstatSync(f);if(s.isSymbolicLink()||(dir?!s.isDirectory():!s.isFile()||s.nlink!==1))throw Error('Not independent plain file/directory: '+f);}
function build(t,d){let lines=t.split('\n');for(let [n,s] of [...d.ins].reverse())lines.splice(n,0,s);return lines.join('\n')+'\n'+d.end+'\n';}
function unbuild(t,d){const suffix='\n'+d.end+'\n';if(!t.endsWith(suffix))throw Error('Missing local suffix');let lines=t.slice(0,-suffix.length).split('\n');for(const [n,s] of d.ins){if(lines[n]!==s)throw Error('Missing local insertion');lines.splice(n,1);}return lines.join('\n');}
function atomic(f,b){const tmp=f+'.sharedworld-'+randomUUID();try{fs.writeFileSync(tmp,b,{flag:'wx'});fs.renameSync(tmp,f);}finally{if(fs.existsSync(tmp))fs.unlinkSync(tmp);}}
function main(){
 let [mode,root]=process.argv.slice(2);if(!root||process.argv.length!==4||!['--check','--apply','--remove'].includes(mode))throw Error('Usage: node patch.mjs --check|--apply|--remove PRIVATE_SAFEHOUSE_SOURCE_ROOT');
 let game=path.join(fs.realpathSync(root),'Sly2-Release'),added=path.join(game,dirName);plain(game,true);
 if(fs.existsSync(path.join(game,'open-sly-clues')))throw Error('Unified shared-world adapter supersedes old independent clue patch; do not install both.');
 const installed=fs.existsSync(added),files=Object.fromEntries(names.map(n=>[n,fs.readFileSync(path.join(self,n))]));
 if(installed){plain(added,true);const seen=fs.readdirSync(added);if(seen.length!==names.length||seen.some(n=>!names.includes(n)))throw Error('Unknown adapter entries');
 for(const n of names){const f=path.join(added,n);plain(f);if(!fs.readFileSync(f).equals(files[n]))throw Error('Changed adapter: '+n);}}
 let prior={},next={};
 for(const [name,d] of Object.entries(sources)){
  let f=path.join(game,name);plain(f);prior[f]=fs.readFileSync(f);
  let raw=prior[f].toString('utf8'),lf=raw.replace(/\r\n/g,'\n'),original=installed?unbuild(lf,d):lf;
  if(sum(original)!==d.digest||(installed&&build(original,d)!==lf))throw Error('Expected pristine v0.5.469 revision 41f2b459 (or this exact installed adapter): '+name);
  let s=installed?original:build(original,d);next[f]=raw.includes('\r\n')?s.replace(/\n/g,'\r\n'):s;
 }
 if(mode==='--check'||installed===(mode==='--apply')){console.log('Verified '+(installed?'installed adapter':'pinned originals')+'.');return;}
 const wrote=[],changed=[];
 try{
 if(!installed){fs.mkdirSync(added);for(const n of names){const f=path.join(added,n);fs.writeFileSync(f,files[n],{flag:'wx'});wrote.push(f);}}
 for(const [f,v] of Object.entries(next)){atomic(f,v);changed.push(f);}
 if(installed){for(const n of names)fs.unlinkSync(path.join(added,n));fs.rmdirSync(added);}
 }catch(e){for(const f of changed)atomic(f,prior[f]);if(!installed){for(const f of wrote)if(fs.existsSync(f))fs.unlinkSync(f);try{fs.rmdirSync(added);}catch{}}else{if(!fs.existsSync(added))fs.mkdirSync(added);for(const n of names)if(!fs.existsSync(path.join(added,n)))fs.writeFileSync(path.join(added,n),files[n],{flag:'wx'});}throw e;}
 console.log(installed?'Restored original pinned sources.':'Installed shared-world source hooks; explicit unified SessionBus binding required.');
}
try{main();}catch(e){console.error(e.message);process.exitCode=1;}
