#!/usr/bin/env node
// Compare local co-op coordinate logs by authenticated native source identity, not nearest paths.
// Reads only the two explicitly supplied files, emits aggregate results; does not launch a game.
import fs from 'node:fs';
const xyz=s=>s.split(',').map(Number),engine=p=>[p[0]*.1,-p[2]*.1,p[1]*.1],distance=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);
const key=(r,slot,w,c,g,s)=>[r,slot,w,c,g,s].join(':');
function parse(role,path){
 const text=fs.readFileSync(path,'utf8'),source=[],views=[],audits=[],accepted=[],corrections=[],latest=new Map();
 for(const line of text.split(/\r?\n/)){
   let m=/\[Native roots\] source role=(\w+) slot=(\d+) world=(\d+) context=(\d+) gen=(\d+) sample=(\d+) pose=\(([^)]+)\)/.exec(line);
   if(m){source.push({role:m[1],slot:+m[2],world:+m[3],ctx:+m[4],gen:+m[5],sample:+m[6],pose:xyz(m[7])});continue;}
   m=/\[Native roots\] view role=(\w+) self=(\d+) peer=(\d+) world=(\d+) context=(\d+) gen=(\d+) sample=(\d+) pose=\(([^)]+)\)/.exec(line);
   if(m){const v={role:m[1],self:+m[2],peer:+m[3],world:+m[4],ctx:+m[5],gen:+m[6],sample:+m[7],pose:xyz(m[8])};views.push(v);latest.set(v.peer,v);continue;}
   m=/\[Avatar position audit\] role=(\w+) self=(\d+) peer=(\d+) world=(\d+) local=\(([^)]+)\) target=\(([^)]+)\) delta=\(([^)]+)\) planar=([0-9.]+) groups=(\d+) matrices=(\d+) bones=(\d+) maxError=([0-9.e+-]+) mismatch=(\d+) action=(\d+)/i.exec(line);
   if(m){audits.push({role:m[1],self:+m[2],peer:+m[3],local:xyz(m[5]),target:xyz(m[6]),planar:+m[8],groups:+m[9],bones:+m[11],maxError:+m[12],mismatch:+m[13],view:latest.get(+m[3])||null});continue;}
   m=/\[Native roots\] accept .* accepted=(\d+)/.exec(line);if(m){accepted.push(+m[1]);continue;}
   m=/\[Native roots\] canonical correction peer=(\d+) sample=(\d+) errorBefore=([0-9.]+) errorAfter=([0-9.]+) no-snap/.exec(line);if(m)corrections.push({before:+m[3],after:+m[4]});
 }
 return {role,source,views,audits,accepted,corrections,alreadyDistinct:text.includes('already-distinct nativeFoot'),spawnVerified:text.includes('guest spawn verified'),exit:text.match(/Game process closed status=(.+)/)?.[1]||null};
}
const [h,g]=['host','guest'].map((role,i)=>parse(role,process.argv[2+i]));
const sources=new Map();for(const r of [h,g])for(const x of r.source)sources.set(key(x.role,x.slot,x.world,x.ctx,x.gen,x.sample),x);
function strict(r){
 let matched=0,unknown=0,mismatch=0,own=0,auditGood=0,auditMismatch=0;
 for(const v of r.views){if(v.self===v.peer){own++;continue;}const src=sources.get(key(r.role==='host'?'guest':'host',v.peer,v.world,v.ctx,v.gen,v.sample));if(!src)unknown++;else if(src.pose.some((x,i)=>x!==v.pose[i]))mismatch++;else matched++;}
 for(const a of r.audits)if(a.view&&a.self!==a.peer&&a.groups&&a.bones&&a.mismatch===0&&a.maxError<=.04&&distance(a.target,engine(a.view.pose))<=.19)auditGood++;else auditMismatch++;
 return {matched,unknown,mismatch,own,auditGood,auditMismatch,initialSeparation:r.audits[0]?.planar??null,lowestObservedSeparation:r.audits.length?Math.min(...r.audits.map(x=>x.planar)):null,
   nativeSamples:r.source.length,nativeTravel:r.source.length?Math.max(...r.source.map(x=>distance(engine(x.pose),engine(r.source[0].pose)))):0,exit:r.exit};
}
const result={host:strict(h),guest:strict(g),lateStartWithoutRelocation:g.alreadyDistinct,guestPlacement:g.spawnVerified,accepted:h.accepted.filter(x=>x===1).length,rejected:h.accepted.filter(x=>x===0).length,
  canonicalCorrections:h.corrections.length,canonicalCorrectionsSafe:h.corrections.every(x=>x.before>15&&x.before<=500&&x.after<=x.before+.2&&x.before-x.after<=12.2)};
console.log(JSON.stringify(result,null,2));
