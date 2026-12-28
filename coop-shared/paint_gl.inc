// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// Included by render.cpp of both games, after its texture code. Friends and the local player are drawn with recoloured
// copies of their own textures; nothing is changed for anyone else who uses the same texture.
#include "paint.hpp"
namespace
{
struct COOPTEX { const BMP* pbmp = nullptr; const CLUT* pclut = nullptr; };
std::unordered_map<GLuint, COOPTEX> s_coopTex;            // what a texture was decoded from
std::unordered_map<int, int> s_coopOid;                   // a drawn object -> the player's place (0..7, 8: this one, offline)
struct COOPSTYLE { slycoop::paint::Who who{}; slycoop::paint::Look look{}; uint64_t key = 0; bool fAny = false; };
std::array<COOPSTYLE, 9> s_coopStyle;
std::map<std::pair<uint64_t, GLuint>, GLuint> s_coopPainted;  // (style, texture) -> its copy, or the texture itself when no part of it changes
void CoopNoteTex(GLuint tex, const BMP* pbmp, const CLUT* pclut) { if (tex) s_coopTex[tex] = {pbmp, pclut}; }
void CoopForgetPainted(std::vector<GLuint>& atex)
{
    for (const auto& [k, tex] : s_coopPainted) if (tex && tex != k.second) atex.push_back(tex);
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
    if (pbmp && FDecodeTexture(pbmp, itSrc->second.pclut, rgba, error) && slycoop::paint::apply(st.who, st.look, rgba))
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
            s_mptexsize[texNew] = {pbmp->dx, pbmp->dy};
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
void CoopPaintBind(int oid, int slot) { if (slot >= 0 && slot < 9 && s_coopOid.size() < 512) s_coopOid[oid] = slot; }
void CoopPaintStyle(int slot, slycoop::paint::Who who, const slycoop::paint::Look& look)
{
    if (slot < 0 || slot > 8) return;
    s_coopStyle[size_t(slot)] = {who, look, slycoop::paint::key(who, look), who != slycoop::paint::Who::none && slycoop::paint::any(look)};
}
