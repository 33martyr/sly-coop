// Private exact-version source staging. The original SafeHouse checkout,
 // installed game, R8/R9 and baseline object directory remain untouched.
import fs from 'node:fs';import path from 'node:path';import {spawnSync} from 'node:child_process';import {fileURLToPath} from 'node:url';
const here=path.dirname(fileURLToPath(import.meta.url)),repo=path.resolve(here,'../..');
const [s,b,o]=process.argv.slice(2);if(!s||!b||!o||process.platform!=='win32')throw Error('node stage.mjs SAFEHOUSE_SOURCE CMAKE_BUILD NEW_SCRATCH_SUBDIRECTORY');
const src=fs.realpathSync(s),build=fs.realpathSync(b),out=path.resolve(o);
const inside=(d,p)=>{const a=path.relative(d,p);return a===''||(!path.isAbsolute(a)&&a!=='..'&&!a.startsWith('..'+path.sep));};
if(inside(src,out)||inside(build,out)||inside(repo,out)||fs.existsSync(out))throw Error('Need new external scratch directory');
fs.mkdirSync(out);const ns='slycoop::esc05469::';
function patch(file,changes){
 let text=fs.readFileSync(path.join(src,'Sly2-Release',file),'utf8').replaceAll('\r\n','\n');
 for(const [a,z,count=1] of changes){if(text.split(a).length!==count+1)throw Error('Unexpected exact source shape '+file+': '+a);text=text.replaceAll(a,z);}
 const staged=path.join(out,file);fs.writeFileSync(staged,text);return staged;
}
const add=(include)=>['#include "'+include+'"','#include "'+include+'"\n#include "esc_native_hooks.hpp"'];
const units=[
 patch('menu.cpp',[
  add('menu.h'),
  ['PAGE* PpageCur() { return s_menu.depth > 0 ? &s_menu.apage[size_t(s_menu.depth)] : nullptr; }',
   'PAGE* PpageCur() { return s_menu.depth > 0 ? &s_menu.apage[size_t(s_menu.depth)] : nullptr; }\n'
   +'bool FLocalCoopOrdinaryRootPage() { const PAGE* p=PpageCur(); return s_menu.depth==1 && p && p->vaTab==0x2C00E8 && !p->fReplaced; }'],
  ['    SetClockFactor(&g_clock, 0, 0.0f);','    const bool fLocalCoopSoft = '+ns+'on_shown(s_psw,FLocalCoopOrdinaryRootPage());\n    SetClockFactor(&g_clock,0,fLocalCoopSoft ? 1.0f : 0.0f);'],
  ['    s_menu.fShown = false;\n    s_menu.depth = 0;','    s_menu.fShown = false;\n    s_menu.depth = 0;\n    '+ns+'on_closed(s_psw);'],
  ['void PushPage(std::vector<MENUENT> aent, uint32_t vaTab, LO* plo, uint32_t vaAnim)\n{','void PushPage(std::vector<MENUENT> aent, uint32_t vaTab, LO* plo, uint32_t vaAnim)\n{\n    if(s_menu.fShown) '+ns+'before_hard_ui();'],
  ['void ReplacePage(std::vector<MENUENT> aent, uint32_t vaTab)\n{','void ReplacePage(std::vector<MENUENT> aent, uint32_t vaTab)\n{\n    '+ns+'before_hard_ui();'],
  ['void SelectEntry(MENUENT& e)\n{','void SelectEntry(MENUENT& e)\n{\n    if(e.pfnSelect!=0x1B0270) '+ns+'before_hard_ui(); // anything except ordinary Keep Playing'],
  ['void ShowCardMessage(int idMsg, int nAfter)\n{','void ShowCardMessage(int idMsg, int nAfter)\n{\n    '+ns+'before_hard_ui();'],
  ['void InitMenu(SW* psw)\n{','void InitMenu(SW* psw)\n{\n    '+ns+'on_new_world(psw);'],
  ['    PushPage(AentPause(), 0x2C00E8, s_menu.ploDefault, 0x2BFD38);','    '+ns+'begin_root(psw);\n    PushPage(AentPause(), 0x2C00E8, s_menu.ploDefault, 0x2BFD38);'],
  ['void UpdateMenu(SW* psw)\n{\n    s_psw = psw;','void UpdateMenu(SW* psw)\n{\n    s_psw = psw;\n    '+ns+'inspect_root(psw,FLocalCoopOrdinaryRootPage());'],
  ['        OpenRemapPage();','        '+ns+'before_hard_ui();\n        OpenRemapPage();',2]
 ]),
 patch('po.cpp',[add('po.h'),['    for (auto& ppc : s_lpadctl) UpdatePadctl(ppc.get());','    for (auto& ppc : s_lpadctl) UpdatePadctl(ppc.get());\n    '+ns+'after_local_pad(g_psw);']]),
 patch('game.cpp',[
  add('game.h'),
  ['        auto stepSim = [&](int frame) {','        auto stepSim = [&](int frame) {\n        '+ns+'pump('+ns+'PumpPoint::before_step);\n        '+ns+'before_step(psw.get());'],
  ['            UpdateDebugMenu(psw.get());\n            g_clock.tick = TickNow();','            UpdateDebugMenu(psw.get());\n            '+ns+'pump('+ns+'PumpPoint::debug_return);\n            g_clock.tick = TickNow();'],
  ['        openPresence.step(psw.get());','        openPresence.step(psw.get());\n        '+ns+'pump('+ns+'PumpPoint::after_step);']
 ]),
 patch('moviegl.cpp',[add('moviegl.h'),['bool PresentMovieGl(const uint8_t* prgba, int cx, int cy, void* pv)\n{','bool PresentMovieGl(const uint8_t* prgba, int cx, int cy, void* pv)\n{\n    '+ns+'pump('+ns+'PumpPoint::movie);']])
];
const ninja=fs.readFileSync(path.join(build,'build.ninja'),'utf8').replaceAll('\r','').split('\n'),cache=fs.readFileSync(path.join(build,'CMakeCache.txt'),'utf8');
const cc=cache.match(/^CMAKE_CXX_COMPILER:[^=]+=(.+)$/m)?.[1]?.trim();if(!cc)throw Error('Compiler missing');
const q=p=>'"'+p.replaceAll('\\','/')+'"';
function run(exe,args,cwd){const r=spawnSync(exe,args,{cwd,stdio:'inherit',windowsHide:true});if(r.status!==0)throw Error('Failed: '+exe+' ('+r.status+')');}
const replacements=[];
for(const staged of units){
 const file=path.basename(staged),obj=path.join(out,file+'.obj'),rsp=path.join(out,file+'.rsp'),ix=ninja.findIndex(line=>line.startsWith('build runtime/CMakeFiles/Sly2-Release.dir/'+file+'.obj: CXX_COMPILER__'));
 if(ix<0)throw Error('Missing native compile row '+file);
 const props=Object.fromEntries(ninja.slice(ix+1,ix+10).map(z=>z.match(/^  ([A-Z_]+) = (.*)$/)).filter(Boolean).map(m=>[m[1],m[2]]));
 if(!props.DEFINES||!props.FLAGS||!props.INCLUDES)throw Error('Unexpected build manifest '+file);
 fs.writeFileSync(rsp,[props.DEFINES,props.FLAGS,props.INCLUDES,'-I'+q(here),'-c',q(staged),'-o',q(obj)].join('\n'));
 run(cc,['@'+rsp],build);replacements.push('--replace',file+'='+obj);
}
run(process.execPath,[path.join(repo,'tools','build-v05469','link-candidate.mjs'),'--build',build,'--output',path.join(out,'Sly2-Release.exe'),...replacements],out);
console.log('Compiled/linked the exact four source seams; no Runtime bound, no game launch.');

