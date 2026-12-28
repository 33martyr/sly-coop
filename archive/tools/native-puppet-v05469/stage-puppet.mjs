#!/usr/bin/env node
// Independent, source-only overlay atop the immutable manifest-verified R10 single SessionBus stage.
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import { fileURLToPath } from 'node:url';
const here=path.dirname(fileURLToPath(import.meta.url));
const hash=b=>crypto.createHash('sha256').update(b).digest('hex');
const fail=m=>{throw Error(m)};
const norm=b=>b.toString('utf8').replace(/\r\n/g,'\n');
function contains(base,child){const r=path.relative(base,child);return r===''||(!path.isAbsolute(r)&&r!=='..'&&!r.startsWith('..'+path.sep))}
function once(s,a,b){if(s.split(a).length!==2)fail('Missing/ambiguous pinned source anchor: '+a.slice(0,100));return s.replace(a,b)}
function read(){
 const arg={}; for(let i=2;i<process.argv.length;i++){const k=process.argv[i],v=process.argv[++i];if(!['--r10','--out'].includes(k)||!v||arg[k])fail('Use --r10 and --out');arg[k]=v}
 const base=fs.realpathSync(arg['--r10']||fail('Missing --r10'));
 const dest=path.resolve(arg['--out']||fail('Missing --out'));
 const out=path.join(fs.realpathSync(path.dirname(dest)),path.basename(dest));
 if(path.basename(out)!=='Sly2-Release'||fs.existsSync(out)||contains(base,out)||contains(out,base))fail('New independent Sly2-Release only');
 const manifest=JSON.parse(fs.readFileSync(path.join(base,'stage-manifest.json')));
 if(manifest.target!=='SafeHouse 0.5.469'||manifest.kind!=='R10 single bus roots/control only'||manifest.upstream!=='41f2b459de3a3154715b363acc5fa35119e57ddb')fail('Not the pinned R10 stage');
 const files={}; for(const [rel,sha] of Object.entries(manifest.files)){
    const src=path.resolve(base,rel);if(!contains(base,src)||!contains(out,path.resolve(out,rel))||!/^\w[\w/.-]*$/.test(rel)||rel.includes('..'))fail('Unsafe relative path: '+rel);
    const b=fs.readFileSync(src);if(hash(b)!==sha)fail('Base manifest mismatch '+rel);files[rel]=b;
 }
 const runtime=norm(files['session-runtime-v05469/runtime.hpp']);for(const api of ['puppet_root(','canonical_body(','host_tick()','visual_tick()','context()'])if(!runtime.includes(api))fail('Missing finalized runtime seam '+api);
 let clip=norm(files['avatar-v05469/native_clip.hpp']);
 clip=once(clip,'    bool valid() const {return valid_;}',String.raw`    bool valid() const {return valid_;}
    // Opt-in detached puppet's frame-local read-only clip sample: no native state is applied.
    bool relative_matrix(const XF& xf,glm::mat4& out) {
        if(!valid_)return false;
        if(auto v=rel(&xf)){out=*v;return true;}
        return false;
    }`);
 files['avatar-v05469/native_clip.hpp']=clip;
 for(const name of ['peer_lifecycle.hpp','native_puppet.hpp','native_pose_math.hpp','puppet_stage.hpp']) {
    let body=norm(fs.readFileSync(path.join(here,name))).replace(/^\uFEFF/,'');
    body=body.replaceAll('#include "skin.hpp"','#include "../avatar-v05469/skin.hpp"').replaceAll('#include "native_clip.hpp"','#include "../avatar-v05469/native_clip.hpp"').replaceAll('#include "session_bus.hpp"','#include "../session-bus-v05469/session_bus.hpp"');
    files['native-puppet-v05469/'+name]=body;
 }
 let adapter=norm(files['open-sly-presence/adapter.inc']);
 adapter=once(adapter,'#include "avatar-v05469/visual_adapter.hpp"','#include "avatar-v05469/visual_adapter.hpp"\n#include "native-puppet-v05469/puppet_stage.hpp"');
 adapter=once(adapter,'    slycoop::avatar05469::VisualStage avatars_;','    slycoop::avatar05469::VisualStage avatars_;\n    slycoop::puppet05469::Stage puppet_;');
 adapter=once(adapter,'    void captureAvatars(SW* world,const SCENE& scene,const std::vector<ALO*>& alos) {',String.raw`    void puppetPrune(SW* world){puppet_.prune(world,motor_?motor_->context():nullptr);}
    void puppetRetireWorld(SW* old){if(puppet_.enabled())puppet_.retire_world(old);}
    const slycoop::puppet05469::Roster& puppetRoster()const{return puppet_.roster();}
    void captureAvatars(SW* world,const SCENE& scene,const std::vector<ALO*>& alos) {`);
 adapter=once(adapter,'        avatars_.update(world,scene,alos,markers,count,self?unsigned(*self):255u);',String.raw`        if(puppet_.enabled()) {
            using namespace slycoop::puppet05469;
            const auto* ctx=motor_?motor_->context():nullptr;
            std::vector<VisualSample> samples;
            if(ctx&&self&&motor_&&ctx->self&&ctx->self.slot==*self) {
                const auto tick=motor_->visual_tick();
                for(std::size_t k=0;k<count&&tick;++k) {
                    const auto id=markers[k].peer;
                    if(id>=ctx->peers.size()||id==*self)continue;
                    const auto raw=motor_->puppet_root(id);
                    if(!raw||raw->generation!=ctx->peers[id].identity.generation)continue;
                    const auto pose=slycoop::bridge::from_wire(raw->pose);
                    const auto action=pose?slycoop::avatar05469::read_action(pose->animation):std::nullopt;
                    if(!pose||!action||action->hero!=Hero::sly)continue;
                    VisualSample v;v.source=ctx->peers[id].identity;v.sample=raw->sample;v.host_tick=tick;
                    v.root={{float(pose->x),float(pose->y),float(pose->z)},float(pose->yaw_radians)};v.motion=action->motion;
                    const auto body=motor_->canonical_body(id);
                    const auto hostTick=motor_->host_tick();
                    if(*self==0&&body&&hostTick&&hostTick==tick) {
                        v.canonical=RootSample{hostTick,hostTick,body->foot.x,body->foot.y,body->foot.z+body->originHeight,
                                               body->yaw,body->originHeight,body->grounded,true};
                    }
                    // Exclusion is deliberately OFF until the independent native terrain query excludes its
                    // own candidate ALO. No native collision is armed via this source stage yet.
                    v.self_sweep_excluded=false;
                    samples.push_back(v);
                }
            }
            puppet_.update(world,scene,alos,ctx,samples);return;
        }
        avatars_.update(world,scene,alos,markers,count,self?unsigned(*self):255u);`);
 adapter=once(adapter,'        if (allow) {\n            slycoop::avatar05469::VisualStage::ScopedDraw draw(avatars_);',String.raw`        if(allow&&puppet_.enabled()) {
            const auto& entries=puppet_.entries();
            struct Draw {explicit Draw(const std::vector<SCENEGLOBSET>& s){OpenAvatarSetEntries(s.empty()?nullptr:&s);}~Draw(){OpenAvatarSetEntries(nullptr);}} draw(entries);
            RenderScene(scene,cam,opts);return;
        }
        if (allow) {
            slycoop::avatar05469::VisualStage::ScopedDraw draw(avatars_);`);
 files['open-sly-presence/adapter.inc']=adapter;
 let game=norm(files['game.cpp']);
 game=once(game,'            stall::Phase("world load");\n            psw = PswUpdateTransition(std::move(psw));','            stall::Phase("world load");\n            openPresence.puppetRetireWorld(psw.get()); // detach before engine destroys old SW\n            psw = PswUpdateTransition(std::move(psw));');
 game=once(game,'    UnloadWorld(psw, false);','    openPresence.puppetRetireWorld(psw.get());\n    UnloadWorld(psw, false);');
 game=once(game,'        openMotor.pump(); // one Bus owner, even when accumulator has zero sim steps','        openMotor.pump(); // one Bus owner, even when accumulator has zero sim steps\n        openPresence.puppetPrune(psw.get());');
 game=once(game,'        openMotor.step(psw.get(), g_clock.dt);','        openMotor.step(psw.get(), g_clock.dt);\n        openPresence.puppetPrune(psw.get());');
 files['game.cpp']=game;
 fs.mkdirSync(out);for(const [rel,b] of Object.entries(files)){const p=path.join(out,rel);fs.mkdirSync(path.dirname(p),{recursive:true});fs.writeFileSync(p,b,{flag:'wx'})}
 fs.writeFileSync(path.join(out,'stage-manifest.json'),JSON.stringify({target:manifest.target,upstream:manifest.upstream,kind:'R10 isolated native-neutral puppet visual-only',parentManifest:hash(fs.readFileSync(path.join(base,'stage-manifest.json'))),files:Object.fromEntries(Object.entries(files).map(([k,b])=>[k,hash(b)])),optin:'S2COOP_NATIVE_PUPPET=1. Contact QA capability remains disabled.'},null,2),{flag:'wx'});
 console.log('Manifest-verified isolated native neutral stage created; no build/game launch; production unchanged.');
}
try{read()}catch(e){console.error(e.message);process.exitCode=1;}
