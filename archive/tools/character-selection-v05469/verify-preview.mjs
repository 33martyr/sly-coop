// Isolated sequential game integration tests. No process in an existing user session
// is stopped, and no existing profile is opened. Do not run during another playtest.
import fs from 'node:fs';import path from 'node:path';import {spawn,spawnSync} from 'node:child_process';
const [ep,bp,dp,rp,...choices]=process.argv.slice(2);
if(!rp||process.platform!=='win32')throw Error('node verify-preview.mjs CANDIDATE_EXE SAFEHOUSE_BIN GAME_DATA NEW_SCRATCH_LOGDIR [list 4 ...]');
const exe=fs.realpathSync(ep),bin=fs.realpathSync(bp),data=fs.realpathSync(dp),root=path.resolve(rp);
if(!fs.statSync(exe).isFile()||path.basename(exe).toLowerCase()!=='sly2-release.exe'||path.dirname(exe).toLowerCase()===bin.toLowerCase()||!fs.existsSync(path.join(data,'Worlds'))||fs.existsSync(root))throw Error('Require separate candidate and fresh scratch output');
const inside=(d,p)=>{const a=path.relative(d,p);return a===''||(!path.isAbsolute(a)&&a!=='..'&&!a.startsWith('..'+path.sep));};
if(inside(bin,root)||inside(data,root)||inside(root,exe))throw Error('Logs must not overlap install/data/candidate');
const items=choices.length?choices:['list','4'];
for(const id of items)if(id!=='list'&&(!/^[1-9][0-9]{0,2}$/.test(id)||!(Number(id)<=7||Number(id)>=256&&Number(id)<=286)))throw Error('Invalid selector ID: '+id);
if(new Set(items).size!==items.length)throw Error('Duplicate test selectors');
function ensureIdle(){let r=spawnSync('tasklist.exe',['/FI','IMAGENAME eq Sly2-Release.exe','/NH','/FO','CSV'],{encoding:'utf8',windowsHide:true});if(r.status!==0||/Sly2-Release\.exe/i.test(r.stdout))throw Error('Existing Sly2 process or inventory failed; wait for its owner to finish.');}
ensureIdle();fs.mkdirSync(root);
for(const id of items){
 ensureIdle();
 const profile=path.join(root,'profile-'+id);fs.mkdirSync(profile);let env=Object.fromEntries(Object.entries(process.env).filter(([k])=>!/^S2COOP_|^SLY2N_/i.test(k)));
 let pathKey=Object.keys(env).find(k=>k.toUpperCase()==='PATH')||'PATH';env[pathKey]=bin+';'+(env[pathKey]||'');
 Object.assign(env,{S2COOP_ROLE:'off',S2COOP_LOCAL_SELECTION:'1',S2COOP_LOCAL_CHARACTER:id,SLY2N_PCOPT:'debugkeys=1'});
 const child=spawn(exe,['--data-dir',data,'--user-dir',profile,'--world','2','--map-state','save','--headless','--frames',id==='list'?'1800':'14000'],{env,cwd:root,windowsHide:true,stdio:['ignore','pipe','pipe']});
 let out='',err='';child.stdout.on('data',d=>out+=d.toString());child.stderr.on('data',d=>err+=d.toString());
 const watchdog=setTimeout(()=>child.kill(),45000);
 const code=await new Promise((ok,fail)=>{child.on('close',ok);child.on('error',fail);}).finally(()=>clearTimeout(watchdog));
 fs.writeFileSync(path.join(root,id+'.out.log'),out);fs.writeFileSync(path.join(root,id+'.err.log'),err);
 if(code!==0)throw Error('Unexpected game exit '+code+' for '+id);
 const files=d=>fs.readdirSync(d,{withFileTypes:true}).flatMap(f=>f.isDirectory()?files(path.join(d,f.name)):[f.name]);
 if(files(profile).length)throw Error('Unexpected test profile file(s): '+id);
 if(id==='list'){
    const rows=[...err.matchAll(/\[S2SEL catalogue\].*/g)].map(m=>m[0]);fs.writeFileSync(path.join(root,'catalog.txt'),rows.join('\n')+'\n');
    if(rows.length!==38)throw Error('Expected 38 actual native catalog rows, got '+rows.length);
    console.log('PASS 38 actual native catalog rows. This checks presence metadata, not every model or moveset.');
 }else{
    const hit=err.match(new RegExp('\\[S2SEL applied\\] '+id+' .*'));
    if(!hit)throw Error('Native selection was not confirmed for '+id+'; see isolated logs');
    console.log('PASS '+hit[0]+'; profile empty; headless confirmation only.');
 }
}
