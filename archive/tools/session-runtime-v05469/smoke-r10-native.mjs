#!/usr/bin/env node
// R10 single SessionBus native-root regression through the complete-state Paris profile.
// Explicit diagnostic scripts exercise native input; normal frame clock/window renderer are retained.
// No original saves/files or other processes are touched. No video, audio or raw inputs recorded.
import fs from 'node:fs';
import path from 'node:path';
import net from 'node:net';
import {spawn,execFileSync} from 'node:child_process';
import {randomBytes,createHash} from 'node:crypto';
const sleep=t=>new Promise(r=>setTimeout(r,t));
const sha=p=>createHash('sha256').update(fs.readFileSync(p)).digest('hex');
const inside=(p,c)=>{const a=path.relative(p,c);return a===''||(!path.isAbsolute(a)&&a!=='..'&&!a.startsWith('..'+path.sep));};
function running(){const rows=execFileSync('tasklist.exe',['/FI','IMAGENAME eq Sly2-Release.exe','/FO','CSV','/NH'],{encoding:'utf8',windowsHide:true});return [...rows.matchAll(/"Sly2-Release\.exe","(\d+)"/gi)].map(m=>Number(m[1]));}
function checkIdle(owned=[]){if(running().some(p=>!owned.includes(p)))throw Error('Existing Sly2 process; not starting another test.');}
async function port(){for(let i=0;i<8;i++){const s=net.createServer();await new Promise((ok,no)=>{s.once('error',no);s.listen(0,'127.0.0.1',ok)});const p=s.address().port;await new Promise(ok=>s.close(ok));if(p!==42642&&p!==42643)return p;}throw Error('Could not reserve isolated Bus port');}
const xyz=s=>s.split(',').map(Number);
const worldPos=w=>[w[0]*.1,-w[2]*.1,w[1]*.1];
const dist=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);
const key=(r,slot,world,ctx,gen,sample)=>[r,slot,world,ctx,gen,sample].join(':');
function parse(role,err,out){
 const source=[],views=[],audits=[],accepted=[],corrections=[],latest=new Map();
 for(const line of err.split(/\r?\n/)){
   let m=/\[Native roots\] source role=(\w+) slot=(\d+) world=(\d+) context=(\d+) gen=(\d+) sample=(\d+) pose=\(([^)]+)\)/.exec(line);
   if(m){source.push({role:m[1],slot:+m[2],world:+m[3],ctx:+m[4],gen:+m[5],sample:+m[6],pose:xyz(m[7])});continue;}
   m=/\[Native roots\] accept peer=(\d+) world=(\d+) context=(\d+) gen=(\d+) sample=(\d+) hostTick=(\d+) pose=\(([^)]+)\) accepted=(\d+)/.exec(line);
   if(m){accepted.push({peer:+m[1],world:+m[2],ctx:+m[3],gen:+m[4],sample:+m[5],tick:+m[6],pose:xyz(m[7]),ok:+m[8]===1});continue;}
   m=/\[Native roots\] view role=(\w+) self=(\d+) peer=(\d+) world=(\d+) context=(\d+) gen=(\d+) sample=(\d+) pose=\(([^)]+)\)/.exec(line);
   if(m){const v={role:m[1],self:+m[2],peer:+m[3],world:+m[4],ctx:+m[5],gen:+m[6],sample:+m[7],pose:xyz(m[8])};views.push(v);latest.set(v.peer,v);continue;}
   m=/\[Avatar position audit\] role=(\w+) self=(\d+) peer=(\d+) world=(\d+) local=\(([^)]+)\) target=\(([^)]+)\) delta=\(([^)]+)\) planar=([0-9.]+) groups=(\d+) matrices=(\d+) bones=(\d+) maxError=([0-9.e+-]+) mismatch=(\d+) action=(\d+)/i.exec(line);
   if(m){const a={role:m[1],self:+m[2],peer:+m[3],world:+m[4],local:xyz(m[5]),target:xyz(m[6]),planar:+m[8],groups:+m[9],matrices:+m[10],bones:+m[11],maxError:+m[12],mismatch:+m[13],action:+m[14],view:latest.get(+m[3])||null};audits.push(a);continue;}
   m=/\[Native roots\] canonical correction peer=(\d+) sample=(\d+) errorBefore=([0-9.]+) errorAfter=([0-9.]+) no-snap/.exec(line);
   if(m)corrections.push({peer:+m[1],sample:+m[2],before:+m[3],after:+m[4]});
 }
 const draws=[...err.matchAll(/\[Avatar renderer\] accepted groups=(\d+) skinned=(\d+)/g)].map(m=>[+m[1],+m[2]]);
 const nativeLocal=[...out.matchAll(/^tick f (\d+) t ([0-9.]+) po (-?\d+) pos (-?\d+) (-?\d+) (-?\d+)$/gm)].map(x=>({frame:+x[1],t:+x[2],id:+x[3],pos:[+x[4],+x[5],+x[6]]}));
 const a=source.length?worldPos(source[0].pose):null;
 const travel=a?Math.max(...source.map(s=>dist(a,worldPos(s.pose)))):0;
 return {role,source,views,audits,accepted,corrections,draws,nativeLocal,travel,opengl:/^OpenGL:/m.test(out),frames:Number(out.match(/^(\d+) frames:/m)?.[1]||0),
   aligned:err.includes('guest spawn verified')||err.includes('already-distinct nativeFoot'),contextChanges:new Set(source.map(x=>x.ctx)).size};
}
async function main(){
 const [exeIn,binIn,dataIn,outIn,variant='visible']=process.argv.slice(2);
 if(process.env.S2COOP_R10_QA_AUTHORIZED!=='1')throw Error('Native QA requires explicit coordinator authorization.');
 if(process.platform!=='win32'||!['visible','hidden'].includes(variant)||!outIn)throw Error('Usage: smoke-r10-native.mjs CANDIDATE SAFEHOUSE_BIN GAME_DATA NEW_LOGDIR [visible|hidden]');
 const exe=fs.realpathSync(exeIn),bin=fs.realpathSync(binIn),data=fs.realpathSync(dataIn),out=path.resolve(outIn);
 if(inside(path.dirname(bin),out)||inside(data,out)||!inside(path.dirname(exe),out)||fs.existsSync(out))throw Error('Use fresh log/profile directory inside isolated candidate only.');
 if(!fs.existsSync(path.join(data,'Worlds'))||sha(exe)===sha(path.join(bin,'Sly2-Release.exe')))throw Error('Wrong candidate or missing converted game data.');
 checkIdle();
 const motor=await port(),room='r10-'+randomBytes(6).toString('hex');
 const clean=Object.fromEntries(Object.entries(process.env).filter(([k])=>!/^S2COOP_|^SLY2N_/i.test(k)));
 const common={...clean,PATH:bin+';'+(clean.PATH||''),SDL_AUDIODRIVER:'dummy',S2COOP_ROOM:room,S2COOP_ADDRESS:'127.0.0.1',
  S2COOP_MOTOR_PORT:String(motor),S2COOP_MOTOR_TRACE:'1',S2COOP_MOTOR_CONTACTS:'0',S2COOP_MOTOR_RECONCILE:'0',S2COOP_MOTOR_NATIVE_ROOTS:'1',S2COOP_NATIVE_ROOT_TRACE:'1',
  S2COOP_MOTOR_SPAWN_ALIGN:'1',S2COOP_AVATAR:'1',S2COOP_NATIVE_CLIP:'1',S2COOP_CLIP_PROBE:'0',S2COOP_AVATAR_AUDIT:'1',SLY2N_FRAMETICK:'1',SLY2N_SLYSTATE:'1'};
 if(variant==='hidden')common.SLY2N_HIDDENWINDOW='1';
 fs.mkdirSync(out);const procs={},fds=[],errors=[],timing={};
 const frames={host:2850,guest:2160};
 // Divergent sustained moves, multiple direction changes, isolated native Cross taps.
 // Host moves before guest joins; neither path uses forced game placement except the checked join handshake.
 const scripts={
  host:'LX=255@100+100,LY=255@270+140,LX=0@480+100,CROSS@650+8,LY=0@730+125,LX=255@920+160,CROSS@1110+8,LY=255@1250+155,LX=0@1500+155,CROSS@1750+10,LY=0@1850+150,LX=255@2100+160,LY=255@2380+140',
  guest:'LY=0@140+100,LX=0@330+140,CROSS@495+10,LY=255@600+130,LX=255@850+155,CROSS@1050+10,LY=0@1120+130,LX=0@1370+150,CROSS@1570+10,LY=255@1650+130,LX=255@1880+125'};
 const read=(r,x)=>{try{return fs.readFileSync(path.join(out,r+'.'+x),'utf8')}catch{return ''}};
 function launch(role){
   checkIdle(Object.values(procs).map(p=>p.pid));
   const profile=path.join(out,role+'-profile');fs.mkdirSync(profile);fs.writeFileSync(path.join(profile,'Settings.ini'),'[Controls]\r\nIgnore Controller When Unfocused = On\r\n',{flag:'wx'});
   const args=['--data-dir',data,'--user-dir',profile,'--renderer','opengl','--world','2','--map-state','complete','--frames',String(frames[role]),'--press',scripts[role]];
   // Same variable native frame clock/renderer/controls as user launcher; no --fixed-dt.
   if(variant==='hidden')args.push('--size','960x540');
   const stdout=fs.openSync(path.join(out,role+'.out'),'wx'),stderr=fs.openSync(path.join(out,role+'.err'),'wx');fds.push(stdout,stderr);
   const child=spawn(exe,args,{cwd:profile,env:{...common,S2COOP_ROLE:role},windowsHide:variant==='hidden',stdio:['ignore',stdout,stderr]});
   procs[role]=child;timing[role]={start:Date.now()};
   child.on('error',e=>errors.push(e.message));child.on('exit',(code,signal)=>{timing[role].end=Date.now();timing[role].code=code;timing[role].signal=signal});
 }
 const deadline=Date.now()+180000;let problem=null;
 try{
   launch('host');while(!read('host','err').includes('[Open motor] host on 127.0.0.1:'+motor+'; single SessionBus')){
       if(procs.host.exitCode!==null||errors.length||Date.now()>deadline)throw Error('Host did not listen');await sleep(50);}
   await sleep(7000);
   if(procs.host.exitCode!==null)throw Error('Host finished before delayed join');
   launch('guest');
   while(Object.values(procs).some(p=>p.exitCode===null&&p.signalCode===null)){
       if(errors.length||Date.now()>deadline)throw Error('Pair aborted/timed out');await sleep(200);}
 }catch(e){problem=e.message}
 finally{for(const child of Object.values(procs))if(child.exitCode===null&&child.signalCode===null){child.kill();await new Promise(r=>child.once('close',r));}
   for(const fd of fds)fs.closeSync(fd);}
 const h=parse('host',read('host','err'),read('host','out')),g=parse('guest',read('guest','err'),read('guest','out'));
 const all=new Map();for(const r of [h,g])for(const x of r.source)all.set(key(x.role,x.slot,x.world,x.ctx,x.gen,x.sample),x);
 function strict(r){
   let count=0,mismatch=0,unknown=0,self=0,auditMismatch=0,auditGood=0;
   for(const v of r.views){if(v.self===v.peer){++self;continue;}const src=all.get(key(r.role==='host'?'guest':'host',v.peer,v.world,v.ctx,v.gen,v.sample));
     if(!src){unknown++;continue;}if(v.pose.some((x,i)=>x!==src.pose[i]))mismatch++;else count++;}
   for(const a of r.audits){if(!a.view||a.self===a.peer||a.mismatch!==0||a.maxError>.04||!a.groups||!a.bones||dist(a.target,worldPos(a.view.pose))>.19)auditMismatch++;else auditGood++;}
   return {count,mismatch,unknown,self,auditMismatch,auditGood};
 }
 const hs=strict(h),gs=strict(g);
 const overlap=(Math.min(timing.host?.end||0,timing.guest?.end||0)-(timing.guest?.start||0))/1000;
 const sourceUnique=r=>new Set(r.source.map(x=>x.pose.join(','))).size;
 const correctionGood=h.corrections.every(x=>x.before>15&&x.before<=500&&x.after<=x.before+.2&&x.before-x.after<=12.2);
 const checks={
   exits:timing.host?.code===0&&timing.guest?.code===0&&h.frames===frames.host&&g.frames===frames.guest,
   sustained:overlap>=30&&timing.guest?.start-timing.host?.start>=6500,
   nativeRootsBoth:h.source.length>=500&&g.source.length>=350&&sourceUnique(h)>80&&sourceUnique(g)>80,
   independentMotion:h.travel>120&&g.travel>120,
   strictSequenceBoth:[hs,gs].every(x=>x.count>=300&&x.mismatch===0&&x.self===0&&x.unknown===0),
   actualRenderBoth:[h,g].every(r=>r.opengl&&r.draws.some(x=>x[1]>0)),
   auditBoth:[hs,gs].every(x=>x.auditGood>=3&&x.auditMismatch===0),
   initialPhysicalSeparation:h.audits.some(a=>a.planar>=70)&&g.audits.some(a=>a.planar>=70)&&g.aligned,
   observedRootsNoCanonicalCorrection:correctionGood&&h.corrections.length===0,
   oneBus:[read('host','err'),read('guest','err')].every(x=>x.includes('single SessionBus')&&!/\[Open (?:world|mission|presence)\].*(?:listen|connected|socket)/i.test(x)),
   focusIsolation:['host','guest'].every(r=>/Ignore Controller When Unfocused\s*=\s*On/i.test(fs.readFileSync(path.join(out,r+'-profile','Settings.ini'),'utf8')))
 };
 const result={candidate:sha(exe),variant,timing,overlap,problem,checks,strict:{host:hs,guest:gs},metrics:{hostSources:h.source.length,guestSources:g.source.length,hostNativeTravel:h.travel,guestNativeTravel:g.travel,hostCorrections:h.corrections.length,accepted:h.accepted.filter(x=>x.ok).length,rejected:h.accepted.filter(x=>!x.ok).length,contexts:[h.contextChanges,g.contextChanges]},passed:!problem&&Object.values(checks).every(Boolean)};
 fs.writeFileSync(path.join(out,'result.json'),JSON.stringify(result,null,2)+'\n',{flag:'wx'});console.log(JSON.stringify(result));if(!result.passed)process.exitCode=1;
}
main().catch(e=>{console.error(e.message);process.exitCode=1});

