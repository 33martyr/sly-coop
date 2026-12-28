#!/usr/bin/env node
// Unified R11 stage generator: R10 single SessionBus + Native Puppet + Esc soft-pause + F4 Room UI.
// Does not modify R9, R10, baseline SafeHouse source, installed game, or saves.
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const repo = path.resolve(here, '../..');
const hash = b => crypto.createHash('sha256').update(b).digest('hex');
const norm = b => b.toString('utf8').replace(/^\uFEFF/, '').replace(/\r\n/g, '\n');
function fail(m) { throw Error(m); }
function inside(p, c) {
    const r = path.relative(p, c);
    return r === '' || (!path.isAbsolute(r) && r !== '..' && !r.startsWith('..' + path.sep));
}
function once(s, a, b, count = 1, label = '') {
    const parts = s.split(a);
    if (parts.length !== count + 1) {
        fail(`Missing/ambiguous anchor${label ? ' (' + label + ')' : ''}: expected ${count}, found ${parts.length - 1}: ${a.slice(0, 90)}`);
    }
    return s.replaceAll(a, b);
}

function run() {
    const arg = { dry: false };
    for (let i = 2; i < process.argv.length; i++) {
        const k = process.argv[i];
        if (k === '--dry-run') { arg.dry = true; continue; }
        const v = process.argv[++i];
        if (!v || !['--r10', '--baseline-source', '--out'].includes(k) || arg[k]) {
            fail('Usage: node stage.mjs --r10 R10_STAGE --baseline-source BASELINE_Sly2_Release --out NEW_Sly2_Release [--dry-run]');
        }
        arg[k] = v;
    }

    const r10 = fs.realpathSync(arg['--r10'] || fail('Supply --r10 R10_STAGE_Sly2-Release'));
    const base = fs.realpathSync(arg['--baseline-source'] || fail('Supply --baseline-source BASELINE_Sly2-Release'));
    const req = path.resolve(arg['--out'] || fail('Supply --out NEW_Sly2-Release'));
    const out = path.join(fs.realpathSync(path.dirname(req)), path.basename(req));
    if (path.basename(out) !== 'Sly2-Release') fail('Output directory must be named Sly2-Release');
    if (fs.existsSync(out) || inside(r10, out) || inside(base, out) || inside(out, r10) || inside(out, base)) {
        fail('Use a NEW isolated output directory outside R10 and baseline');
    }

    const r10Manifest = JSON.parse(fs.readFileSync(path.join(r10, 'stage-manifest.json'), 'utf8'));
    if (r10Manifest.target !== 'SafeHouse 0.5.469' ||
        r10Manifest.kind !== 'R10 single bus roots/control only' ||
        r10Manifest.upstream !== '41f2b459de3a3154715b363acc5fa35119e57ddb') {
        fail('Unexpected R10 stage manifest');
    }

    const files = {};
    for (const [rel, sha] of Object.entries(r10Manifest.files)) {
        const src = path.resolve(r10, rel);
        if (!inside(r10, src) || rel.includes('..')) fail('Unsafe R10 path: ' + rel);
        const buf = fs.readFileSync(src);
        if (hash(buf) !== sha) fail('R10 manifest hash mismatch: ' + rel);
        files[rel] = buf;
    }

    // Refresh updated runtime headers and tcp_bus.hpp from repo (dynamic RoomController, lobby channel, BSP1 skeleton sync, RFC1918 LAN opt-in).
    files['session-runtime-v05469/session.hpp'] = fs.readFileSync(path.join(repo, 'tools/session-runtime-v05469/session.hpp'));
    files['session-runtime-v05469/runtime.hpp'] = fs.readFileSync(path.join(repo, 'tools/session-runtime-v05469/runtime.hpp'));
    files['session-runtime-v05469/skeleton_pose.hpp'] = fs.readFileSync(path.join(repo, 'tools/session-runtime-v05469/skeleton_pose.hpp'));
    files['session-bus-v05469/tcp_bus.hpp'] = fs.readFileSync(path.join(repo, 'tools/session-bus-v05469/tcp_bus.hpp'));
    for (const name of ['rules.hpp', 'bus_adapter.hpp']) {
        files['cops-robbers-v05469/' + name] = fs.readFileSync(path.join(repo, 'tools/cops-robbers-v05469', name));
    }
    files['open-sly-combined/config.hpp'] = String.raw`
#pragma once
#include <array>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string_view>
namespace open_sly_combined {
inline std::string_view env(const char* key){const auto* p=std::getenv(key);return p?p:"";}
inline bool room_valid(std::string_view r){
 if(r.size()<4||r.size()>28)return false;
 for(char c:r)if(!(c>='a'&&c<='z')&&!(c>='A'&&c<='Z')&&!(c>='0'&&c<='9')&&c!='-')return false;
 return true;
}
inline unsigned port(std::string_view s){
 unsigned v{};const auto r=std::from_chars(s.data(),s.data()+s.size(),v);
 return !s.empty()&&r.ec==std::errc{}&&r.ptr==s.data()+s.size()&&v&&v<=65535?v:0;
}
inline bool valid_ip(std::string_view ip,bool lan){
 if(ip.empty()||ip=="127.0.0.1")return true;
 if(!lan||ip.size()>15)return false;
 std::array<unsigned,4> v{};
 for(unsigned i=0;i<4;++i){
  const auto dot=ip.find('.');
  if((i==3)!=(dot==std::string_view::npos))return false;
  const auto oct=ip.substr(0,dot);
  if(oct.empty()||oct.size()>3||(oct[0]=='0'&&oct.size()>1))return false;
  const auto r=std::from_chars(oct.data(),oct.data()+oct.size(),v[i]);
  if(r.ec!=std::errc{}||r.ptr!=oct.data()+oct.size()||v[i]>255)return false;
  if(i<3)ip.remove_prefix(dot+1);
 }
 if(v[3]==0||v[3]==255)return false;
 return v[0]==10||(v[0]==172&&v[1]>=16&&v[1]<=31)||(v[0]==192&&v[1]==168);
}
inline bool allow(){
 const auto reject=[](const char* reason){std::fprintf(stderr,"[R11 single bus] refused: %s\n",reason);return false;};
 for(const char* key:{"S2COOP_PORT","S2COOP_WORLD_PORT","S2COOP_MPORT","S2COOP_OBJECT_PORT"})
  if(!env(key).empty())return reject("legacy sidecar port configured");
 for(const char* key:{"S2COOP_WORLD_SYNC","S2COOP_MISSION","S2COOP_OBJECT_SYNC","S2COOP_MOTOR_CONTACTS",
                     "S2COOP_WORLD_LAN","S2COOP_MISSION_LAN","S2COOP_OBJECT_LAN",
                     "S2COOP_MOTOR_RECONCILE","S2COOP_CLIP_PROBE"})
  if(env(key)=="1")return reject("unsupported independent/experimental feature enabled");
 const auto role=env("S2COOP_ROLE");
 const auto p=env("S2COOP_MOTOR_PORT");
 if(role.empty()||role=="off")return p.empty()?true:reject("offline has a configured Bus port");
 if((role!="host"&&role!="guest")||!room_valid(env("S2COOP_ROOM")))return reject("role/room invalid");
 if(!valid_ip(env("S2COOP_ADDRESS"),env("S2COOP_MOTOR_LAN")=="1"))return reject("loopback or explicit RFC1918 LAN IP required");
 if(!port(p)||port(p)==42642)return reject("explicit usable single Bus port required");
 return true;
}
} // namespace open_sly_combined
`;

    // --- 1. Native Puppet overlay (from tools/native-puppet-v05469/stage-puppet.mjs) ---
    let clip = norm(files['avatar-v05469/native_clip.hpp']);
    clip = once(clip, '    bool valid() const {return valid_;}', String.raw`    bool valid() const {return valid_;}
    // Opt-in detached puppet's frame-local read-only clip sample: no native state is applied.
    bool relative_matrix(const XF& xf,glm::mat4& out) {
        if(!valid_)return false;
        if(auto v=rel(&xf)){out=*v;return true;}
        return false;
    }`, 1, 'native_clip.hpp');
    files['avatar-v05469/native_clip.hpp'] = clip;

    for (const name of ['peer_lifecycle.hpp', 'native_puppet.hpp', 'native_pose_math.hpp', 'puppet_stage.hpp']) {
        let body = norm(fs.readFileSync(path.join(repo, 'tools/native-puppet-v05469', name)));
        body = body
            .replaceAll('#include "skin.hpp"', '#include "../avatar-v05469/skin.hpp"')
            .replaceAll('#include "native_clip.hpp"', '#include "../avatar-v05469/native_clip.hpp"')
            .replaceAll('#include "session_bus.hpp"', '#include "../session-bus-v05469/session_bus.hpp"');
        files['native-puppet-v05469/' + name] = body;
    }

    let render = norm(files['render.cpp']);
    render = once(render,
        'void OpenAvatarSetEntries(const std::vector<SCENEGLOBSET>* p) {openAvatarEntries=p;}',
        String.raw`struct OpenTexSelMeta { const BMP* pbmp = nullptr; const CLUT* pclut = nullptr; int kind = 0; };
std::unordered_map<GLuint, OpenTexSelMeta> s_openTexSelMeta;
const CLUT* s_openAtlasColorClut = nullptr;
struct OpenOidBind { int slot = -1; int sourceOid = -1; };
std::unordered_map<int, OpenOidBind> s_openOidBind;
struct OpenSlotTints { std::array<uint32_t, 8> p{}; uint64_t hash = 0; bool any = false; };
std::array<OpenSlotTints, 9> s_openSlots;
struct OpenSlotTex { GLuint tex = 0; uint64_t hash = 0; };
std::unordered_map<uint64_t, OpenSlotTex> s_openSlotTex;
std::unordered_set<uint64_t> s_openDumpedParts;
const bool s_openDumpSlyParts = std::getenv("S2COOP_DUMP_SLY_PARTS") != nullptr;
void OpenAvatarSetEntries(const std::vector<SCENEGLOBSET>* p) {openAvatarEntries=p;}
void OpenAvatarClearCustom() {
    s_openOidBind.clear();
    for (auto& s : s_openSlots) s = OpenSlotTints{};
}
void OpenAvatarSetSlotTints(int slot, const uint32_t tints[8]) {
    if (slot < 0 || slot > 8) return;
    OpenSlotTints st;
    uint64_t h = 14695981039346656037ull;
    for (int i = 0; i < 8; ++i) {
        st.p[i] = tints[i];
        if ((tints[i] >> 24) & 0xFFu) st.any = true;
        h ^= uint64_t(tints[i]);
        h *= 1099511628211ull;
    }
    st.hash = h;
    s_openSlots[slot] = st;
}
void OpenAvatarBindOidSlot(int oid, int slot, int sourceOid) {
    if (slot < 0 || slot > 8 || s_openOidBind.size() >= 256) return;
    s_openOidBind[oid] = OpenOidBind{slot, sourceOid};
}`,
        1, 'render custom helpers');
    render = once(render,
        'GLuint TexFromSel(const TEXSEL& sel)',
        String.raw`int OpenClassifySlyTex(const std::vector<uint8_t>& rgba, int dx, int dy, const CLUT* pclut) {
    if (!((dx == 128 && dy == 64) || (dx == 128 && dy == 128) || (dx == 256 && dy == 128))) return 0;
    const std::string name = SzTextureModName(rgba, dx, dy);
    if (name == "128x64_5e1e8f85b55b48e4.png" || name == "128x64_500f0a39c192bac4.png") return 1; // Cane
    if (name == "128x128_e35f9fc987aa48bc.png" || name == "128x128_bf80e1e56119fa75.png") return 2; // Tail
    if (name == "128x128_ff01edba32066d23.png" || name == "128x128_b757220bd7150aee.png") return 3; // Head / Fur
    if (name == "256x128_c61d9640d9b9b3b2.png") { if (pclut) s_openAtlasColorClut = pclut; return 4; } // Outfit atlas (color)
    if (name == "256x128_b3cc4260cbd751ff.png") return 4; // Outfit atlas (greyscale)
    return 0;
}
void OpenApplyPixelTint(uint8_t& r, uint8_t& g, uint8_t& b, uint32_t packed) {
    const uint32_t s = (packed >> 24) & 0xFFu;
    if (!s) return;
    const float tr = float(packed & 0xFFu);
    const float tg = float((packed >> 8) & 0xFFu);
    const float tb = float((packed >> 16) & 0xFFu);
    const float lum = (0.299f * float(r) + 0.587f * float(g) + 0.114f * float(b)) / 255.0f;
    const float scale = 0.25f + 1.15f * lum;
    const float nr = std::clamp(tr * scale, 0.0f, 255.0f);
    const float ng = std::clamp(tg * scale, 0.0f, 255.0f);
    const float nb = std::clamp(tb * scale, 0.0f, 255.0f);
    const float f = float(s) / 255.0f;
    r = uint8_t(std::clamp(float(r) + (nr - float(r)) * f, 0.0f, 255.0f));
    g = uint8_t(std::clamp(float(g) + (ng - float(g)) * f, 0.0f, 255.0f));
    b = uint8_t(std::clamp(float(b) + (nb - float(b)) * f, 0.0f, 255.0f));
}
GLuint OpenAvatarTintedTex(int slot, GLuint origTex, const OpenSlotTints& st) {
    if (!origTex || origTex == s_texWhite || !st.any || slot < 0 || slot > 8) return origTex;
    auto mit = s_openTexSelMeta.find(origTex);
    if (mit == s_openTexSelMeta.end() || !mit->second.kind || !mit->second.pbmp) return origTex;
    const uint64_t key = (uint64_t(uint32_t(slot)) << 32) | uint64_t(origTex);
    auto cit = s_openSlotTex.find(key);
    if (cit != s_openSlotTex.end() && cit->second.hash == st.hash && cit->second.tex) return cit->second.tex;
    const GLuint oldTex = (cit != s_openSlotTex.end()) ? cit->second.tex : 0;
    auto retireOld = [&]() {
        if (oldTex && oldTex != origTex && oldTex != s_texWhite) {
            s_atexRetired.push_back(oldTex);
            s_mptexMinA.erase(oldTex);
            s_mptexMaxA.erase(oldTex);
        }
    };
    std::vector<uint8_t> rgba; std::string err;
    if (!FDecodeTexture(mit->second.pbmp, mit->second.pclut, rgba, err)) return origTex;
    const int dx = mit->second.pbmp->dx, dy = mit->second.pbmp->dy;
    const int kind = mit->second.kind;
    std::vector<uint8_t> colorRgba;
    if (kind == 4 && s_openAtlasColorClut && mit->second.pclut != s_openAtlasColorClut) {
        std::string cerr;
        if (!FDecodeTexture(mit->second.pbmp, s_openAtlasColorClut, colorRgba, cerr)) colorRgba.clear();
    }
    const bool hasColorRef = colorRgba.size() == rgba.size();
    bool changed = false;
    for (int yb = 0; yb < dy; ++yb) {
        const int y_png = dy - 1 - yb;
        for (int x = 0; x < dx; ++x) {
            const size_t i = (size_t(yb) * size_t(dx) + size_t(x)) * 4;
            if (i + 3 >= rgba.size()) break;
            uint8_t& r = rgba[i];
            uint8_t& g = rgba[i + 1];
            uint8_t& b = rgba[i + 2];
            uint32_t packed = 0;
            if (kind == 1) {
                packed = st.p[3]; // Cane (Part::jacket)
            } else if (kind == 2) {
                packed = st.p[1]; // Tail (Part::pants)
            } else if (kind == 3) {
                if (x >= 56 && x <= 80 && y_png >= 98) continue; // tongue
                if (r < 16 && g < 16 && b < 16) continue;        // black mask/mouth lines
                if (x >= 92 && y_png < 60 && ((st.p[5] >> 24) & 0xFFu)) packed = st.p[5]; // Ears -> Hat/Ears
                else packed = st.p[6]; // Skin/Fur
            } else if (kind == 4) {
                if (x >= 170 && y_png >= 62 && y_png < 96) {
                    packed = st.p[5]; // Hat
                } else if ((x >= 170 && y_png >= 22 && y_png < 62) || (x >= 180 && y_png >= 104)) {
                    packed = st.p[4]; // Gloves
                } else if ((x >= 34 && x < 88 && y_png >= 46 && y_png < 102) || (x < 70 && y_png >= 98)) {
                    packed = st.p[2]; // Boots
                } else if ((x < 54 && y_png >= 50 && y_png < 98) ||
                           (x >= 84 && x < 170 && y_png >= 50 && y_png < 68) ||
                           (x >= 180 && y_png >= 92 && y_png < 106)) {
                    packed = st.p[7]; // Belt / Pouch / Buckle
                } else if (y_png >= 68 && x >= 60 && x < 186) {
                    const uint8_t cr = hasColorRef ? colorRgba[i] : r;
                    const uint8_t cg = hasColorRef ? colorRgba[i + 1] : g;
                    const uint8_t cb = hasColorRef ? colorRgba[i + 2] : b;
                    if (int(cr) > int(cg) + 22 && int(cr) > int(cb) + 22) packed = st.p[7]; // Red thigh straps
                    else packed = st.p[6]; // Leg fur
                } else if (y_png < 54 && !(x < 84 && y_png >= 28)) {
                    packed = st.p[0]; // Shirt
                }
            }
            if ((packed >> 24) & 0xFFu) {
                OpenApplyPixelTint(r, g, b, packed);
                changed = true;
            }
        }
    }
    if (!changed) {
        retireOld();
        s_openSlotTex[key] = OpenSlotTex{origTex, st.hash};
        return origTex;
    }
    if (!s_atexFreed.empty()) {
        ForgetTexHandles(s_atexFreed);
        if (const cane::draw::Packets* pk = PpacketsTex()) pk->deleteTextures(uint32_t(s_atexFreed.size()), s_atexFreed.data());
        else glDeleteTextures(GLsizei(s_atexFreed.size()), s_atexFreed.data());
        s_atexFreed.clear();
    }
    GLuint nt = 0;
    if (const cane::draw::Packets* pk = PpacketsTex()) {
        cane::draw::TextureDesc d;
        d.width = uint32_t(dx), d.height = uint32_t(dy), d.storage = 0, d.pixels = rgba.data();
        nt = pk->createTexture(d);
    } else {
        glGenTextures(1, &nt);
        glBindTexture(GL_TEXTURE_2D, nt);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, dx, dy, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    }
    if (!nt) return origTex;
    retireOld();
    const auto itMin = s_mptexMinA.find(origTex);
    const auto itMax = s_mptexMaxA.find(origTex);
    NoteTexMinAlpha(nt, itMin != s_mptexMinA.end() ? itMin->second : 0, itMax != s_mptexMaxA.end() ? int(itMax->second) : -1);
    s_openSlotTex[key] = OpenSlotTex{nt, st.hash};
    return nt;
}
void OpenAvatarDumpPart(const SCENEGLOBSET* psgs, int iglob, size_t isub, int shdId, GLuint tex, const glm::vec3& posCenter, uint32_t idxCount) {
    if (!s_openDumpSlyParts || !psgs) return;
    auto bit = s_openOidBind.find(psgs->oid);
    if (bit == s_openOidBind.end() || bit->second.sourceOid < 0) return;
    const uint64_t key = (uint64_t(uint32_t(bit->second.sourceOid)) << 40) ^ (uint64_t(uint32_t(iglob)) << 28) ^
                         (uint64_t(isub) << 16) ^ uint64_t(uint32_t(tex));
    if (!s_openDumpedParts.insert(key).second) return;
    auto mit = s_openTexSelMeta.find(tex);
    if (mit == s_openTexSelMeta.end() || !mit->second.pbmp) {
        std::fprintf(stderr, "[SLY-PART] src=%d oid=%d iglob=%d isub=%zu shd=%d tex=%u idx=%u pos=(%.1f,%.1f,%.1f) nometa\n",
                     bit->second.sourceOid, psgs->oid, iglob, isub, shdId, unsigned(tex), idxCount, posCenter.x, posCenter.y, posCenter.z);
        return;
    }
    std::vector<uint8_t> rgba; std::string err;
    if (!FDecodeTexture(mit->second.pbmp, mit->second.pclut, rgba, err)) {
        std::fprintf(stderr, "[SLY-PART] src=%d oid=%d iglob=%d isub=%zu shd=%d tex=%u idx=%u decode-fail=%s\n",
                     bit->second.sourceOid, psgs->oid, iglob, isub, shdId, unsigned(tex), idxCount, err.c_str());
        return;
    }
    const int dx = mit->second.pbmp->dx, dy = mit->second.pbmp->dy;
    const std::string name = SzTextureModName(rgba, dx, dy);
    uint64_t sr = 0, sg = 0, sb = 0, cnt = 0;
    for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
        if (rgba[i + 3] > 8) { sr += rgba[i]; sg += rgba[i + 1]; sb += rgba[i + 2]; ++cnt; }
    }
    const double ar = cnt ? double(sr) / double(cnt) : 0.0;
    const double ag = cnt ? double(sg) / double(cnt) : 0.0;
    const double ab = cnt ? double(sb) / double(cnt) : 0.0;
    std::fprintf(stderr, "[SLY-PART] src=%d oid=%d iglob=%d isub=%zu shd=%d bmp=%d clut=%d kind=%d %dx%d %s idx=%u avg=(%.0f,%.0f,%.0f) pos=(%.1f,%.1f,%.1f)\n",
                 bit->second.sourceOid, psgs->oid, iglob, isub, shdId,
                 mit->second.pbmp->id, mit->second.pclut ? mit->second.pclut->id : -1,
                 mit->second.kind, dx, dy, name.c_str(), idxCount, ar, ag, ab, posCenter.x, posCenter.y, posCenter.z);
    std::fflush(stderr);
}
GLuint TexFromSel(const TEXSEL& sel)`,
        1, 'render tint tex builder');
    render = once(render,
        '    s_mptex[key] = tex;\n    return tex;',
        '    s_mptex[key] = tex;\n    if (tex && tex != s_texWhite) s_openTexSelMeta[tex] = OpenTexSelMeta{sel.pbmp, sel.pclut, fDecoded ? OpenClassifySlyTex(rgba, sel.pbmp->dx, sel.pbmp->dy, sel.pclut) : 0};\n    return tex;',
        1, 'render track tex meta');
    render = once(render,
        '    s_mptex.clear();',
        '    s_mptex.clear();\n    for (const auto& [k, v] : s_openSlotTex) {\n        if (!v.tex || v.tex == s_texWhite) continue;\n        if (s_openTexSelMeta.find(v.tex) != s_openTexSelMeta.end()) continue;\n        s_atexFreed.push_back(v.tex);\n        s_mptexMinA.erase(v.tex);\n        s_mptexMaxA.erase(v.tex);\n    }\n    s_openSlotTex.clear();\n    s_openTexSelMeta.clear();\n    s_openAtlasColorClut = nullptr;\n    s_openDumpedParts.clear();',
        1, 'render clear tex meta');
    render = once(render,
        '                    s_acmd.push_back(base);\n                }\n            }\n        }\n        else if (geom.meshk == MESHK_Indexed',
        '                    if (s_openDumpSlyParts) OpenAvatarDumpPart(rec.psgs, int(rec.iglob), isub, sub.pshd->id, s_astate[base.istate].tex, geom.posCenter, base.count);\n'
        + '                    if (rec.psgs && !s_openOidBind.empty()) {\n'
        + '                        if (const auto bit = s_openOidBind.find(rec.psgs->oid); bit != s_openOidBind.end() && s_openSlots[bit->second.slot].any) {\n'
        + '                            const GLuint origTex = s_astate[base.istate].tex;\n'
        + '                            const GLuint nt = OpenAvatarTintedTex(bit->second.slot, origTex, s_openSlots[bit->second.slot]);\n'
        + '                            if (nt && nt != origTex) { DSTATE stT = s_astate[base.istate]; stT.tex = nt; base.istate = IstateOf(stT); }\n'
        + '                        }\n'
        + '                    }\n'
        + '                    s_acmd.push_back(base);\n                }\n            }\n        }\n        else if (geom.meshk == MESHK_Indexed',
        1, 'render dump part hook');
    files['render.cpp'] = render;

    let adapter = norm(files['open-sly-presence/adapter.inc']);
    adapter = once(adapter,
        '#include "hud.h"',
        '#include "hud.h"\n#include "screenrt.h"\nvoid OpenAvatarClearCustom();\nvoid OpenAvatarSetSlotTints(int slot, const uint32_t tints[8]);\nvoid OpenAvatarBindOidSlot(int oid, int slot, int sourceOid);',
        1, 'adapter tint decls');
    adapter = once(adapter,
        '#include "avatar-v05469/visual_adapter.hpp"',
        '#include "avatar-v05469/visual_adapter.hpp"\n#include "native-puppet-v05469/puppet_stage.hpp"',
        1, 'adapter include');
    adapter = once(adapter,
        '    slycoop::avatar05469::VisualStage avatars_;',
        '    slycoop::avatar05469::VisualStage avatars_;\n    slycoop::puppet05469::Stage puppet_;',
        1, 'adapter field');
    adapter = once(adapter,
        '    void captureAvatars(SW* world,const SCENE& scene,const std::vector<ALO*>& alos) {',
        String.raw`    void puppetPrune(SW* world){puppet_.prune(world,motor_?motor_->context():nullptr);}
    void puppetRetireWorld(SW* old){if(puppet_.enabled())puppet_.retire_world(old);}
    const slycoop::puppet05469::Roster& puppetRoster()const{return puppet_.roster();}
    void captureAvatars(SW* world,const SCENE& scene,const std::vector<ALO*>& alos) {`,
        1, 'adapter captureAvatars');
    adapter = once(adapter,
        '    const slycoop::motor05469::Runtime* motor_{};',
        '    slycoop::motor05469::Runtime* motor_{};',
        1, 'adapter motor field');
    adapter = once(adapter,
        '    explicit Session(const slycoop::motor05469::Runtime* motor=nullptr):motor_(motor){}',
        '    explicit Session(slycoop::motor05469::Runtime* motor=nullptr):motor_(motor){}',
        1, 'adapter ctor');
    adapter = once(adapter,
        '        avatars_.update(world,scene,alos,markers,count,self?unsigned(*self):255u);',
        String.raw`        if(puppet_.enabled()) {
            using namespace slycoop::puppet05469;
            const auto* ctx=motor_?motor_->context():nullptr;
            if(ctx&&self&&motor_&&ctx->self&&ctx->self.slot==*self&&motor_->admitted()) {
                if(auto* local=dynamic_cast<ALO*>(PloPoCurrent(world))) {
                    if(const auto obs=slycoop::avatar05469::observe_local(local)) {
                        if(const auto act=slycoop::avatar05469::read_action(obs->animation);act&&act->hero==slycoop::avatar05469::Hero::sly) {
                            const slycoop::avatar05469::Root localRoot{PosLoWorld(local),obs->yaw};
                            std::vector<SourcePart> src;
                            for(std::size_t si=0;si<scene.aglobset.size()&&si<alos.size();++si) {
                                const auto& se=scene.aglobset[si];auto* sa=alos[si];
                                if(!source_part_under(sa,local)||!se.pglobset)continue;
                                if(std::none_of(src.begin(),src.end(),[&](const auto& q){return q.local==sa;}))src.push_back({sa,&se});
                            }
                            if(auto skel=capture_local_skeleton(local,localRoot,src)) {
                                (void)motor_->publish_local_skeleton(world,std::move(*skel));
                            }
                        }
                    }
                }
            }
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
                    v.skeleton=motor_->peer_skeleton(id);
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
            puppet_.update(world,scene,alos,ctx,samples);
            OpenAvatarClearCustom();
            auto pack_tints=[](const slycoop::custom05469::Appearance& a,uint32_t out[8]){
                for(unsigned i=0;i<8;++i){
                    const auto& t=a.tint[i];
                    out[i]=t.strength?(uint32_t(t.r)|(uint32_t(t.g)<<8)|(uint32_t(t.b)<<16)|(uint32_t(t.strength)<<24)):0u;
                }
            };
            const int localSlot=(self&&*self<8)?int(*self):8;
            if(motor_){
                uint32_t lt[8]{};
                pack_tints(motor_->local_appearance(),lt);
                OpenAvatarSetSlotTints(localSlot,lt);
            }
            if(auto* local=dynamic_cast<ALO*>(PloPoCurrent(world))){
                for(std::size_t si=0;si<scene.aglobset.size()&&si<alos.size();++si){
                    if(source_part_under(alos[si],local))OpenAvatarBindOidSlot(scene.aglobset[si].oid,localSlot,alos[si]->oid);
                }
            }
            if(ctx&&self&&ctx->self&&motor_){
                for(std::size_t pi=0;pi<ctx->peers.size()&&pi<8;++pi){
                    if(pi==*self||!ctx->peers[pi])continue;
                    if(const auto pa=motor_->peer_appearance(static_cast<slycoop::state::PlayerId>(pi))){
                        uint32_t pt[8]{};
                        pack_tints(*pa,pt);
                        OpenAvatarSetSlotTints(int(pi),pt);
                        const auto id=slycoop::puppet05469::Identity::from_bus(ctx->peers[pi].identity);
                        if(const auto* np=puppet_.roster().find(world,id)){
                            std::vector<std::pair<OID,OID>> oids;
                            np->collect_part_oids(oids);
                            for(const auto& [ownOid,srcOid]:oids)OpenAvatarBindOidSlot(ownOid,int(pi),srcOid);
                        }
                    }
                }
            }
            return;
        }
        OpenAvatarClearCustom();
        {
            const int localSlot=(self&&*self<8)?int(*self):8;
            if(motor_){
                uint32_t lt[8]{};
                const auto a=motor_->local_appearance();
                for(unsigned i=0;i<8;++i){
                    const auto& t=a.tint[i];
                    lt[i]=t.strength?(uint32_t(t.r)|(uint32_t(t.g)<<8)|(uint32_t(t.b)<<16)|(uint32_t(t.strength)<<24)):0u;
                }
                OpenAvatarSetSlotTints(localSlot,lt);
            }
            if(auto* local=dynamic_cast<ALO*>(PloPoCurrent(world))){
                for(std::size_t si=0;si<scene.aglobset.size()&&si<alos.size();++si){
                    if(slycoop::puppet05469::source_part_under(alos[si],local))OpenAvatarBindOidSlot(scene.aglobset[si].oid,localSlot,alos[si]->oid);
                }
            }
        }
        avatars_.update(world,scene,alos,markers,count,self?unsigned(*self):255u);`,
        1, 'adapter avatars_.update');
    adapter = once(adapter,
        '        if (allow) {\n            slycoop::avatar05469::VisualStage::ScopedDraw draw(avatars_);',
        String.raw`        if(allow&&puppet_.enabled()) {
            const auto& entries=puppet_.entries();
            struct Draw {explicit Draw(const std::vector<SCENEGLOBSET>& s){OpenAvatarSetEntries(s.empty()?nullptr:&s);}~Draw(){OpenAvatarSetEntries(nullptr);}} draw(entries);
            RenderScene(scene,cam,opts);return;
        }
        if (allow) {
            slycoop::avatar05469::VisualStage::ScopedDraw draw(avatars_);`,
        1, 'adapter render');
    adapter = once(adapter,
        '        avatars_.update(world,scene,alos,markers,count,self?unsigned(*self):255u);\n    }',
        '        avatars_.update(world,scene,alos,markers,count,self?unsigned(*self):255u);\n    }',
        1, 'adapter noop');
    const drawStart = adapter.indexOf('    void draw(const CAMERA& view,int width,int height) {');
    const drawEnd = adapter.indexOf('};\n} // namespace open_sly_presence', drawStart);
    if (drawStart < 0 || drawEnd < 0) fail('Missing adapter draw() region');
    adapter = adapter.slice(0, drawStart) + String.raw`    void draw(const CAMERA& view,int width,int height) {
        if(!motor_ || sampled_world_<0 || g_transition.fPending || sampled_world_!=g_transition.iwrecCur ||
           width<1 || height<1 || g_display.uiScale.x<=0 || g_display.uiScale.y<=0) return;
        const auto cnr=motor_->cnr_snapshot();
        const bool showCnr=cnr.phase!=slycoop::cnr05469::Phase::lobby;
        std::array<slycoop::bridge::Marker,slycoop::state::max_players> markers{};
        const auto count=renderMarkers(g_psw,markers);
        if(!count && !showCnr) return;
        const auto shape=ProjectionForDisplay(glm::radians(view.fovY));
        CAMERA picture=view;
        picture.fovY=glm::degrees(shape.radFovY);
        const auto project=picture.MatWorldToClip(shape.rAspect);
        static const glm::vec4 colours[]={{72,220,255,128},{255,177,71,128},{143,244,105,128},{214,133,255,128},
                                          {255,111,137,128},{105,175,255,128},{238,235,111,128},{111,235,204,128}};
        static constexpr unsigned digits[]={0x2c97,0x73e7,0x73cf,0x5bc9,0x79cf,0x79ef,0x7249,0x7bef};
        bool started=false;
        for(std::size_t k=0;k<count;++k) {
            const auto& m=markers[k];
            const auto clip=project*glm::vec4(float(m.pose.x),float(m.pose.y),float(m.pose.z+110.0),1.0f);
            if(!(clip.w>0 && clip.z>=0 && clip.z<=clip.w && std::abs(clip.x)<=clip.w && std::abs(clip.y)<=clip.w)) continue;
            const float x=320.0f*(1.0f+(clip.x/clip.w-g_display.uiOffset.x)/g_display.uiScale.x);
            const float y=224.0f*(1.0f-(clip.y/clip.w-g_display.uiOffset.y)/g_display.uiScale.y);
            glm::vec4 col=colours[m.peer];
            if(showCnr&&m.peer<slycoop::cnr05469::max_players){
                const auto& cm=cnr.members[m.peer];
                if(cm.jailed)col={155,155,165,128};
                else if(cm.team==slycoop::cnr05469::Team::cops)col={70,175,255,128};
                else if(cm.team==slycoop::cnr05469::Team::robbers)col={255,135,40,128};
            }else if(const auto pa=motor_->peer_appearance(m.peer)){
                const auto& nt=pa->tint[static_cast<unsigned>(slycoop::custom05469::Part::name_label)];
                if(nt.strength)col={float(nt.r),float(nt.g),float(nt.b),128.0f};
            }
            if(!started){g_hud.Begin();started=true;}
            g_hud.FillScreenRect(x-5.0f,y-9.0f,x+5.0f,y+2.0f,{8,12,20,115});
            const glm::vec2 tip[]={{x-4.0f,y+1.0f},{x+4.0f,y+1.0f},{x,y+5.0f}};
            g_hud.FillScreenTris(tip,3,col);
            const unsigned bits=digits[m.peer];
            for(int r=0;r<5;++r) for(int c=0;c<3;++c) if((bits>>(14-3*r-c))&1U) {
                const float px=x-2.7f+1.8f*c, py=y-8.0f+1.8f*r;
                g_hud.FillScreenRect(px,py,px+1.8f,py+1.8f,col);
            }
        }
        if(showCnr){
            if(const auto* font=PfontHud()){
                if(!started){g_hud.Begin();started=true;}
                g_hud.FillScreenRect(185.0f,8.0f,455.0f,48.0f,{6,10,18,118});
                g_hud.FillScreenRect(185.0f,8.0f,455.0f,10.5f,{48,140,220,128});
                const unsigned secs=(cnr.phase==slycoop::cnr05469::Phase::countdown?cnr.countdown_left:cnr.round_left)/slycoop::cnr05469::ticks_per_second;
                const char* pname=cnr.phase==slycoop::cnr05469::Phase::countdown?"COUNTDOWN":
                    cnr.phase==slycoop::cnr05469::Phase::active?"COPS & ROBBERS":
                    cnr.phase==slycoop::cnr05469::Phase::intermission?"ROUND OVER":
                    cnr.phase==slycoop::cnr05469::Phase::finished?"MATCH OVER":"ABORTED";
                char line1[64]{};
                std::snprintf(line1,sizeof(line1),"%s  %u:%02u",pname,secs/60u,secs%60u);
                g_hud.DrawTextBox(*font,nullptr,line1,196.0f-320.0f,(14.0f-224.0f)*1.1f,14.0f,1.0f,1.0f,
                    0.0f,0.0f,0,0,{110,126,128,0},{1,1,1,1},{0,0,0,0},16765200.0f,false);
                std::string role="SPECTATOR";
                if(const auto self=motor_->render_self();self&&*self<slycoop::cnr05469::max_players){
                    const auto& me=cnr.members[*self];
                    if(me.team==slycoop::cnr05469::Team::cops)role="COP";
                    else if(me.team==slycoop::cnr05469::Team::robbers)role=me.jailed?"ROBBER [JAILED]":"ROBBER";
                }
                char line2[80]{};
                std::snprintf(line2,sizeof(line2),"COPS %u - %u ROB  |  %s",unsigned(cnr.cops_score),unsigned(cnr.robbers_score),role.c_str());
                g_hud.DrawTextBox(*font,nullptr,line2,196.0f-320.0f,(30.0f-224.0f)*1.1f,13.0f,1.0f,1.0f,
                    0.0f,0.0f,0,0,{128,112,72,0},{1,1,1,1},{0,0,0,0},16765200.0f,false);
            }
        }
        if(started) g_hud.Flush(width,height);
    }
` + adapter.slice(drawEnd);
    files['open-sly-presence/adapter.inc'] = adapter;

    // --- 2. Esc soft-pause headers & baseline TU patches ---
    for (const name of ['esc_native_hooks.hpp', 'esc_policy.hpp', 'runtime_proof.hpp', 'r10_binding.hpp']) {
        files['esc-native-v05469/' + name] = norm(fs.readFileSync(path.join(repo, 'tools/esc-native-v05469', name)));
    }
    for (const name of ['lifecycle.hpp', 'native_lifecycle.hpp']) {
        files['lifecycle-v05469/' + name] = norm(fs.readFileSync(path.join(repo, 'tools/lifecycle-v05469', name)));
    }
    const escNs = 'slycoop::esc05469::';
    let menu = norm(fs.readFileSync(path.join(base, 'menu.cpp')));
    menu = once(menu, '#include "menu.h"', '#include "menu.h"\n#include "esc-native-v05469/esc_native_hooks.hpp"', 1, 'menu include');
    menu = once(menu,
        'PAGE* PpageCur() { return s_menu.depth > 0 ? &s_menu.apage[size_t(s_menu.depth)] : nullptr; }',
        'PAGE* PpageCur() { return s_menu.depth > 0 ? &s_menu.apage[size_t(s_menu.depth)] : nullptr; }\n'
        + 'bool FLocalCoopOrdinaryRootPage() { const PAGE* p=PpageCur(); return s_menu.depth==1 && p && p->vaTab==0x2C00E8 && !p->fReplaced; }',
        1, 'menu PpageCur');
    menu = once(menu,
        '    SetClockFactor(&g_clock, 0, 0.0f);',
        '    const bool fLocalCoopSoft = ' + escNs + 'on_shown(s_psw,FLocalCoopOrdinaryRootPage());\n    SetClockFactor(&g_clock,0,fLocalCoopSoft ? 1.0f : 0.0f);',
        1, 'menu SetClockFactor');
    menu = once(menu,
        '    s_menu.fShown = false;\n    s_menu.depth = 0;',
        '    s_menu.fShown = false;\n    s_menu.depth = 0;\n    ' + escNs + 'on_closed(s_psw);',
        1, 'menu hide');
    menu = once(menu,
        'void PushPage(std::vector<MENUENT> aent, uint32_t vaTab, LO* plo, uint32_t vaAnim)\n{',
        'void PushPage(std::vector<MENUENT> aent, uint32_t vaTab, LO* plo, uint32_t vaAnim)\n{\n    if(s_menu.fShown) ' + escNs + 'before_hard_ui();',
        1, 'menu PushPage');
    menu = once(menu,
        'void ReplacePage(std::vector<MENUENT> aent, uint32_t vaTab)\n{',
        'void ReplacePage(std::vector<MENUENT> aent, uint32_t vaTab)\n{\n    ' + escNs + 'before_hard_ui();',
        1, 'menu ReplacePage');
    menu = once(menu,
        'void SelectEntry(MENUENT& e)\n{',
        'void SelectEntry(MENUENT& e)\n{\n    if(e.pfnSelect!=0x1B0270) ' + escNs + 'before_hard_ui(); // anything except ordinary Keep Playing',
        1, 'menu SelectEntry');
    menu = once(menu,
        'void ShowCardMessage(int idMsg, int nAfter)\n{',
        'void ShowCardMessage(int idMsg, int nAfter)\n{\n    ' + escNs + 'before_hard_ui();',
        1, 'menu ShowCardMessage');
    menu = once(menu,
        'void InitMenu(SW* psw)\n{',
        'void InitMenu(SW* psw)\n{\n    ' + escNs + 'on_new_world(psw);',
        1, 'menu InitMenu');
    menu = once(menu,
        '    PushPage(AentPause(), 0x2C00E8, s_menu.ploDefault, 0x2BFD38);',
        '    ' + escNs + 'begin_root(psw);\n    PushPage(AentPause(), 0x2C00E8, s_menu.ploDefault, 0x2BFD38);',
        1, 'menu begin_root');
    menu = once(menu,
        'void UpdateMenu(SW* psw)\n{\n    s_psw = psw;',
        'void UpdateMenu(SW* psw)\n{\n    s_psw = psw;\n    ' + escNs + 'inspect_root(psw,FLocalCoopOrdinaryRootPage());',
        1, 'menu UpdateMenu');
    menu = once(menu,
        '        OpenRemapPage();',
        '        ' + escNs + 'before_hard_ui();\n        OpenRemapPage();',
        2, 'menu OpenRemapPage');
    files['menu.cpp'] = menu;

    let po = norm(fs.readFileSync(path.join(base, 'po.cpp')));
    po = once(po, '#include "po.h"', '#include "po.h"\n#include "esc-native-v05469/esc_native_hooks.hpp"', 1, 'po include');
    po = once(po,
        '    for (auto& ppc : s_lpadctl) UpdatePadctl(ppc.get());',
        '    for (auto& ppc : s_lpadctl) UpdatePadctl(ppc.get());\n    ' + escNs + 'after_local_pad(g_psw);',
        1, 'po after_local_pad');
    files['po.cpp'] = po;

    let moviegl = norm(fs.readFileSync(path.join(base, 'moviegl.cpp')));
    moviegl = once(moviegl, '#include "moviegl.h"', '#include "moviegl.h"\n#include "esc-native-v05469/esc_native_hooks.hpp"', 1, 'moviegl include');
    moviegl = once(moviegl,
        'bool PresentMovieGl(const uint8_t* prgba, int cx, int cy, void* pv)\n{',
        'bool PresentMovieGl(const uint8_t* prgba, int cx, int cy, void* pv)\n{\n    ' + escNs + 'pump(' + escNs + 'PumpPoint::movie);',
        1, 'moviegl pump');
    files['moviegl.cpp'] = moviegl;

    // --- 3. F4 Native Room UI headers, source, lobby model & appearance header ---
    for (const name of ['native.hpp', 'native.cpp', 'option_channel.hpp', 'panel.hpp', 'room_controller.hpp', 'room_ui_hooks.hpp']) {
        files['native-room-ui-v05469/' + name] = norm(fs.readFileSync(path.join(repo, 'tools/native-room-ui-v05469', name)));
    }
    for (const name of ['bus_adapter.hpp', 'menu.hpp']) {
        files['lobby-menu-v05469/' + name] = norm(fs.readFileSync(path.join(repo, 'tools/lobby-menu-v05469', name)));
    }
    files['customization-v05469/appearance.hpp'] = norm(fs.readFileSync(path.join(repo, 'tools/customization-v05469/appearance.hpp')));

    // --- 4. joy.cpp patch (PC input filter for F4 Room UI) ---
    let joy = norm(fs.readFileSync(path.join(base, 'joy.cpp')));
    joy = once(joy,
        '#include "debugmenu.h"',
        '#include "debugmenu.h"\n#include "menu.h"\n#include "transition.h"\n#include "native-room-ui-v05469/room_ui_hooks.hpp"',
        1, 'joy includes');
    joy = once(joy,
        '        ReadPcInput(pwindow, &grfPc, &xl, &yl, &xr, &yr, &fPad);\n        grf |= grfPc;',
        '        ReadPcInput(pwindow, &grfPc, &xl, &yl, &xr, &yr, &fPad);\n'
        + '        const bool fRoomUiPlay = !FDebugMenuOpen() && !FMenuShown() && !g_transition.fWipeReq && g_transition.wipes == WIPES_Idle;\n'
        + '        slycoop::roomui05469::hooks::filter_pc_input(pwindow, fRoomUiPlay, fScripted, grfPc, xl, yl, xr, yr);\n'
        + '        grf |= grfPc;',
        1, 'joy ReadPcInput');
    files['joy.cpp'] = joy;

    // --- 5. Unified game.cpp patches (Puppet + Esc + Room UI) ---
    let game = norm(files['game.cpp']);
    game = once(game,
        '#include "session-runtime-v05469/runtime.hpp"',
        '#include "session-runtime-v05469/runtime.hpp"\n'
        + '#include "esc-native-v05469/esc_native_hooks.hpp"\n'
        + '#include "esc-native-v05469/r10_binding.hpp"\n'
        + '#include "native-room-ui-v05469/native.hpp"\n'
        + '#include "native-room-ui-v05469/room_controller.hpp"\n'
        + '#include "native-room-ui-v05469/room_ui_hooks.hpp"',
        1, 'game includes');
    game = once(game,
        '    slycoop::motor05469::Runtime openMotor;\n    open_sly_presence::Session openPresence(&openMotor);',
        '    slycoop::motor05469::Runtime openMotor;\n'
        + '    slycoop::esc05469::R10Binding<slycoop::motor05469::Runtime> openEscBinding(openMotor);\n'
        + '    openEscBinding.activate();\n'
        + '    slycoop::roomui05469::NativeRoomUi openRoomUi(slycoop::roomui05469::EndpointPolicy{true});\n'
        + '    slycoop::roomui05469::RoomController openRoomCtrl;\n'
        + '    slycoop::roomui05469::hooks::ScopedBind openRoomUiBind(&openRoomUi);\n'
        + '    open_sly_presence::Session openPresence(&openMotor);',
        1, 'game runtime init');
    game = once(game,
        '        openMotor.pump(); // one Bus owner, even when accumulator has zero sim steps',
        '        openMotor.pump(); // one Bus owner, even when accumulator has zero sim steps\n'
        + '        openRoomCtrl.tick(openRoomUi.panel(), openMotor, slycoop::bus05469::steady_ms());\n'
        + '        openPresence.puppetPrune(psw.get());',
        1, 'game main loop pump');
    game = once(game,
        '        openMotor.pump(); // heartbeat before menu/debug/cutscene early returns',
        '        openMotor.pump(); // heartbeat before menu/debug/cutscene early returns\n'
        + '        ' + escNs + 'before_step(psw.get());',
        1, 'game stepSim before_step');
    game = once(game,
        '            stall::Phase("world load");\n            psw = PswUpdateTransition(std::move(psw));',
        '            stall::Phase("world load");\n            openPresence.puppetRetireWorld(psw.get()); // detach before engine destroys old SW\n            psw = PswUpdateTransition(std::move(psw));',
        1, 'game world load retire');
    game = once(game,
        '            UpdateDebugMenu(psw.get());\n            g_clock.tick = TickNow();',
        '            UpdateDebugMenu(psw.get());\n            ' + escNs + 'pump(' + escNs + 'PumpPoint::debug_return);\n            g_clock.tick = TickNow();',
        1, 'game debug_return pump');
    game = once(game,
        '        openPresence.step(psw.get());\n        openMotor.step(psw.get(), g_clock.dt);',
        '        openPresence.step(psw.get());\n        openMotor.step(psw.get(), g_clock.dt);\n        openPresence.puppetPrune(psw.get());\n        ' + escNs + 'pump(' + escNs + 'PumpPoint::after_step);',
        1, 'game after_step');
    game = once(game,
        '                DrawModNotices(g_gl.renderWidth, g_gl.renderHeight);     // (modnotice.h: a mod that could not be used, a few seconds)',
        '                DrawModNotices(g_gl.renderWidth, g_gl.renderHeight);     // (modnotice.h: a mod that could not be used, a few seconds)\n'
        + '                openRoomUi.draw(g_gl.renderWidth, g_gl.renderHeight, !fEyes && !fVr);',
        1, 'game room ui draw');
    game = once(game,
        '    UnloadWorld(psw, false);',
        '    openPresence.puppetRetireWorld(psw.get());\n    UnloadWorld(psw, false);',
        1, 'game unload retire');
    files['game.cpp'] = game;

    console.log((arg.dry ? 'DRY RUN: ' : '') + `R11 unified stage ready (${Object.keys(files).length} files): R10 SessionBus + Native Puppet + Esc soft-pause + F4 Room UI.`);
    if (arg.dry) return;

    fs.mkdirSync(out);
    for (const [rel, b] of Object.entries(files)) {
        const dest = path.join(out, rel);
        fs.mkdirSync(path.dirname(dest), { recursive: true });
        fs.writeFileSync(dest, b, { flag: 'wx' });
    }
    const manifest = {
        target: 'SafeHouse 0.5.469',
        upstream: '41f2b459de3a3154715b363acc5fa35119e57ddb',
        kind: 'R11 unified SessionBus + Native Puppet + Esc soft-pause + F4 Room UI',
        parentR10Manifest: hash(fs.readFileSync(path.join(r10, 'stage-manifest.json'))),
        pinned: r10Manifest.pinned,
        files: Object.fromEntries(Object.entries(files).map(([k, b]) => [k, hash(Buffer.from(b))])),
    };
    fs.writeFileSync(path.join(out, 'stage-manifest.json'), JSON.stringify(manifest, null, 2), { flag: 'wx' });
    console.log('R11 stage written to ' + out);
}

try { run(); } catch (e) { console.error(e.message); process.exitCode = 1; }
