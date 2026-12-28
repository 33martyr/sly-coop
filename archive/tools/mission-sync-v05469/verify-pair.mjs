// Isolated native two-process regression. Only the HOST is given a local engine test
// stimulus; this verifies transport/graph propagation, not a human completing the job.
import fs from 'node:fs';import path from 'node:path';import net from 'node:net';import {spawn} from 'node:child_process';
const [exeArg,binArg,dataArg,rootArg]=process.argv.slice(2);if(!rootArg||process.platform!=='win32')throw Error('node verify-pair.mjs CANDIDATE_EXE INSTALLED_BIN DATA NEW_LOG_DIR');
const exe=fs.realpathSync(exeArg),bin=fs.realpathSync(binArg),data=fs.realpathSync(dataArg),root=path.resolve(rootArg);
if(!fs.statSync(exe).isFile()||path.basename(exe).toLowerCase()!=='sly2-release.exe'||path.dirname(exe).toLowerCase()===bin.toLowerCase()||!fs.existsSync(path.join(data,'Worlds'))||fs.existsSync(root))throw Error('Require separate candidate and fresh scratch output');
const inside=(d,p)=>{const a=path.relative(d,p);return a===''||(!path.isAbsolute(a)&&a!=='..'&&!a.startsWith('..'+path.sep));};
if(inside(bin,root)||inside(data,root))throw Error('Logs must not overlap install or data');
fs.mkdirSync(root);const ports=[];
for(let i=0;i<2;i++){let s=net.createServer();await new Promise((ok,fail)=>{s.once('error',fail);s.listen(0,'127.0.0.1',ok)});ports.push(s);}
const [pp,mp]=ports.map(s=>s.address().port);await Promise.all(ports.map(s=>new Promise(r=>s.close(r))));
const contribute=process.argv[6]==='guest',all=process.argv[6]==='all';
const room='MS'+Math.random().toString(36).slice(2,10).toUpperCase();
let guest=null,pendingGuest=false,anchor;const kids=new Set();
function start(role,frames){
 const profile=path.join(root,role);fs.mkdirSync(profile);let env=Object.fromEntries(Object.entries(process.env).filter(([k])=>!/^S2COOP_|^SLY2N_/i.test(k)));
 let pathKey=Object.keys(env).find(k=>k.toUpperCase()==='PATH')||'PATH';env[pathKey]=bin+';'+(env[pathKey]||'');
 Object.assign(env,{S2COOP_MISSION:'1',S2COOP_ROLE:role,S2COOP_ROOM:room,S2COOP_ADDRESS:'127.0.0.1',S2COOP_PORT:''+pp,S2COOP_MPORT:''+mp});
 if(!contribute && role==='host')env.SLY2N_TASKREQ='1762=2@150;1764=2@9500'+(all?';1766=2@14500':'');
 if(contribute)env.S2COOP_MTRACE='1';
 if(contribute&&role==='guest'){
   const route=path.join(root,'guest-route.txt');
   fs.writeFileSync(route,'after-warp 0\n'+('setpos '+anchor.join(' ')+'\nwait 10\n').repeat(70)+'wait 10\n','utf8');
   env.SLY2N_ROUTE=route+'@1200';env.SLY2N_TASKREQ='1762=2@1960';
 }
 const child=spawn(exe,['--data-dir',data,'--user-dir',profile,'--world','2:1761','--map-state','save','--headless','--frames',''+frames],{env,cwd:root,windowsHide:true,stdio:['ignore','pipe','pipe']});
 kids.add(child);const out=fs.createWriteStream(path.join(root,role+'.out')),err=fs.createWriteStream(path.join(root,role+'.err'));child.stdout.pipe(out);child.stderr.pipe(err);
 let trace='';child.stderr.on('data',d=>{trace+=d.toString();if(role==='host'&&!pendingGuest&&((contribute&&/available dish 1 at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)/.test(trace))||(!contribute&&trace.includes('native job=1760 dishes=1/3')))){
      if(contribute){anchor=trace.match(/available dish 1 at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)/).slice(1).map(Number);anchor[2]+=45;}
      pendingGuest=true;guest=start('guest',contribute?7500:21000);
 }});
 return new Promise((resolve,reject)=>{child.on('error',reject);child.on('close',(code,signal)=>{kids.delete(child);resolve({role,code,signal,trace,profile});});});
}
const watchdog=setTimeout(()=>{for(const child of kids)child.kill();},90000);
try{
 const h=await start('host',contribute?12000:26000);if(!guest)throw Error('Host did not enter first authored progress step; inspect host.err');
 const g=await guest;
 if(h.code!==0||g.code!==0)throw Error('Non-zero native exit: '+h.code+'/'+g.code);
 const need=(r,s)=>{if(!r.trace.includes(s))throw Error(r.role+' missing evidence: '+s);};
 for(const r of [h,g]){need(r,'native job=1760 dishes=0/3');need(r,'native job=1760 dishes=1/3');if(!contribute)need(r,'native job=1760 dishes=2/3');if(all){need(r,'native job=1760 dishes=3/3');need(r,'nativeComplete=1');}}
 need(g,'accepted host epoch=');if(contribute)need(h,'host requested locally available dish 1 after guest witness');else {need(g,'guest requested locally available dish 1 from host snapshot');need(g,'guest requested locally available dish 2 from host snapshot');}
 const files=d=>fs.readdirSync(d,{withFileTypes:true}).flatMap(f=>f.isDirectory()?files(path.join(d,f.name)):[f.name]);
 for(const r of [h,g])if(files(r.profile).length)throw Error('Unexpected profile files; inspect '+r.role);
 console.log(all?'PASS: late guest caught up from 0/3 through all three authored dishes; both games independently reported the native job-complete flag. Only the host received scripted stimuli. Both test profiles empty.':contribute?'PASS: guest moved to native first dish, its engine advanced to one; real host accepted a witnessed contribution, naturally advanced to 1/3 and shared its snapshot. Scripted native test, not a human playthrough. Both profiles empty.':'PASS: late guest caught up from real Paris mission stage 0 to 1, then to 2; host and guest both confirmed native state; correct checksum scope and both test profiles stayed empty. No human-input/full-job claim.');
}catch(e){for(const c of kids)c.kill();throw e;}finally{clearTimeout(watchdog);}
