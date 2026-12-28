#!/usr/bin/env node
// Local source patches only. No game code, assets, binary hooks, downloads or build commands in this installer.
import fs from 'node:fs'; import path from 'node:path'; import {fileURLToPath} from 'node:url'; import {createHash,randomUUID} from 'node:crypto';
const self=path.dirname(fileURLToPath(import.meta.url));
const sources={
 'pickup.cpp':{digest:'84d2b149d26c0d5e556cddc62e9c5a21367f94fa874f5d743b35fd8a1b4a2ce2',ins:[[0,'#include "open-sly-clues/api.hpp"'],[505,'    if (n == 1 && OpenSlyWorldSyncBlockClue(plo)) return;']],end:'#include "open-sly-clues/native.inc"'},
 'update.cpp':{digest:'8b45a231e3fad66bae868e4b3514188710fd5e155e9df19cc5a9e2d499cfa577',ins:[[0,'#include "open-sly-clues/api.hpp"'],[836,'    OpenSlyWorldSyncTick(psw);']]}
};
const names=['clue_sync.hpp','channel.hpp','api.hpp','native.inc'];
const sum=x=>createHash('sha256').update(x).digest('hex');
function plain(f,dir=false){let s=fs.lstatSync(f);if(s.isSymbolicLink()||(dir?!s.isDirectory():!s.isFile()||s.nlink!==1))throw Error('Not a plain independent '+(dir?'directory: ':'file: ')+f);}
function build(t,d){
 let lines=t.split('\n');for(let [n,s] of [...d.ins].reverse())lines.splice(n,0,s);
 return lines.join('\n')+(d.end?'\n'+d.end+'\n':'');
}
function unbuild(t,d){if(d.end){let suffix='\n'+d.end+'\n';if(!t.endsWith(suffix))throw Error('Local suffix changed');t=t.slice(0,-suffix.length);}
 let lines=t.split('\n');let i=0;for(let [n,s] of d.ins){if(lines[n]!==s)throw Error('Local insertion changed, line '+n);lines.splice(n,1);++i;}return lines.join('\n');}
function update(f,b){const tmp=f+'.clues-'+randomUUID();try{fs.writeFileSync(tmp,b,{flag:'wx'});fs.renameSync(tmp,f);}finally{if(fs.existsSync(tmp))fs.unlinkSync(tmp);}}
function main(){
 let [mode,root]=process.argv.slice(2);if(!root||process.argv.length!==4||!['--check','--apply','--remove'].includes(mode))throw Error('Usage: node patch.mjs --check|--apply|--remove PRIVATE_SAFEHOUSE_SOURCE_ROOT');
 let game=path.join(fs.realpathSync(root),'Sly2-Release'),added=path.join(game,'open-sly-clues');plain(game,true);
 let installed=fs.existsSync(added);const files=Object.fromEntries(names.map(n=>[n,fs.readFileSync(path.join(self,n))]));
 if(installed){plain(added,true);let seen=fs.readdirSync(added);if(seen.length!==names.length||seen.some(n=>!names.includes(n)))throw Error('Unexpected adapter files: not touching');
 for(const n of names){let f=path.join(added,n);plain(f);if(!fs.readFileSync(f).equals(files[n]))throw Error('Changed adapter: '+n);}}
 let prior={},next={};
 for(const [name,d] of Object.entries(sources)){
  let f=path.join(game,name);plain(f);prior[f]=fs.readFileSync(f);
  let raw=prior[f].toString('utf8'),lf=raw.replace(/\r\n/g,'\n'),original=installed?unbuild(lf,d):lf;
  if(sum(original)!==d.digest||(installed&&build(original,d)!==lf))throw Error('Version mismatch or edited source: '+name);
  let s=installed?original:build(original,d);next[f]=raw.includes('\r\n')?s.replace(/\n/g,'\r\n'):s;
 }
 if(mode==='--check'||installed===(mode==='--apply')){console.log('Verified '+(installed?'installed adapter':'unmodified files')+' (41f2b459).');return;}
 let wrote=[],changed=[];
 try{
 if(!installed){fs.mkdirSync(added);for(const n of names){let f=path.join(added,n);fs.writeFileSync(f,files[n],{flag:'wx'});wrote.push(f);}}
 for(const [f,v] of Object.entries(next)){update(f,v);changed.push(f);}
 if(installed){for(const n of names)fs.unlinkSync(path.join(added,n));fs.rmdirSync(added);}
 }catch(e){for(const f of changed)update(f,prior[f]);if(!installed){for(const f of wrote)if(fs.existsSync(f))fs.unlinkSync(f);try{fs.rmdirSync(added);}catch{}}else{if(!fs.existsSync(added))fs.mkdirSync(added);for(const n of names)if(!fs.existsSync(path.join(added,n)))fs.writeFileSync(path.join(added,n),files[n],{flag:'wx'});}throw e;}
 console.log(installed?'Restored pinned sources.':'Installed source hooks; link the project net_transport.cpp once. No game installation touched.');
}
try{main();}catch(e){console.error(e.message);process.exitCode=1;}
