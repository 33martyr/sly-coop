#!/usr/bin/env node
// R10 separate native-neutral puppet pilot (hidden OpenGL, visual only). No original saves/files or unowned processes touched.
import fs from 'node:fs';
import path from 'node:path';
import net from 'node:net';
import {spawn,execFileSync} from 'node:child_process';
import {randomBytes,createHash} from 'node:crypto';
const sleep=t=>new Promise(r=>setTimeout(r,t));
const sha=p=>createHash('sha256').update(fs.readFileSync(p)).digest('hex');
const inside=(p,c)=>{const a=path.relative(p,c);return a===''||(!path.isAbsolute(a)&&a!=='..'&&!a.startsWith('..'+path.sep))};
const running=()=>[...execFileSync('tasklist.exe',['/FI','IMAGENAME eq Sly2-Release.exe','/FO','CSV','/NH'],{encoding:'utf8',windowsHide:true}).matchAll(/"Sly2-Release\.exe","(\d+)"/gi)].map(m=>Number(m[1]));
const guard=(owned=[])=>{if(running().some(p=>!owned.includes(p)))throw Error('Existing Sly2 process; not starting another test.')};
async function port(){const s=net.createServer();await new Promise((ok,no)=>{s.once('error',no);s.listen(0,'127.0.0.1',ok)});const p=s.address().port;await new Promise(ok=>s.close(ok));if(p===42642)return port();return p}
const xyz=s=>s.split(',').map(Number);
const key=x=>[x.slot,x.world,x.ctx,x.gen,x.sample].join(':');
function parse(role,err,out){
 const source=[],accepted=[];
 for(const line of err.split(/\r?\n/)){
  let m=/\[Native roots\] source role=(\w+) slot=(\d+) world=(\d+) context=(\d+) gen=(\d+) sample=(\d+) pose=\(([^)]+)\)/.exec(line);
  if(m)source.push({role:m[1],slot:+m[2],world:+m[3],ctx:+m[4],gen:+m[5],sample:+m[6],pose:xyz(m[7])});
  m=/\[Native roots\] accept peer=(\d+) world=(\d+) context=(\d+) gen=(\d+) sample=(\d+) hostTick=(\d+) pose=\(([^)]+)\) accepted=(\d+)/.exec(line);
  if(m&&m[8]==='1')accepted.push({slot:+m[1],world:+m[2],ctx:+m[3],gen:+m[4],sample:+m[5],pose:xyz(m[7])});
 }
 const first=source[0]?.pose,travel=first?Math.max(...source.map(x=>Math.hypot(...x.pose.map((n,i)=>(n-first[i])*.1)))):0;
 return {role,source,accepted,travel,frames:+(out.match(/^(\d+) frames:/m)?.[1]||0),
  aligned:/guest spawn verified|already-distinct nativeFoot/.test(err),oneBus:err.includes('single SessionBus')&&!/\[Open (?:world|mission|presence)\].*(?:listen|connected|socket)/i.test(err),
  correction:err.includes('canonical correction peer='),jump:/host jump command .*down=1 result=0/.test(err)};
}
async function main(){
 if(process.env.S2COOP_R10_QA_AUTHORIZED!=='1')throw Error('Native QA requires explicit authorization.');
 const [exein,binin,datain,outin]=process.argv.slice(2);
 if(process.platform!=='win32'||!outin)throw Error('Usage: smoke-puppet-pilot.mjs CANDIDATE SAFEHOUSE_BIN GAME_DATA NEW_LOGDIR');
 const exe=fs.realpathSync(exein),bin=fs.realpathSync(binin),data=fs.realpathSync(datain),out=path.resolve(outin);
 if(inside(path.dirname(bin),out)||inside(data,out)||!inside(path.dirname(exe),out)||fs.existsSync(out))throw Error('Use new isolated log/profile dir inside candidate.');
 if(!fs.existsSync(path.join(data,'Worlds'))||sha(exe)===sha(path.join(bin,'Sly2-Release.exe')))throw Error('Wrong candidate or missing converted game data.');
 guard();const motor=await port(),room='r10-p-'+randomBytes(5).toString('hex');
 const clean=Object.fromEntries(Object.entries(process.env).filter(([k])=>!/^S2COOP_|^SLY2N_/i.test(k)));
 const common={...clean,PATH:bin+';'+(clean.PATH||''),SDL_AUDIODRIVER:'dummy',S2COOP_ROOM:room,S2COOP_ADDRESS:'127.0.0.1',
  S2COOP_MOTOR_PORT:String(motor),S2COOP_MOTOR_TRACE:'1',S2COOP_MOTOR_CONTACTS:'0',S2COOP_MOTOR_RECONCILE:'0',S2COOP_NATIVE_ROOT_TRACE:'1',
  S2COOP_MOTOR_SPAWN_ALIGN:'1',S2COOP_AVATAR:'1',S2COOP_NATIVE_CLIP:'1',S2COOP_NATIVE_PUPPET:'1',S2COOP_PUPPET_CONTACT_QA:'0',SLY2N_HIDDENWINDOW:'1',SLY2N_FRAMETICK:'1',SLY2N_SLYSTATE:'1'};
 const frames={host:720,guest:600},scripts={host:'LY=0@100+32,LX=255@200+48,CROSS@300+8,LY=255@390+45',guest:'LX=0@120+36,LY=0@220+50,CROSS@330+8,LX=255@420+45'};
 fs.mkdirSync(out);const procs={},fds=[],timing={},errors=[];
 const read=(r,x)=>{try{return fs.readFileSync(path.join(out,r+'.'+x),'utf8')}catch{return ''}};
 function launch(role){
  guard(Object.values(procs).map(p=>p.pid));
  const profile=path.join(out,role+'-profile');fs.mkdirSync(profile);fs.writeFileSync(path.join(profile,'Settings.ini'),'[Controls]\r\nIgnore Controller When Unfocused = On\r\n',{flag:'wx'});
  const args=['--data-dir',data,'--user-dir',profile,'--renderer','opengl','--size','960x540','--world','2','--map-state','complete','--frames',String(frames[role]),'--press',scripts[role]];
  const stdout=fs.openSync(path.join(out,role+'.out'),'wx'),stderr=fs.openSync(path.join(out,role+'.err'),'wx');fds.push(stdout,stderr);
  const c=spawn(exe,args,{cwd:profile,env:{...common,S2COOP_ROLE:role},windowsHide:true,stdio:['ignore',stdout,stderr]});
  procs[role]=c;timing[role]={start:Date.now()};
  c.on('error',e=>errors.push(e.message));c.on('exit',(code,signal)=>Object.assign(timing[role],{end:Date.now(),code,signal}));
 }
 let problem=null,socketWitness=null;
 function witness(){
  const raw=execFileSync('netstat.exe',['-ano','-p','tcp'],{encoding:'utf8',windowsHide:true});
  const rows=raw.split(/\r?\n/).map(x=>x.trim().split(/\s+/)).filter(x=>x.length===5&&x[0]==='TCP'&&[procs.host?.pid,procs.guest?.pid].includes(Number(x[4])));
  const listeners=rows.filter(x=>x[2]==='0.0.0.0:0');
  return {listeners:listeners.map(x=>({role:Number(x[4])===procs.host.pid?'host':'guest',port:+x[1].split(':').pop()})),
   passed:listeners.length===1&&Number(listeners[0][4])===procs.host.pid&&listeners[0][1]==='127.0.0.1:'+motor&&
    rows.some(x=>Number(x[4])===procs.host.pid&&x[1]==='127.0.0.1:'+motor&&x[2].startsWith('127.0.0.1:'))&&
    rows.some(x=>Number(x[4])===procs.guest.pid&&x[2]==='127.0.0.1:'+motor)};
 }
 const deadline=Date.now()+90000;
 try{
  launch('host');while(!read('host','err').includes('[Open motor] host on 127.0.0.1:'+motor+'; single SessionBus')){
   if(procs.host.exitCode!==null||errors.length||Date.now()>deadline)throw Error('Host did not listen');await sleep(50);}
  await sleep(900);launch('guest');
  while(Object.values(procs).some(p=>p.exitCode===null&&p.signalCode===null)){
   if(errors.length||Date.now()>deadline)throw Error('Pair aborted/timed out'); if(Object.values(procs).some(p=>p.exitCode!==null&&p.exitCode!==0))throw Error('Owned puppet candidate exited nonzero; preserving diagnostic logs.');
   if(!socketWitness&&read('host','err').includes('[Native roots] accept peer=')){try{socketWitness=witness()}catch(e){socketWitness={passed:false,error:e.message}}}
   await sleep(150);
  }
 }catch(e){problem=e.message}
 finally{for(const child of Object.values(procs))if(child.exitCode===null&&child.signalCode===null){child.kill();await new Promise(r=>child.once('close',r));}for(const fd of fds)fs.closeSync(fd)}
 const h=parse('host',read('host','err'),read('host','out')),g=parse('guest',read('guest','err'),read('guest','out'));
 const map=new Map(g.source.map(s=>[key(s),s]));let acceptExact=0,acceptMismatch=0;
 for(const a of h.accepted){const s=map.get(key(a));if(s&&a.pose.every((x,i)=>x===s.pose[i]))++acceptExact;else ++acceptMismatch;}
 const overlap=(Math.min(timing.host?.end||0,timing.guest?.end||0)-(timing.guest?.start||0))/1000;
 const checks={exits:timing.host?.code===0&&timing.guest?.code===0&&h.frames===frames.host&&g.frames===frames.guest,
  overlap:overlap>=7,bothNative:h.source.length>=80&&g.source.length>=50,travel:h.travel>30&&g.travel>30,
  exact:acceptExact>=50&&acceptMismatch===0,singleSocket:socketWitness?.passed===true,
  singleBusLog:h.oneBus&&g.oneBus,noCanonicalCorrection:!h.correction,aligned:g.aligned};
 const result={candidate:sha(exe),checks,timing,overlap,problem,socketWitness,acceptExact,acceptMismatch,hostSources:h.source.length,guestSources:g.source.length,hostTravel:h.travel,guestTravel:g.travel,hostJumpAccepted:h.jump,passed:!problem&&Object.values(checks).every(Boolean)};
 fs.writeFileSync(path.join(out,'result.json'),JSON.stringify(result,null,2)+'\n',{flag:'wx'});console.log(JSON.stringify(result));if(!result.passed)process.exitCode=1;
}
main().catch(e=>{console.error(e.message);process.exitCode=1});
