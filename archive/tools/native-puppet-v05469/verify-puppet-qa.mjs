#!/usr/bin/env node
// Offline evidence reader; NEVER launches game or promotes capability from candidate/renderer-only logs.
import fs from 'node:fs';
const paths=process.argv.slice(2);if(paths.length!==2){console.error('Usage: node verify-puppet-qa.mjs HOST.err GUEST.err');process.exit(2)}
const maxBytes=16*1024*1024;
const reports=paths.map((path,i)=>{
 if(fs.statSync(path).size>maxBytes)throw Error('Replay log too large');
 const log=fs.readFileSync(path,'utf8'),role=i?'guest':'host';
 const records=[];
 for(const row of log.split(/\r?\n/)){
  const m=row.match(/^\[Native puppet\] stage role=(host|guest) self=(\d+) slot=(\d+) generation=(\d+) epoch=(\d+) world=(\d+) serial=(\d+) oid=(\d+) native=(\S+) local=(\S+) sample=(\d+) tick=(\d+) root=\((-?[\d.]+),(-?[\d.]+),(-?[\d.]+)\) localRoot=\((-?[\d.]+),(-?[\d.]+),(-?[\d.]+)\) parts=(\d+) bones=(\d+) missing=(\d+) clip=(\d+) nativeClipSamples=(\d+) clipSignature=(\d+) action=(\d+) candidate=(\d+) solid=(\d+)$/);
  if(!m)continue;
  const n=k=>Number(m[k]);records.push({role:m[1],self:n(2),slot:n(3),generation:n(4),epoch:n(5),world:n(6),serial:n(7),oid:n(8),native:m[9],local:m[10],sample:BigInt(m[11]),tick:BigInt(m[12]),root:[n(13),n(14),n(15)],own:[n(16),n(17),n(18)],parts:n(19),bones:n(20),missing:n(21),clip:n(22),clipSamples:n(23),signature:m[24],action:n(25),candidate:n(26),solid:n(27)});
 }
 const valid=records.every(v=>v.role===role&&v.self!==v.slot&&v.self<8&&v.slot<8&&v.epoch>0&&v.generation>0&&v.world>0&&v.serial>0&&v.oid>=0xf0000&&v.oid<=0xfffff&&v.native!==v.local&&v.sample>0n&&v.tick>0n&&v.parts>0&&v.bones>0&&v.solid===0&&[...v.root,...v.own].every(Number.isFinite));
 const uniqueOwner=new Map();let idOk=true;
 for(const v of records){const key=`${v.serial}/${v.oid}`;if(uniqueOwner.has(key)&&uniqueOwner.get(key)!==v.slot)idOk=false;else uniqueOwner.set(key,v.slot)}
 const signatures=new Set(records.filter(v=>v.clip&&v.clipSamples>0).map(v=>v.signature));
 const moving=records.some((v,i)=>i>0&&v.slot===records[i-1].slot&&v.sample>records[i-1].sample&&Math.hypot(...v.root.map((x,j)=>x-records[i-1].root[j]))>15);
 const teardown=log.includes('[Native puppet] teardown serial=')&&log.includes('entries=0');
 const renderer=/\[Avatar renderer\] accepted groups=\d+ skinned=[1-9]\d*/.test(log);
 const candidate=records.some(v=>v.candidate===1);
 return {role,records,valid,idOk,signatureCount:signatures.size,moving,teardown,renderer,candidate};
});
// Compare peer root vs OTHER process's local source, only same session epoch/world and adjacent accepted tick.
let matched=0,distinct=0;for(const h of reports[0].records)for(const g of reports[1].records){
 if(h.slot!==g.self||g.slot!==h.self||h.epoch!==g.epoch||h.world!==g.world||h.tick-g.tick>4n||g.tick-h.tick>4n)continue;
 if(Math.hypot(...h.root.map((v,k)=>v-g.own[k]))<=35&&Math.hypot(...g.root.map((v,k)=>v-h.own[k]))<=35)matched++;
 if(Math.hypot(h.root[0]-h.own[0],h.root[1]-h.own[1])>=60&&Math.hypot(g.root[0]-g.own[0],g.root[1]-g.own[1])>=60)distinct++;
}
const visual=reports.every(r=>r.records.length>=3&&r.valid&&r.idOk&&r.signatureCount>=2&&r.moving&&r.teardown&&r.renderer)&&matched>=2&&distinct>=2;
console.log(JSON.stringify({visual,matchedPairs:matched,distinctPairs:distinct,roles:reports.map(({records,...v})=>({...v,records:records.length})),solidContactVerified:false,contactReason:'No actual engine-owned opposing solid-contact instrumentation or own-sweep exclusion verified in this source-only stage.'},null,2));
if(!visual)process.exitCode=1;
