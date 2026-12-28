#!/usr/bin/env node
// Real Windows candidate smoke: isolated loopback channels, private profiles, no recording.
// Do not use during normal play. Does not read/write the original save profile.
import fs from 'node:fs';
import path from 'node:path';
import net from 'node:net';
import {spawn,execFileSync} from 'node:child_process';
import {randomBytes,createHash} from 'node:crypto';
const sleep=t=>new Promise(r=>setTimeout(r,t));
const sha=p=>createHash('sha256').update(fs.readFileSync(p)).digest('hex');
const dir=p=>{const r=fs.realpathSync(p);if(!fs.statSync(r).isDirectory())throw Error('Missing directory');return r;};
const inside=(p,c)=>{const r=path.relative(p,c);return r===''||(!path.isAbsolute(r)&&r!=='..'&&!r.startsWith('..'+path.sep));};
function processes(){
 const rows=execFileSync('tasklist.exe',['/FI','IMAGENAME eq Sly2-Release.exe','/FO','CSV','/NH'],{encoding:'utf8',windowsHide:true});
 return [...rows.matchAll(/"Sly2-Release\.exe","(\d+)"/gi)].map(m=>Number(m[1]));
}
function checkIdle(owned=[]){const others=processes().filter(p=>!owned.includes(p));if(others.length)throw Error('A separate Sly 2 process is active; not launching another test.');}
async function ports(){
 const sockets=[];
 try {for(let i=0;i<4;i++){const s=net.createServer();await new Promise((ok,no)=>{s.once('error',no);s.listen(0,'127.0.0.1',ok)});sockets.push(s);}
 return sockets.map(s=>s.address().port);}
 finally{for(const s of sockets)await new Promise(ok=>s.close(ok));}
}
async function main(){
 const [exeIn,binIn,dataIn,outIn,mode,mapState='start']=process.argv.slice(2);
 if(process.platform!=='win32'||![7,8].includes(process.argv.length)||!['headless','opengl'].includes(mode)||!['start','complete'].includes(mapState))throw Error('Usage: node smoke-r9-actions.mjs CANDIDATE_EXE SAFEHOUSE_BIN GAME_DATA NEW_CANDIDATE_LOGDIR headless|opengl [start|complete]');
 const exe=fs.realpathSync(exeIn),bin=dir(binIn),data=dir(dataIn),out=path.resolve(outIn);
 if(inside(path.dirname(bin),out)||inside(data,out)||!inside(path.dirname(exe),out)||fs.existsSync(out))throw Error('Use fresh log/profile directory inside candidate workspace, outside installed game.');
 if(!fs.existsSync(path.join(data,'Worlds'))||sha(exe)===sha(path.join(bin,'Sly2-Release.exe')))throw Error('Missing data or original executable supplied.');
 checkIdle();
 const [presence,world,mission,motor]=await ports();
 const room='merge-'+randomBytes(6).toString('hex');
 const clean=Object.fromEntries(Object.entries(process.env).filter(([k])=>!/^S2COOP_|^SLY2N_/i.test(k)));
 const common={...clean,PATH:bin+';'+(clean.PATH||''),SDL_AUDIODRIVER:'dummy',
  SLY2N_HIDDENWINDOW:'1',SLY2N_JOYLOCKPRINT:'1',SLY2N_PAUSEPRINT:'1',S2COOP_ROOM:room,S2COOP_ADDRESS:'127.0.0.1',S2COOP_PORT:String(presence),
  S2COOP_WORLD_SYNC:'1',S2COOP_WORLD_PORT:String(world),S2COOP_WORLD_TRACE:'1',
  S2COOP_MISSION:'1',S2COOP_MPORT:String(mission),S2COOP_MOTOR_PORT:String(motor),S2COOP_MOTOR_TRACE:'1',S2COOP_AVATAR:'1',S2COOP_NATIVE_CLIP:'1',S2COOP_CLIP_PROBE:'1',S2COOP_AVATAR_AUDIT:'1',S2COOP_MOTOR_SPAWN_ALIGN:'1',SLY2N_FRAMETICK:'1',SLY2N_SLYSTATE:'1'
 };
 if(mode==='headless')common.SLY2N_REALTIME='1';
 fs.mkdirSync(out,{recursive:false});
 const procs={},fds=[],launchErrs=[];
 const frames=mode==='opengl'?{host:1050,guest:900}:mapState==='start'?{host:3000,guest:2850}:{host:1200,guest:1050};
 const read=(r,x)=>{try{return fs.readFileSync(path.join(out,r+'.'+x),'utf8')}catch{return ''}};
 function launch(role){
  checkIdle(Object.values(procs).map(p=>p.pid));
  const profile=path.join(out,role+'-profile');fs.mkdirSync(profile);
  fs.writeFileSync(path.join(profile,'Settings.ini'),'[Controls]\nIgnore Controller When Unfocused = On\n',{flag:'wx'});
  const a=['--data-dir',data,'--user-dir',profile,'--world','2','--map-state',mapState,'--renderer','opengl','--fixed-dt','--frames',String(frames[role])];
  if(mode==='headless')a.push('--headless');
  else a.push('--size','960x540');
  if(role==='guest')a.push('--press','LX=255@220+40,CROSS@330+8,CROSS@342+8,SQUARE@540+12');else a.push('--press','LY=0@260+30,SQUARE@600+12');

  const stdout=fs.openSync(path.join(out,role+'.out'),'wx'),stderr=fs.openSync(path.join(out,role+'.err'),'wx');fds.push(stdout,stderr);
  const child=spawn(exe,a,{cwd:out,env:{...common,S2COOP_ROLE:role},windowsHide:true,stdio:['ignore',stdout,stderr]});
  child.on('error',e=>launchErrs.push(e.message));procs[role]=child;
 }
 const deadline=Date.now()+140000;
 let problem=null;
 try{
  launch('host');
  while(!read('host','err').includes('Listening on 127.0.0.1:'+presence)){
    if(procs.host.exitCode!==null||launchErrs.length)throw Error('Host did not start');
    if(Date.now()>deadline)throw Error('Host listen timed out');
    await sleep(50);
  }
  launch('guest');
  while(Object.values(procs).some(p=>p.exitCode===null&&p.signalCode===null)){
    if(launchErrs.length||Date.now()>deadline)throw Error('Pair aborted/timed out');
    await sleep(150);
  }
 }catch(e){problem=e.message}
 finally{
  for(const p of Object.values(procs))if(p.exitCode===null&&p.signalCode===null){p.kill();await new Promise(r=>p.once('close',r));}
  for(const fd of fds)fs.closeSync(fd);
 }
 const result={mode,mapState,hash:sha(exe),ports:{presence,world,mission,motor},problem,roles:{}};
 for(const role of ['host','guest']){
  const stdout=read(role,'out'),err=read(role,'err');
  const poses=[...err.matchAll(/\[Avatar stage\] peer=(\d+) world=(\d+) parts=(\d+) palettes=(\d+) target=\(([^)]+)\)/g)].map(m=>({peer:+m[1],parts:+m[3],palettes:+m[4],pos:m[5]}));
  const draws=[...err.matchAll(/\[Avatar renderer\] accepted groups=(\d+) skinned=(\d+)/g)].map(m=>[+m[1],+m[2]]);
  const hostBodies=[...err.matchAll(/\[Open motor\] host slot=(\d+) tick=(\d+) ack=(\d+) foot=\(([^)]+)\) grounded=(\d+) motion=(\d+)/g)].map(m=>({slot:+m[1],tick:+m[2],ack:+m[3],foot:m[4],grounded:+m[5],motion:+m[6]}));
  const guestAcks=[...err.matchAll(/\[Open motor\] guest slot=(\d+) tick=(\d+) ack=(\d+) pose=\(([^)]+)\) cmd=\(([^)]+)\)(?: action=([0-9a-f]+))?/g)].map(m=>({slot:+m[1],tick:+m[2],ack:+m[3],pose:m[4],cmd:m[5],action:m[6]||null}));
  const clips=[...err.matchAll(/\[Avatar clip\] motion=(\d+) clip=(-?\d+) phase=([0-9.]+) duration=([0-9.]+) tracks=(\d+) skinned=(\d+) matrices=(\d+) rigid=(\d+) signature=([0-9a-f]+) native_error=([0-9.e+-]+)/gi)].map(m=>({motion:+m[1],clip:+m[2],phase:+m[3],duration:+m[4],tracks:+m[5],skinned:+m[6],matrices:+m[7],rigid:+m[8],signature:m[9],nativeError:+m[10]}));
  const probes=[...err.matchAll(/\[Avatar clip probe\] motion=(\d+) clip=(-?\d+) phase=([0-9.]+) duration=([0-9.]+) tracks=(\d+) skinned=(\d+) matrices=(\d+) rigid=(\d+) signature=([0-9a-f]+) native_error=([0-9.e+-]+)/gi)].map(m=>({motion:+m[1],clip:+m[2],phase:+m[3],duration:+m[4],tracks:+m[5],skinned:+m[6],matrices:+m[7],rigid:+m[8],signature:m[9],nativeError:+m[10]}));
  const nativeLocal=[...stdout.matchAll(/^tick f (\d+) t ([0-9.]+) po (-?\d+) pos (-?\d+) (-?\d+) (-?\d+)$/gm)].map(x=>({frame:+x[1],t:+x[2],id:+x[3],pos:[+x[4],+x[5],+x[6]]}));
  const early=nativeLocal.filter(x=>x.frame>=40&&x.frame<=90&&x.id>=0);
  const localStart=early.length?early[Math.floor(early.length/2)].pos:null;
  const remoteStart=poses.length?poses[0].pos.split(',').map(Number):null;
  const initialSeparation=localStart&&remoteStart?Math.hypot(localStart[0]-remoteStart[0],localStart[1]-remoteStart[1]):null;
  const audits=[...err.matchAll(/\[Avatar position audit\] role=(\w+) self=(\d+) peer=(\d+) world=(\d+) local=\(([^)]+)\) target=\(([^)]+)\) delta=\(([^)]+)\) planar=([0-9.]+) groups=(\d+) matrices=(\d+) bones=(\d+) maxError=([0-9.e+-]+) mismatch=(\d+) action=(\d+)/gi)].map(m=>({role:m[1],self:+m[2],peer:+m[3],world:+m[4],local:m[5].split(',').map(Number),target:m[6].split(',').map(Number),planar:+m[8],groups:+m[9],matrices:+m[10],bones:+m[11],maxError:+m[12],mismatch:+m[13],action:+m[14]}));
  result.roles[role]={
   exit:procs[role]?.exitCode??null,complete:new RegExp('^'+frames[role]+' frames:','m').test(stdout),
   worldLoaded:/^world 2:/m.test(stdout),presenceReady:err.includes('[Open presence] Ready'),
   clueSetup:err.includes('[Coop clues] '+role+' 127.0.0.1:'+world),
   clueJoined:role==='guest'?err.includes('Ligado ao anfitriao.'):null,
   clueNativeSnapshot:role==='host'?/\[Coop clues\] host world=2 bottles=/.test(err):null,
   missionSetup:err.includes('[Mission SCM1] enabled:'),missionJoined:role==='guest'?err.includes('guest joined mission channel'):null,
   motorSetup:err.includes('[Open motor] '+role+' on 127.0.0.1:'+motor),
   nativeMotorWorld:/\[Open motor\] entered native world=2 serial=/.test(err),
   hostBodies,guestAcks,clips,probes,nativeLocal,localStart,remoteStart,initialSeparation,audits,spawnAssigned:/\[Open motor\] host distinct spawn/.test(err),spawnAligned:/\[Open motor\] guest spawn verified/.test(err),waitingForPlay:/\[Open motor\] waiting for normal game control/.test(err),resumeControl:/\[Open motor\] normal control restored world=2/.test(err),opengl:/^OpenGL:/m.test(stdout),poses,draws
  };
 }
 const h=result.roles.host,g=result.roles.guest;
 result.checks={
  exits:h.exit===0&&g.exit===0&&h.complete&&g.complete&&h.worldLoaded&&g.worldLoaded,
  presence:h.presenceReady&&g.presenceReady,
  world:h.clueSetup&&g.clueSetup&&g.clueJoined&&h.clueNativeSnapshot,
  missionChannel:h.missionSetup&&g.missionSetup&&g.missionJoined,
  motorChannel:h.motorSetup&&g.motorSetup&&h.nativeMotorWorld&&g.nativeMotorWorld,
  motorPose:h.hostBodies.some(x=>x.ack>0)&&g.guestAcks.some(x=>x.ack>0),
  motorMotion:new Set(h.hostBodies.map(x=>x.foot)).size>1,
  render:mode==='headless'?null:h.opengl&&g.opengl&&[h,g].every(r=>r.poses.some(p=>p.palettes>0)&&r.draws.some(x=>x[1]>0))
 };
 // Quantitative clip acceptance: per-role actual native-evaluated skinned matrices,
 // and a changing pose signature for the same clip at two phases. Exclude fallback-only records.
 const varied=r=>r.clips.some(a=>a.skinned>0&&a.matrices>0&&a.tracks>0&&a.duration>0&&Number.isFinite(a.nativeError)&&
   r.clips.some(b=>b.clip===a.clip&&b.motion===a.motion&&b.skinned>0&&b.matrices>0&&Math.abs(a.phase-b.phase)>0.001&&b.signature!==a.signature));
 const jumpHost=h.hostBodies.some(a=>a.motion===4&&h.hostBodies.some(b=>b.tick>a.tick&&b.motion===5&&h.hostBodies.some(c=>c.tick>b.tick&&c.grounded===1)));
 const jumpGuest=g.guestAcks.some(a=>a.action==='a014'&&g.guestAcks.some(b=>b.tick>a.tick&&b.action==='a015'&&g.guestAcks.some(c=>c.tick>b.tick&&['a011','a012','a013'].includes(c.action))));
 result.checks.jump=mapState==='complete'?jumpHost&&jumpGuest:null;
 result.checks.nativeClips=mode==='opengl'&&mapState==='complete'?[h,g].every(varied):null;
 result.checks.localRiseFallProbe=mode==='opengl'&&mapState==='complete'?[h,g].every(r=>[4,5,6,7].every(m=>{const ps=r.probes.filter(x=>x.motion===m&&x.skinned>0&&x.matrices>0&&x.tracks>0);return ps.length>=2&&new Set(ps.map(x=>x.signature)).size>1;})):null;
 const distance=(a,b)=>a&&b?Math.hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]):Infinity;
 const displacement=r=>r.nativeLocal.length?Math.max(...r.nativeLocal.filter(x=>x.frame>=100).map(x=>distance(x.pos,r.audits[0]?.local||r.localStart))):0;
 result.checks.spawnAssignment=h.spawnAssigned&&g.spawnAligned;
 result.checks.distinctInitialSpawn=[h,g].every(r=>r.audits.length?r.audits[0].planar>=70:r.initialSeparation!==null&&r.initialSeparation>=70);
 result.checks.positionAudit=[h,g].every(r=>r.audits.length>=2&&r.audits.every(a=>a.self!==a.peer&&a.groups>0&&a.bones>0&&a.mismatch===0&&a.maxError<=0.04));
 result.checks.initialPeerCorrespondence=h.audits.length>0&&g.audits.length>0&&distance(h.audits[0].target,g.audits[0].local)<=8&&distance(g.audits[0].target,h.audits[0].local)<=8;
 result.checks.nativeMovementBoth=displacement(h)>30&&displacement(g)>30;
 result.checks.focusIsolation=['host','guest'].every(r=>/Ignore Controller When Unfocused\s*=\s*On/i.test(fs.readFileSync(path.join(out,r+'-profile','Settings.ini'),'utf8')));
 const nearest=(target,other)=>Math.min(...other.nativeLocal.map(n=>distance(target,n.pos)));
 result.peerCorrespondence={hostInitial:h.audits.length&&g.audits.length?distance(h.audits[0].target,g.audits[0].local):null,guestInitial:h.audits.length&&g.audits.length?distance(g.audits[0].target,h.audits[0].local):null,hostWorst:h.audits.length?Math.max(...h.audits.map(a=>nearest(a.target,g))):null,guestWorst:g.audits.length?Math.max(...g.audits.map(a=>nearest(a.target,h))):null};
 result.checks.peerTrajectoryCorrespondence=h.audits.length>0&&g.audits.length>0&&result.peerCorrespondence.hostWorst<=65&&result.peerCorrespondence.guestWorst<=65;
 if(mapState==='start'){
   result.checks.waitsForNativeControl=h.waitingForPlay&&g.waitingForPlay;
   result.checks.nativeControlResumed=h.resumeControl&&g.resumeControl&&h.nativeMotorWorld&&g.nativeMotorWorld&&h.hostBodies.length>0;
   // Controlled waiting is valid in a locked opening sequence; do not treat lack of inputs during that lock as movement success.
   result.checks.motorMotion=null; result.checks.motorPose=null; result.checks.render=null;
 }
 result.checks.doubleRise=h.hostBodies.some(x=>x.motion===6)&&g.guestAcks.some(x=>x.action==='a016')&&h.clips.some(x=>x.motion===6&&x.skinned>0&&x.matrices>0);
 result.checks.groundSwing=h.hostBodies.some(x=>x.motion===7)&&g.guestAcks.some(x=>x.action==='a017')&&h.clips.some(x=>x.motion===7&&x.skinned>0&&x.matrices>0);
 // No hit/damage/mission completion is inferred from action animation alone.
 result.passed=!problem&&Object.values(result.checks).filter(v=>v!==null).every(Boolean);
 fs.writeFileSync(path.join(out,'result.json'),JSON.stringify(result,null,2)+'\n');
 console.log(JSON.stringify({mode:result.mode,hash:result.hash,checks:result.checks,problem,passed:result.passed}));
 if(!result.passed)process.exitCode=1;
}
main().catch(e=>{console.error(e.message);process.exitCode=1});
