#!/usr/bin/env node
// Apply/remove only our original opt-in adapter on a private version-pinned checkout.
import fs from 'node:fs'; import path from 'node:path'; import {fileURLToPath} from 'node:url'; import {createHash,randomUUID} from 'node:crypto';
const self=path.dirname(fileURLToPath(import.meta.url));
const sha='6a063625051df8c0e098d2a15fbb0f4c46e1e8301b6ada6e43475995d5e9017f';
const suffix='\n#include "open-sly-objects/native.inc"\n';
const names=['object_state.hpp','object_channel.hpp','api.hpp','native.inc'];
const sum=x=>createHash('sha256').update(x).digest('hex');
function plain(f,dir=false){const s=fs.lstatSync(f);if(s.isSymbolicLink()||(dir?!s.isDirectory():!s.isFile()||s.nlink!==1))throw Error('Not an independent file/directory: '+f);}
function atomic(f,b){const tmp=f+'.objects-'+randomUUID();try{fs.writeFileSync(tmp,b,{flag:'wx'});fs.renameSync(tmp,f);}finally{if(fs.existsSync(tmp))fs.unlinkSync(tmp);}}
function main(){
 let [mode,root]=process.argv.slice(2);if(!root||process.argv.length!==4||!['--check','--apply','--remove'].includes(mode))throw Error('Usage: node patch.mjs --check|--apply|--remove PRIVATE_SAFEHOUSE_SOURCE_ROOT');
 let game=path.join(fs.realpathSync(root),'Sly2-Release'),f=path.join(game,'laser.cpp'),dir=path.join(game,'open-sly-objects');plain(game,true);plain(f);
 const installed=fs.existsSync(dir),files=Object.fromEntries(names.map(n=>[n,fs.readFileSync(path.join(self,n))]));
 if(installed){plain(dir,true);const seen=fs.readdirSync(dir);if(seen.length!==names.length||seen.some(n=>!names.includes(n)))throw Error('Unknown adapter files');
 for(const n of names){const from=path.join(dir,n);plain(from);if(!fs.readFileSync(from).equals(files[n]))throw Error('Changed adapter: '+n);}}
 let prior=fs.readFileSync(f),raw=prior.toString('utf8'),lf=raw.replace(/\r\n/g,'\n');
 if(installed&&!lf.endsWith(suffix))throw Error('Installed source suffix missing or changed');
 let original=installed?lf.slice(0,-suffix.length):lf;if(sum(original)!==sha)throw Error('Expected pristine v0.5.469 laser.cpp (41f2b459) after removing adapter insertion');
 if(mode==='--check'||installed===(mode==='--apply')){console.log('Verified '+(installed?'installed adapter':'pinned original')+'.');return;}
 let next=installed?original:original+suffix;
 if(raw.includes('\r\n'))next=next.replace(/\n/g,'\r\n');
 const wrote=[];let changed=false;
 try{
 if(!installed){fs.mkdirSync(dir);for(const n of names){const to=path.join(dir,n);fs.writeFileSync(to,files[n],{flag:'wx'});wrote.push(to);}}
 atomic(f,next);changed=true;
 if(installed){for(const n of names)fs.unlinkSync(path.join(dir,n));fs.rmdirSync(dir);}
 }catch(e){if(changed)atomic(f,prior);if(!installed){for(const to of wrote)if(fs.existsSync(to))fs.unlinkSync(to);try{fs.rmdirSync(dir);}catch{}}else{if(!fs.existsSync(dir))fs.mkdirSync(dir);for(const n of names)if(!fs.existsSync(path.join(dir,n)))fs.writeFileSync(path.join(dir,n),files[n],{flag:'wx'});}throw e;}
 console.log(installed?'Restored original pinned file.':'Installed object adapter; integrate explicit tick/reset calls; no executable changed.');
}
try{main();}catch(e){console.error(e.message);process.exitCode=1;}
