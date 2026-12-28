#!/usr/bin/env node
// Original composition script: reads existing isolated local source stages, never edits them.
// Creates a fresh private stage; does not launch/modify/install a game or fetch assets.
import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {createHash} from 'node:crypto';
import {spawnSync} from 'node:child_process';
const here=path.dirname(fileURLToPath(import.meta.url)), tools=path.dirname(here);
const sum=s=>createHash('sha256').update(s).digest('hex');
const plain=p=>{const s=fs.lstatSync(p);if(!s.isFile()||s.isSymbolicLink()||s.nlink!==1)throw Error('Not a plain independent file: '+p);return fs.readFileSync(p);};
const norm=b=>b.toString('utf8').replace(/\r\n/g,'\n');
const actorPins={
 'game.cpp':'da73c2a96360af1707ce03f89231fb498e7c67490696313772f35407bb59b509',
 'render.cpp':'475ed5af94c7a08284f71f4f169e39d749dd11e17cb5437df7471ce58a179875',
 'open-sly-presence/adapter.inc':'637fdab5183a17b80e49ad7dd6b3552400195dc3d26df384f5e89c99f7e2ed40',
 'avatar-v05469/visual_adapter.hpp':'82e0a2ed057e8b2a55e22eaad7d51292bf5ebeec5f46d9c63492929b3dd77072',
 'avatar-v05469/skin.hpp':'42268b04688d1a57cab35daa7d4d60b48cb9e82dfa242b8b233d4690655dc0ff',
 'avatar-v05469/motion.hpp':'4d243b4335dbb38ae8693e162359138c6ec2a7449409c5584c318f081cff48e1'
};
function once(s,from,to){
 if(s.split(from).length!==2)throw Error('Missing/ambiguous merge anchor: '+from.slice(0,100));
 return s.replace(from,()=>to);
}
function inside(parent,child){const r=path.relative(parent,child);return r===''||(!path.isAbsolute(r)&&r!=='..'&&!r.startsWith('..'+path.sep));}
function main(){
 if(process.argv.length!==5)throw Error('Usage: node stage.mjs BASELINE_SOURCE_ROOT ACTOR_SOURCE_FOLDER NEW_PRIVATE_STAGE_ROOT');
 const base=fs.realpathSync(process.argv[2]),actor=fs.realpathSync(process.argv[3]),target=path.resolve(process.argv[4]);
 if(fs.existsSync(target)||[base,actor,tools].some(p=>inside(p,target)))throw Error('Stage must be a NEW path outside original sources/tools.');
 const parent=fs.realpathSync(path.dirname(target));if(path.resolve(parent,path.basename(target))!==target)throw Error('Stage parent redirected');
 const src=path.join(target,'Sly2-Release'), files=new Map();
 for(const [name,digest] of Object.entries(actorPins)){
   const content=norm(plain(path.join(actor,name)));
   if(sum(content)!==digest)throw Error('Actor-stage source mismatch: '+name);
   files.set(name,content);
 }
 // Pristine pickup/update; their independent patcher checks exact official tag digests.
 for(const name of ['pickup.cpp','update.cpp'])files.set(name,norm(plain(path.join(base,'Sly2-Release',name))));
 for(const [from,to,names] of [
  ['mission-sync-v05469','open-sly-mission',['mission.hpp','native.hpp','session.hpp']],
  ['player-control-v05469','open-sly-motor',['runtime.hpp','native.hpp','session.hpp','sweep.hpp','motor.hpp','endpoint.hpp','reconcile.hpp']]
 ])for(const name of names)files.set(to+'/'+name,norm(plain(path.join(tools,from,name))));
 files.set('open-sly-combined/config.hpp',norm(plain(path.join(here,'config.hpp'))));
 let game=files.get('game.cpp'), adapter=files.get('open-sly-presence/adapter.inc'), visual=files.get('avatar-v05469/visual_adapter.hpp');
 // Include the motor before the presence adapter because Session now accepts its owned roster.
 game=once(game,'#include "open-sly-presence/adapter.inc"',[
 '#include "open-sly-combined/config.hpp"',
 '#include "open-sly-motor/runtime.hpp"',
 '#include "open-sly-clues/api.hpp"',
 '#include "open-sly-mission/session.hpp"',
 '#include "open-sly-presence/adapter.inc"'].join('\n'));
 // The world owner is currently process-wide. The small lease resets it at game exit;
 // all other sessions close by ordinary C++ scope destruction.
 game=once(game,'    open_sly_presence::Session openPresence;',[
 '    if (!open_sly_combined::allow()) return 2;',
 '    struct CombinedWorldLease { ~CombinedWorldLease(){OpenSlyWorldSyncReset();} } combinedWorldLease;',
 '    slycoop::motor05469::Runtime openMotor;',
 '    open_sly_presence::Session openPresence(&openMotor);',
 '    slycoop::mission05469::Session missionRoom;'].join('\n'));
 game=once(game,'        openPresence.step(psw.get());',[
 '        openPresence.step(psw.get());',
 '        openMotor.step(psw.get(), g_clock.dt, OpenSlyWorldSyncHostContact);',
 '        missionRoom.step(psw.get());'].join('\n'));
 // Motor roster is exclusive whenever configured, even if its own socket fails.
 // A stale/empty motor result hides remote players, rather than borrowing a separate identity domain.
 adapter=once(adapter,'    slycoop::avatar05469::VisualStage avatars_;',[
 '    slycoop::avatar05469::VisualStage avatars_;',
 '    const slycoop::motor05469::Runtime* motor_{};',
 '    bool motorRequested_{!open_sly_combined::env("S2COOP_MOTOR_PORT").empty()};',
 '    std::size_t renderMarkers(SW* world, std::array<slycoop::bridge::Marker,slycoop::state::max_players>& markers) const {',
 '        if (motorRequested_) return motor_ ? motor_->peers(world,markers) : 0;',
 '        return room_ ? room_->markers(markers) : 0;',
 '    }'].join('\n'));
 adapter=once(adapter,'    Session() {','    explicit Session(const slycoop::motor05469::Runtime* motor = nullptr):motor_(motor) {');
 adapter=once(adapter,'        avatars_.update(world,scene,alos,room_.get());',[
 '        std::array<slycoop::bridge::Marker,slycoop::state::max_players> markers{};',
 '        const auto count=renderMarkers(world,markers);',
 '        avatars_.update(world,scene,alos,markers,count);'].join('\n'));
 adapter=once(adapter,'        const auto count=room_->markers(markers);','        const auto count=renderMarkers(g_psw,markers);');
 // Render input is an explicit roster array, never a transport/session object.
 visual=once(visual,'                const slycoop::bridge::PresenceRoom* room) {',
  '                const std::array<slycoop::bridge::Marker,slycoop::state::max_players>& markers, std::size_t n) {');
 visual=once(visual,'        if (!room || !world || g_transition.fPending) { reset(0,nullptr,Hero::sly); return; }',
  '        if (!world || g_transition.fPending || n>markers.size()) { reset(0,nullptr,Hero::sly); return; }');
 visual=once(visual,'        std::array<slycoop::bridge::Marker,slycoop::state::max_players> markers{};\n        const auto n=room->markers(markers,now);\n','');
 files.set('game.cpp',game);files.set('open-sly-presence/adapter.inc',adapter);files.set('avatar-v05469/visual_adapter.hpp',visual);
 fs.mkdirSync(target);fs.mkdirSync(src);
 for(const [name,content] of files){const dst=path.join(src,name);fs.mkdirSync(path.dirname(dst),{recursive:true});fs.writeFileSync(dst,content,{flag:'wx'});}
 const result=spawnSync(process.execPath,[path.join(tools,'world-sync-v05469','patch.mjs'),'--apply',target],{stdio:'inherit'});
 if(result.error||result.status!==0)throw Error('World patch failed; leave isolated stage for inspection');
 const manifest={schema:1,files:{}};
 function walk(p){for(const x of fs.readdirSync(p,{withFileTypes:true})){const full=path.join(p,x.name);if(x.isDirectory())walk(full);else if(x.isFile())manifest.files[path.relative(src,full).replaceAll('\\','/')]=sum(plain(full));else throw Error('Unexpected nonfile stage output');}}
 walk(src);fs.writeFileSync(path.join(target,'stage-manifest.json'),JSON.stringify(manifest,null,2)+'\n',{flag:'wx'});
 console.log('Combined private stage created; compile game.cpp, render.cpp, pickup.cpp, update.cpp. Source file manifest recorded.');
}
try{main()}catch(e){console.error(e.message);process.exitCode=1}
