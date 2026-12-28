#!/usr/bin/env node
// Original isolated stage generator: R10 native roots/controls only.
// Does not compile, launch, overwrite or distribute SafeHouse/game assets.
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import {spawnSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';
const here=path.dirname(fileURLToPath(import.meta.url)),root=path.resolve(here,'../..');
const hash=b=>crypto.createHash('sha256').update(b).digest('hex');
const hfile=p=>hash(fs.readFileSync(p));
function bad(m){throw Error(m)}
function inside(p,c){const r=path.relative(p,c);return r===''||(!path.isAbsolute(r)&&r!=='..'&&!r.startsWith('..'+path.sep))}
function source(p,expected){const b=fs.readFileSync(p);if(expected&&hash(b)!==expected)bad('Pinned hash mismatch: '+path.basename(p));return b}
function once(s,a,b){if(s.split(a).length!==2)bad('Missing/ambiguous stage anchor: '+a.slice(0,90));return s.replace(a,b)}
function region(s,a,b,repl){const x=s.indexOf(a),y=s.indexOf(b,x+1);if(x<0||y<0||s.indexOf(a,x+1)>=0||s.indexOf(b,y+1)>=0)bad('Missing/ambiguous source region');return s.slice(0,x)+repl+s.slice(y)}
const pinned={
 game:'62d2e578c790a01f45ee8c1d61129f94b96eec8ae9ea4a749977e7df7cdb44c6',
 render:'475ed5af94c7a08284f71f4f169e39d749dd11e17cb5437df7471ce58a179875',
 adapter:'278117c354acc6665ee3784b3fd3946f146c2bacee677f91d448e3369461a874',
 pickup:'84d2b149d26c0d5e556cddc62e9c5a21367f94fa874f5d743b35fd8a1b4a2ce2',
 update:'8b45a231e3fad66bae868e4b3514188710fd5e155e9df19cc5a9e2d499cfa577'
};
const cfg=String.raw`
#pragma once
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string_view>
namespace open_sly_combined {
inline std::string_view env(const char* key){const auto* p=std::getenv(key);return p?p:"";}
inline bool room_valid(std::string_view r){
 if(r.size()<4||r.size()>28)return false; // Runtime appends "-BUS"
 for(char c:r)if(!(c>='a'&&c<='z')&&!(c>='A'&&c<='Z')&&!(c>='0'&&c<='9')&&c!='-')return false;
 return true;
}
inline unsigned port(std::string_view s){
 unsigned v{};const auto r=std::from_chars(s.data(),s.data()+s.size(),v);
 return !s.empty()&&r.ec==std::errc{}&&r.ptr==s.data()+s.size()&&v&&v<=65535?v:0;
}
inline bool allow(){
 const auto reject=[](const char* reason){std::fprintf(stderr,"[R10 single bus] refused: %s\n",reason);return false;};
 for(const char* key:{"S2COOP_PORT","S2COOP_WORLD_PORT","S2COOP_MPORT","S2COOP_OBJECT_PORT"})
  if(!env(key).empty())return reject("legacy sidecar port configured");
 for(const char* key:{"S2COOP_WORLD_SYNC","S2COOP_MISSION","S2COOP_OBJECT_SYNC","S2COOP_MOTOR_CONTACTS",
                     "S2COOP_MOTOR_LAN","S2COOP_WORLD_LAN","S2COOP_MISSION_LAN","S2COOP_OBJECT_LAN",
                     "S2COOP_MOTOR_RECONCILE","S2COOP_CLIP_PROBE"})
  if(env(key)=="1")return reject("unsupported independent/experimental feature enabled");
 const auto role=env("S2COOP_ROLE");
 const auto p=env("S2COOP_MOTOR_PORT");
 if(role.empty()||role=="off")return p.empty()?true:reject("offline has a configured Bus port");
 if((role!="host"&&role!="guest")||!room_valid(env("S2COOP_ROOM")))return reject("role/room invalid");
 if(!env("S2COOP_ADDRESS").empty()&&env("S2COOP_ADDRESS")!="127.0.0.1")return reject("loopback only");
 if(!port(p)||port(p)==42642)return reject("explicit usable single Bus port required");
 return true;
}
} // namespace open_sly_combined
`;
function run(){
 const arg={dry:false};for(let i=2;i<process.argv.length;i++){
  const k=process.argv[i];if(k==='--dry-run'){arg.dry=true;continue}
  const v=process.argv[++i];if(!v||!['--r9','--baseline-source','--out','--session-sha','--runtime-sha','--coordinator-sha'].includes(k)||arg[k])bad('Invalid argument '+k);arg[k]=v;
 }
 const r9=fs.realpathSync(arg['--r9']||bad('Supply --r9 STAGED_R9_SYNC_Sly2-Release'));
 const base=fs.realpathSync(arg['--baseline-source']||bad('Supply --baseline-source PINNED_Sly2-Release'));
 const requested=path.resolve(arg['--out']||bad('Supply --out NEW_Sly2-Release_FOLDER'));
 const out=path.join(fs.realpathSync(path.dirname(requested)),path.basename(requested));
 if(inside(r9,out)||inside(base,out)||inside(out,r9)||inside(out,base)||fs.existsSync(out))bad('Use a NEW isolated stage outside R9/baseline');
 if(path.basename(out)!=='Sly2-Release')bad('Stage folder must be named Sly2-Release');
 // Confirm legacy engine TU objects may be reused without old independent hooks.
 source(path.join(base,'pickup.cpp'),pinned.pickup);source(path.join(base,'update.cpp'),pinned.update);
 let game=source(path.join(r9,'game.cpp'),pinned.game).toString('utf8').replace(/\r\n/g,'\n');
 const render=source(path.join(r9,'render.cpp'),pinned.render);
 let adapter=source(path.join(r9,'open-sly-presence/adapter.inc'),pinned.adapter).toString('utf8').replace(/\r\n/g,'\n');
 const coord=path.join(root,'tools/session-runtime-v05469');
 const coordNames=['endpoint.hpp','motor.hpp','native.hpp','native_roots.hpp','reconcile.hpp','runtime.hpp','session.hpp','spawn_plan.hpp','sweep.hpp'];
 const coordFiles=Object.fromEntries(coordNames.map(n=>[n,source(path.join(coord,n))]));
 const coordSha=hash(coordNames.map(n=>n+'\0'+hash(coordFiles[n])+'\n').join(''));
 if(arg['--coordinator-sha']&&arg['--coordinator-sha']!==coordSha)bad('Coordinator complete header set hash changed');
 const session=coordFiles['session.hpp'],runtime=coordFiles['runtime.hpp'];
 if(arg['--session-sha']&&arg['--session-sha']!==hash(session))bad('Coordinator session hash changed');
 if(arg['--runtime-sha']&&arg['--runtime-sha']!==hash(runtime))bad('Coordinator runtime hash changed');
 if(!arg.dry&&!/^[a-f0-9]{64}$/.test(arg['--coordinator-sha']||''))bad('Freeze coordinator complete header set SHA-256 before real staging');
 for(const a of ['void pump()','bool admitted()','void step(SW* sw','render_self()','context()'])if(!runtime.toString().includes(a))bad('Runtime hook missing: '+a);
 if(runtime.toString().includes('private_motor_endpoint')&&!runtime.toString().includes('endpoint.hpp')&&!session.toString().includes('endpoint.hpp'))
  bad('Coordinator runtime missing explicit endpoint include');
 // Keep game/renderer exact R9 visual source apart from scoped bus wiring.
 game=once(game,'#include "open-sly-motor/runtime.hpp"\n#include "open-sly-clues/api.hpp"\n#include "open-sly-mission/session.hpp"','#include "session-runtime-v05469/runtime.hpp"');
 game=once(game,'    struct CombinedWorldLease { ~CombinedWorldLease(){OpenSlyWorldSyncReset();} } combinedWorldLease;\n','');
 game=once(game,'    slycoop::mission05469::Session missionRoom;\n','');
 game=once(game,'        openMotor.step(psw.get(), g_clock.dt, OpenSlyWorldSyncHostContact);\n        missionRoom.step(psw.get());','        openMotor.step(psw.get(), g_clock.dt);');
 game=once(game,'    for (int frame = 0; go.cframe < 0 || frame < go.cframe;)\n    {','    for (int frame = 0; go.cframe < 0 || frame < go.cframe;)\n    {\n        openMotor.pump(); // one Bus owner, even when accumulator has zero sim steps');
 game=once(game,'        auto stepSim = [&](int frame) {','        auto stepSim = [&](int frame) {\n        openMotor.pump(); // heartbeat before menu/debug/cutscene early returns');
 // Render-only view chooses the single Motor/Bus roster. No fallback/Room construction.
 adapter=once(adapter,'    using Room = slycoop::bridge::PresenceRoom;\n    std::unique_ptr<Room> room_;\n','');
 adapter=once(adapter,'    bool motorRequested_{!open_sly_combined::env("S2COOP_MOTOR_PORT").empty()};\n','');
 adapter=once(adapter,'        if(motorRequested_) {\n            if(!motor_ || !(self=motor_->render_self())) return 0;\n            n=motor_->peers(world,markers);\n        } else n=room_ ? room_->markers(markers):0;','        if(!motor_ || !(self=motor_->render_self())) return 0;\n        n=motor_->peers(world,markers);');
 adapter=region(adapter,'    bool was_connected_{};\n','    void captureAvatars(',String.raw`    int sampled_world_=-1;
public:
    explicit Session(const slycoop::motor05469::Runtime* motor=nullptr):motor_(motor){}
    void step(SW* world){
        sampled_world_=-1;
        if(motor_&&world&&!g_transition.fPending&&g_transition.iwrecCur>=0)
            sampled_world_=g_transition.iwrecCur;
    }
`);
 adapter=once(adapter,'const auto self=motorRequested_&&motor_?motor_->render_self():std::nullopt;','const auto self=motor_?motor_->render_self():std::nullopt;');
 adapter=once(adapter,'if(!room_ || sampled_world_<0','if(!motor_ || sampled_world_<0');
 if(/OpenSlyWorldSync|open-sly-clues|open-sly-mission|missionRoom|open-sly-motor/.test(game)||/PresenceRoom|room_|motorRequested_|cfg\.role/.test(adapter))bad('Independent socket references remain');
 // Keep only engine pose conversions from project-owned game_bridge.cpp. The
 // former PresenceRoom implementation will not be linked into this image.
 const bridge=source(path.join(root,'src/game_bridge.cpp')).toString('utf8').replace(/\r\n/g,'\n');
 const mm=bridge.slice(bridge.indexOf('std::optional<std::int32_t> mm('),bridge.indexOf('bool fresh('));
 const codec=bridge.slice(bridge.indexOf('std::optional<state::Pose> to_wire('),bridge.indexOf('struct PresenceRoom::Impl'));
 if(!mm.includes('bool valid_scale')||!codec.includes('from_wire')||codec.includes('PresenceRoom'))bad('Unexpected project pose codec source');
 const pure='#include "game_bridge.hpp"\n#include <cmath>\n#include <limits>\n#include <numbers>\nnamespace slycoop::bridge {\nnamespace {\nconstexpr double tau=2.0*std::numbers::pi_v<double>;\n'+mm+'}\n'+codec+'}\n';
 const files={
  'game.cpp':game,'render.cpp':render,'open-sly-presence/adapter.inc':adapter,'open-sly-combined/config.hpp':cfg,
  'session-runtime-v05469/session.hpp':session,'session-runtime-v05469/runtime.hpp':runtime,
  'session-runtime-v05469/pose_codec.cpp':pure,
  'session-runtime-v05469/coop_state.cpp':source(path.join(root,'src/coop_state.cpp')),
  'shared-include/game_bridge.hpp':source(path.join(root,'include/game_bridge.hpp')),
  'shared-include/coop_state.hpp':source(path.join(root,'include/coop_state.hpp'))
 };
 for(const name of coordNames)files['session-runtime-v05469/'+name]=coordFiles[name];
 for(const name of ['session_bus.hpp','tcp_bus.hpp','native_root_bus.hpp'])
  files['session-bus-v05469/'+name]=source(path.join(root,'tools/session-bus-v05469',name));
 for(const name of ['motion.hpp','native_clip.hpp','placement_audit.hpp','skin.hpp','visual_adapter.hpp'])
  files['avatar-v05469/'+name]=source(path.join(r9,'avatar-v05469',name));
 console.log((arg.dry?'DRY RUN: ':'')+'single-Bus stage; verified R9 game/render + pristine baseline pickup/update. Files '+Object.keys(files).length+' + extension.');
 console.log('Coordinator set SHA '+coordSha+'; session SHA '+hash(session)+' runtime SHA '+hash(runtime));
 if(arg.dry)return;
 fs.mkdirSync(out);
 // Exact project transport extension, generated once directly into its stage.
 const t=spawnSync(process.execPath,[path.join(root,'tools/session-bus-v05469/stage-transport.mjs'),path.join(out,'session-bus-v05469')],{stdio:'inherit',windowsHide:true});
 if(t.status!==0)bad('Transport stage failed');
 for(const [rel,b] of Object.entries(files)){const p=path.join(out,rel);fs.mkdirSync(path.dirname(p),{recursive:true});fs.writeFileSync(p,b,{flag:'wx'})}
 for(const name of ['net_transport.hpp','net_transport.cpp'])files['session-bus-v05469/'+name]=fs.readFileSync(path.join(out,'session-bus-v05469',name));
 const manifest={coordinatorSha:coordSha,target:'SafeHouse 0.5.469',upstream:'41f2b459de3a3154715b363acc5fa35119e57ddb',kind:'R10 single bus roots/control only',pinned,files:Object.fromEntries(Object.entries(files).map(([k,b])=>[k,hash(b)])),legacySockets:'removed, pose codec only; pristine pickup/update retained from baseline'};
 fs.writeFileSync(path.join(out,'stage-manifest.json'),JSON.stringify(manifest,null,2),{flag:'wx'});
 console.log('Isolated source stage generated. No game compiled/launched.');
}
try{run()}catch(e){console.error(e.message);process.exitCode=1}
