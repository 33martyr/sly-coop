// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// Included by render.cpp of both games, after its texture code. Friends and the local player are drawn with recoloured
// copies of their own textures; nothing is changed for anyone else who uses the same texture.
#include "paint.hpp"
#include <mutex>
namespace
{
struct COOPTEX { const BMP* pbmp = nullptr; const CLUT* pclut = nullptr; };
std::unordered_map<GLuint, COOPTEX> s_coopTex;            // what a texture was decoded from
std::unordered_map<int, int> s_coopOid;                   // a drawn object -> the player's place (0..7, 8: this one, offline)
struct COOPSTYLE { slycoop::paint::Who who{}; slycoop::paint::Look look{}; uint64_t key = 0; bool fAny = false; };
std::array<COOPSTYLE, 27> s_coopStyle;   // the players, then two adornments of each (adorn.hpp)
std::map<std::pair<uint64_t, GLuint>, GLuint> s_coopPainted;  // (style, texture) -> its copy, or the texture itself when no part of it changes
void CoopNoteTex(GLuint tex, const BMP* pbmp, const CLUT* pclut) { if (tex) s_coopTex[tex] = {pbmp, pclut}; }
void CoopForgetPainted(std::vector<GLuint>& atex)
{
    // (its number is given to another texture later: nothing may remember the old picture by it)
    for (const auto& [k, tex] : s_coopPainted) if (tex && tex != k.second) { atex.push_back(tex); s_mptexlayer.erase(tex); s_mptexsize.erase(tex); }
    s_coopPainted.clear();
}
void CoopPaintWorld() { CoopForgetPainted(s_atexFreed); s_coopTex.clear(); s_coopOid.clear(); }
GLuint CoopPaintedTex(int slot, GLuint texOrig)
{
    const COOPSTYLE& st = s_coopStyle[size_t(slot)];
    const std::pair<uint64_t, GLuint> key{st.key, texOrig};
    if (auto it = s_coopPainted.find(key); it != s_coopPainted.end()) return it->second;
    auto itSrc = s_coopTex.find(texOrig);
    if (itSrc == s_coopTex.end()) return texOrig;
    if (s_coopPainted.size() > 400) CoopForgetPainted(s_atexRetired);   // (someone tried many colours)
    std::vector<uint8_t> rgba;
    std::string error;
    GLuint tex = texOrig;
    const BMP* pbmp = itSrc->second.pbmp;
    const bool fRead = pbmp && FDecodeTexture(pbmp, itSrc->second.pclut, rgba, error);
    static const char* s_szDump = std::getenv("S2COOP_TEXDUMP");   // tests: every texture of a player, as a picture
    if (s_szDump && fRead)
        if (static int s_n = 0; std::FILE* pf = std::fopen((std::string(s_szDump) + "/" + std::to_string(int(st.who)) + "_" + std::to_string(s_n++) + ".ppm").c_str(), "wb"))
        {
            std::fprintf(pf, "P6 %d %d 255\n", int(pbmp->dx), int(pbmp->dy));
            for (size_t i = 0; i + 3 < rgba.size(); i += 4) std::fwrite(&rgba[i], 1, 3, pf);
            std::fclose(pf);
        }
    if (fRead && slycoop::paint::apply(st.who, st.look, rgba))
    {
        GLuint texNew = 0;
        if (const cane::draw::Packets* pk = PpacketsTex())
        {
            cane::draw::TextureDesc d;
            d.width = uint32_t(pbmp->dx), d.height = uint32_t(pbmp->dy), d.storage = 0, d.pixels = rgba.data();
            texNew = pk->createTexture(d);
        }
        else
        {
            glGenTextures(1, &texNew);
            glBindTexture(GL_TEXTURE_2D, texNew);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, pbmp->dx, pbmp->dy, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        }
        if (texNew)
        {
            s_mptexlayer.erase(texNew), s_mptexsize.erase(texNew);   // (drawn as it is: a copied layer would stay behind for every colour tried)
            uint8_t aMin = 255, aMax = 0;
            for (size_t i = 3; i < rgba.size(); i += 4) aMin = std::min(aMin, rgba[i]), aMax = std::max(aMax, rgba[i]);
            NoteTexMinAlpha(texNew, aMin, int(aMax));
            tex = texNew;
        }
    }
    s_coopPainted[key] = tex;
    return tex;
}
}  // namespace
void CoopPaintClear() { s_coopOid.clear(); for (COOPSTYLE& s : s_coopStyle) s.fAny = false; }
void CoopPaintBind(int oid, int slot) { if (slot >= 0 && slot < int(s_coopStyle.size()) && s_coopOid.size() < 512) s_coopOid[oid] = slot; }
void CoopPaintStyle(int slot, slycoop::paint::Who who, const slycoop::paint::Look& look)
{
    if (slot < 0 || slot >= int(s_coopStyle.size())) return;
    s_coopStyle[size_t(slot)] = {who, look, slycoop::paint::key(who, look), who != slycoop::paint::Who::none && slycoop::paint::any(look)};
}
// Our own pictures on our own things: 0 plain white, 1 the film on every TV, 2 the DJ's lights.
namespace
{
struct COOPSCREEN { GLuint tex = 0; int cx = 0, cy = 0; std::vector<uint8_t> rgba; bool fNew = false; int cxNew = 0, cyNew = 0; };
std::array<COOPSCREEN, 3> s_coopScreen;
std::unordered_map<int, int> s_coopScreenOid;
std::mutex s_mtxCoopScreen;
GLuint CoopScreenTex(int n)
{
    COOPSCREEN& s = s_coopScreen[size_t(n)];
    std::lock_guard<std::mutex> lock(s_mtxCoopScreen);
    if (!s.tex && !s.fNew) { s.rgba.assign(8 * 8 * 4, n ? uint8_t(24) : uint8_t(255)); for (size_t i = 3; i < s.rgba.size(); i += 4) s.rgba[i] = 128; s.cxNew = s.cyNew = 8; s.fNew = true; }
    if (!s.fNew) return s.tex;
    s.fNew = false;
    const cane::draw::Packets* pk = PpacketsTex();
    if (s.tex && s.cx == s.cxNew && s.cy == s.cyNew)
    {
        if (pk && pk->uploadTexture) pk->uploadTexture(s.tex, 0, 0, 0, 0, uint32_t(s.cx), uint32_t(s.cy), s.rgba.data());
        else { glBindTexture(GL_TEXTURE_2D, s.tex); glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, s.cx, s.cy, GL_RGBA, GL_UNSIGNED_BYTE, s.rgba.data()); }
        return s.tex;
    }
    if (s.tex) s_atexRetired.push_back(s.tex);
    s.tex = 0; s.cx = s.cxNew; s.cy = s.cyNew;
    if (pk) { cane::draw::TextureDesc d; d.width = uint32_t(s.cx), d.height = uint32_t(s.cy), d.storage = 0, d.pixels = s.rgba.data(); s.tex = pk->createTexture(d); }
    else { glGenTextures(1, &s.tex); glBindTexture(GL_TEXTURE_2D, s.tex); glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, s.cx, s.cy, 0, GL_RGBA, GL_UNSIGNED_BYTE, s.rgba.data()); }
    // (its size stays unknown to the renderer: it would keep a copy, and a film would stand still)
    if (s.tex) { s_mptexsize.erase(s.tex); s_mptexlayer.erase(s.tex); NoteTexMinAlpha(s.tex, 128, 128); }
    return s.tex;
}
}  // namespace
void CoopScreenBind(int oid, int screen) { if (screen >= 0 && screen < int(s_coopScreen.size()) && s_coopScreenOid.size() < 4096) s_coopScreenOid[oid] = screen; }
void CoopScreenPicture(int n, const uint8_t* rgba, int cx, int cy)
{
    if (n < 1 || n >= int(s_coopScreen.size()) || !rgba || cx < 1 || cy < 1 || cx > 2048 || cy > 2048) return;
    COOPSCREEN& s = s_coopScreen[size_t(n)];
    std::lock_guard<std::mutex> lock(s_mtxCoopScreen);
    s.rgba.assign(rgba, rgba + size_t(cx) * size_t(cy) * 4);
    for (size_t i = 3; i < s.rgba.size(); i += 4) s.rgba[i] = 128;   // the game's own "solid"
    s.cxNew = cx, s.cyNew = cy, s.fNew = true;
}
