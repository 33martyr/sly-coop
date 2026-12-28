#!/usr/bin/env node
// Local visible NR launcher. Does not change PowerShell execution policy, OS settings,
// installed game/DLLs, or normal save profiles. Native users' converted data stays in place.
import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {createHash,randomUUID} from 'node:crypto';
import {spawn,execFileSync} from 'node:child_process';
const root=fs.realpathSync(path.join(path.dirname(fileURLToPath(import.meta.url)),'..'));
const expected='3237d3738e8162e9ebc04de832d86bf7b69722507f41a6a714a5bcf884b5173e';
const usage='Launch R9 Sync Host.cmd or Launch R9 Sync Guest.cmd [--room PARIS-R9SYNC] [--port 42942] [--address 127.0.0.1] [--private-lan] [--install-root path] [--data-dir path] [--dry-run]';
const bad=m=>{throw Error(m)};
const sha=p=>createHash('sha256').update(fs.readFileSync(p)).digest('hex');
const inside=(p,c)=>{const a=path.relative(p,c);return a===''||(!path.isAbsolute(a)&&a!=='..'&&!a.startsWith('..'+path.sep));};
const canonical=(p,isDir=false)=>{const r=fs.realpathSync(p),st=fs.statSync(r);if(isDir?!st.isDirectory():!st.isFile())bad('Missing required path: '+p);return r;};
function ipKind(s){
 const raw=s.split('.');
 if(raw.length!==4||raw.some(x=>!/^(0|[1-9]\d{0,2})$/.test(x)||Number(x)>255))return 'invalid';
 if(s==='127.0.0.1')return 'loopback';
 const [a,b,,d]=raw.map(Number);
 return d!==0&&d!==255&&(a===10||(a===172&&b>=16&&b<=31)||(a===192&&b===168))?'private':'invalid';
}
function version(p){
 return execFileSync('powershell.exe',['-NoProfile','-NonInteractive','-Command','(Get-Item -LiteralPath $env:S2COOP_VERSION_FILE -ErrorAction Stop).VersionInfo.ProductVersion'],{env:{...process.env,S2COOP_VERSION_FILE:p},windowsHide:true,encoding:'utf8'}).trim();
}
function main(){
 if(process.platform!=='win32')bad('Windows x64 only.');
 const alias={'-role':'--role','-room':'--room','-port':'--port','-address':'--address','-privatelan':'--private-lan','-installroot':'--install-root','-datadir':'--data-dir','-dryrun':'--dry-run'};
 const c={room:'PARIS-R9SYNC',address:'127.0.0.1',port:42942,lan:false,dry:false};
 const keys=new Set();
 for(let i=2;i<process.argv.length;i++){
  const raw=process.argv[i], k=alias[raw.toLowerCase()]||raw.toLowerCase();
  if(keys.has(k))bad('Duplicate option '+k);keys.add(k);
  if(k==='--dry-run'){c.dry=true;continue;}if(k==='--private-lan'){c.lan=true;continue;}
  const v=process.argv[++i];if(!v)bad(usage);
  if(k==='--role')c.role=v.toLowerCase();
  else if(k==='--room')c.room=v;
  else if(k==='--address')c.address=v;
  else if(k==='--port'){if(!/^\d+$/.test(v))bad('Invalid port');c.port=Number(v);}
  else if(k==='--install-root')c.installRoot=v;
  else if(k==='--data-dir')c.dataDir=v;
  else bad(usage);
 }
 if(!['host','guest'].includes(c.role)||!/^[A-Za-z0-9-]{4,32}$/.test(c.room))bad(usage);
 if(!Number.isInteger(c.port)||c.port<1||c.port>65532)bad('Port must be 1..65532 for four distinct ports.');
 const kind=ipKind(c.address);if(kind==='invalid'||(kind==='private'&&!c.lan))bad('Specific canonical RFC1918 private address requires --private-lan; public/wildcard addresses forbidden.');
 const localapp=process.env.LOCALAPPDATA;if(!localapp&&!c.installRoot)bad('Supply --install-root.');
 const bin=canonical(path.join(c.installRoot||path.join(localapp,'Programs','SafeHouse'),'bin'),true);
 const data=canonical(c.dataDir||path.join(localapp,'SafeHouse','installations','sly2'),true);
 canonical(path.join(data,'Worlds'),true);
 const exe=canonical(path.join(root,'dist','safehouse-v05469-sync','Sly2-Release.exe'));
 if(!inside(root,exe)||sha(exe)!==expected)bad('R9 Sync executable missing or hash mismatch.');
 const installed=canonical(path.join(bin,'Sly2-Release.exe'));if(sha(installed)===expected||version(installed)!=='0.5.469')bad('Separate official SafeHouse 0.5.469 x64 installation required.');
 for(const d of ['SDL2.dll','avcodec-61.dll','avutil-59.dll','swscale-8.dll','libc++.dll','libunwind.dll','libwinpthread-1.dll'])canonical(path.join(bin,d));
 const local=path.join(root,'local'),profiles=path.join(local,'nr-profiles');
 for(const d of [local,profiles,path.dirname(exe)])if(fs.existsSync(d)&&(!inside(root,fs.realpathSync(d))||fs.lstatSync(d).isSymbolicLink()))bad('Refusing redirected profile or executable directory.');
 const profile=path.join(profiles,c.role+'-'+randomUUID().replaceAll('-',''));
 const lan=kind==='private'?'1':'0';
 const env={...process.env,PATH:bin+';'+(process.env.PATH||''),
  S2COOP_ROLE:c.role,S2COOP_ROOM:c.room,S2COOP_ADDRESS:c.address,S2COOP_PORT:String(c.port),
  S2COOP_WORLD_SYNC:'1',S2COOP_WORLD_PORT:String(c.port+1),S2COOP_WORLD_TRACE:'0',
  S2COOP_MISSION:'1',S2COOP_MPORT:String(c.port+2),S2COOP_MISSION_LAN:lan,S2COOP_MTRACE:'0',
  S2COOP_MOTOR_PORT:String(c.port+3),S2COOP_MOTOR_LAN:lan,S2COOP_MOTOR_TRACE:'0',
  S2COOP_MOTOR_CONTACTS:'0',S2COOP_MOTOR_RECONCILE:'0',S2COOP_MOTOR_SPAWN_ALIGN:'1',S2COOP_MOTOR_NATIVE_ROOTS:'1',S2COOP_NATIVE_ROOT_TRACE:'1',
  S2COOP_AVATAR:'1',S2COOP_NATIVE_CLIP:'1',S2COOP_CLIP_PROBE:'0',S2COOP_AVATAR_AUDIT:'1'};
 delete env.SLY2N_HIDDENWINDOW;delete env.SLY2N_REALTIME;
 console.log('R9 Sync experimental Paris FREE ROAM: '+c.role+', room '+c.room);
 console.log('Endpoint '+c.address+'; ports '+[c.port,c.port+1,c.port+2,c.port+3].join(', '));
 console.log('Continuous native peer root observations, isolated profiles and no forced gameplay teleport. NOT full campaign.');
 console.log('New isolated profile: '+profile);
 if(lan==='1')console.warn('Private LAN option not yet verified end-to-end across PCs. No public forwarding.');
 if(c.dry){console.log('DRY RUN: no profile created and no game launched.');return;}
 fs.mkdirSync(profile,{recursive:true});
 if(!inside(root,fs.realpathSync(profile))||fs.lstatSync(profile).isSymbolicLink())bad('Redirected profile');
 fs.writeFileSync(path.join(profile,'Settings.ini'),'[Controls]\r\nIgnore Controller When Unfocused = On\r\n',{flag:'wx'});
 const logPath=path.join(profile,'coop-sync.log');
 const log=fs.createWriteStream(logPath,{fd:fs.openSync(logPath,'wx'),autoClose:true});
 console.log('Local co-op diagnostic log: '+logPath);
 log.write('Native roots R9 Sync isolated session role='+c.role+' candidate='+expected+'\n');
 const child=spawn(exe,['--data-dir',data,'--user-dir',profile,'--renderer','opengl','--world','2','--map-state','complete'],{cwd:profile,env,windowsHide:false,stdio:['inherit','pipe','pipe']});
 // Persist ONLY mod coordinate, identity, assignment, continuity, placement-audit and connection events.
 // Do not save raw pad/key input, gameplay/chat text, audio, unrelated debug dumps or game files.
 function drain(stream,display){
   let partial='';stream.setEncoding('utf8');
   const line=s=>{
     const native=s.startsWith('[Native roots]'),audit=s.startsWith('[Avatar position audit]');
     const event=/^\[Open motor\] (?:host on |guest on |host distinct spawn |guest initial spawn approved |guest spawn verified |guest spawn waiting |guest spawn not yet safe |normal control restored |waiting for normal game control )/.test(s)||
       /^\[Open presence\] (?:Ready|Listening on )/.test(s);
     if(native||audit||event)log.write(s+'\n');
     if((!native&&!audit)||s.startsWith('[Native roots] session')||s.startsWith('[Native roots] own start'))display.write(s+'\n');
   };
   stream.on('data',data=>{partial+=data;let i;while((i=partial.indexOf('\n'))>=0){line(partial.slice(0,i).replace(/\r$/,''));partial=partial.slice(i+1);}});
   stream.on('end',()=>{if(partial)line(partial.replace(/\r$/,''));});
 }
 drain(child.stdout,process.stdout);drain(child.stderr,process.stderr);
 child.on('error',e=>{console.error(e.message);process.exitCode=1;});
 child.on('close',(code,signal)=>{log.end('Game process closed status='+String(code??signal)+'\n');if(code!==0||signal){console.error('NR exited '+(code??signal));process.exitCode=1;}});
}
try{main()}catch(e){console.error(e.message);process.exitCode=1}
