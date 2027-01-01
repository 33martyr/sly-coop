// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// Sly 3's dual canes (included at the end of sly.cpp). The same moves as in Sly 2, after Jedebiah's Bandwidth of Thieves: Square,
// the game's own first swing, quicker, right and left in turn; after three, Triangle: a spin on the move; Triangle in it or just after: the torpedo; Triangle else: a strong blow;
// Circle on the move with nothing to use: a roll. Sly 3's own combos (combo3.cpp) rest meanwhile, on the ground.
#include "dual_moves.hpp"
ASEG* PasegComboSwing3(ACTOR* p);   // combo3.cpp: the first swing's clip, for its sound
void FireAsegaEvent(ASEGA* pasega, ASEGEV* pev);
void OpenDualFriends(std::vector<LO*>& out);
bool OpenDualClear(const glm::vec3& a, const glm::vec3& b);
namespace sly3 { int NCombo3State(ACTOR* p); }
namespace
{
enum { DM_None, DM_Swing, DM_Power, DM_Spin, DM_Torpedo, DM_Roll };
struct DUAL
{
    int kind = DM_None, count = 0, pending = 0, chain = 0, tick = 0, whoosh = 0;
    float tSwing = -10.0f, tMove = 0.0f, tSpinEnd = -10.0f, tPowerEnd = -10.0f;
    bool fMirror = false, fTorpedo = false;
    int force = 0;                    // the blow being dealt: 1 light, 2 strong
    glm::vec3 dir{1, 0, 0};           // the roll's way
    std::vector<const LO*> aploHit;
    SLY* p = nullptr;
    ASEGA* pasega = nullptr;          // the swing's clip
} s_dual;
void DualSay(const char* sz) { static const bool s_f = std::getenv("S2COOP_SHARE_TRACE") != nullptr; if (s_f) std::fprintf(stderr, "[Dual] %s t %.2f\n", sz, g_clock.t); }
bool FDualGround(const SLY* p) { using namespace jts; return p->jts == Stand || p->jts == Run || p->jts == Walk || p->jts == Target || p->jts == Sneak; }
int CDualStrike(SLY* p, float sReach, float gFront, int force, float sAhead = 0.0f)
{
    std::vector<LO*> aplo;
    OpenDualFriends(aplo);
    for (const auto& up : g_psw->aploAll)
        if (up && up->fInWorld && up.get() != p->palo && PguardFromLo(up.get())) aplo.push_back(up.get());
    const glm::vec3 ahead = p->matHeading[0], at = PosAloCenter(p->palo) + glm::vec3(ahead.x, ahead.y, 0.0f) * sAhead;
    int c = 0;
    for (LO* plo : aplo)
    {
        if (std::find(s_dual.aploHit.begin(), s_dual.aploHit.end(), plo) != s_dual.aploHit.end()) continue;
        const glm::vec3 to = PosLoWorld(plo), d = to - at;
        const float s = std::hypot(d.x, d.y);
        if (s > sReach || std::fabs(d.z) > 170.0f) continue;
        const glm::vec3 dir = s < 1.0f ? glm::vec3(ahead.x, ahead.y, 0.0f) : glm::vec3(d.x / s, d.y / s, 0.0f);
        if (glm::dot(dir, glm::vec3(ahead.x, ahead.y, 0.0f)) < gFront) continue;
        if (!OpenDualClear(at, glm::vec3(to.x, to.y, at.z))) continue;   // not through walls
        s_dual.aploHit.push_back(plo);
        CTMSG m;
        m.ploSender = p->palo;
        m.ploReceiver = plo;
        m.grfFilter = 2;
        m.nState = force == 2 ? 20 : 10;   // (Sly 3: positive)
        m.pos = to;
        m.vec = dir * 500.0f;
        s_dual.force = force;
        PaloAcceptContact(&m);
        s_dual.force = 0;
        ++c;
    }
    return c;
}
void DualWhoosh(SLY* p)
{
    ASEG* paseg = PasegComboSwing3(p);
    const ASEGD* pd = paseg ? PasegdOf(paseg) : nullptr;
    if (!pd || !p->pasega) return;
    for (const auto& aev : pd->aaev)
        for (const ASEGEV& ev : aev)
            if (ev.kind == 0 && ev.an[0] != -1) { ASEGEV copy = ev; FireAsegaEvent(p->pasega, &copy); return; }
}
void DualKind(SLY* p, int kind, const char* sz)
{
    s_dual.p = p, s_dual.kind = kind, s_dual.tMove = g_clock.t, s_dual.tick = s_dual.whoosh = 0;
    s_dual.aploHit.clear();
    DualSay(sz);
}
void DualFace(SLY* p)   // the stick turns him as a move starts
{
    if (0.2f < UJoy(p)) SetStepPhysHeading(p->palo, RadJoy(p));
}
void DualSwing(SLY* p)
{
    s_dual.count = g_clock.t - s_dual.tSwing < 0.9f ? s_dual.count + 1 : 1;
    s_dual.tSwing = g_clock.t;
    s_dual.fMirror = !(s_dual.count & 1);
    DualFace(p);
    if (ASEG* paseg = PasegComboSwing3(p)) ApplyAsegCur(paseg, p->palo, 0.0f, slycoop::dual::swing_speed, 3, &s_dual.pasega);
    DualKind(p, DM_Swing, s_dual.fMirror ? "swing left" : "swing right");
}
void DualPower(SLY* p)
{
    s_dual.chain = g_clock.t - s_dual.tPowerEnd < 1.0f ? s_dual.chain + 1 : 1;
    s_dual.fMirror = !(s_dual.chain & 1);
    s_dual.count = s_dual.pending = 0;
    DualFace(p);
    DualKind(p, DM_Power, "power");
}
void DualSpin(SLY* p)
{
    s_dual.fMirror = false;
    s_dual.count = s_dual.pending = 0;
    DualKind(p, DM_Spin, "spin");
}
void DualTorpedo(SLY* p)
{
    s_dual.fTorpedo = s_dual.fMirror = false;
    s_dual.count = s_dual.pending = 0;
    DualFace(p);
    DualKind(p, DM_Torpedo, "torpedo");
}
void DualOver()
{
    const int kind = s_dual.kind;
    if (s_dual.pasega && s_dual.p && s_dual.p == PslyGlobal()) ApplyAsegCur(nullptr, s_dual.p->palo, 0.0f, 1.0f, 3, &s_dual.pasega);
    s_dual.pasega = nullptr;
    s_dual.kind = DM_None;
    if (kind == DM_Spin) s_dual.tSpinEnd = g_clock.t;
    if (kind == DM_Power) s_dual.tPowerEnd = g_clock.t;
    if (s_dual.p) if (static const bool s_f = std::getenv("S2COOP_SHARE_TRACE") != nullptr; s_f) std::fprintf(stderr, "[Dual end] kind %d after %.2f jts %d mode %d\n", kind, g_clock.t - s_dual.tMove, int(s_dual.p->jts), s_dual.p->mode);
    if (kind >= DM_Power) DualSay("move over");
}
bool FDualFree(SLY* p) { return g_fDualCanes && p && p->palo && FDualGround(p) && !FSlyBusy3(p) && !FPcCarm(p->palo) && sly3::NCombo3State(p) == -1; }
}  // namespace
bool OpenDualRoll3(SLY* p)
{
    if (!FDualFree(p) || p->n10E4 == 3 || !(0.2f < UJoy(p)) || (s_dual.kind != DM_None && s_dual.kind != DM_Swing)) return false;
    const float rad = RadJoy(p);
    SetStepPhysHeading(p->palo, rad);
    s_dual.dir = glm::vec3(std::cos(rad), std::sin(rad), 0.0f);
    s_dual.fMirror = false;
    DualKind(p, DM_Roll, "roll");
    return true;
}
// combo3.cpp: Sly 3's own combos rest while the canes have the buttons
bool OpenDualHolds3(ACTOR* pa) { SLY* p = dynamic_cast<SLY*>(pa); return FDualFree(p); }
// After the state's own input (UpdateSlyInput): the buttons, and how fast he goes meanwhile
void OpenDualInput3(SLY* p)
{
    if (!FDualFree(p))
    {
        const bool fLifted = g_fDualCanes && s_dual.p == p && (s_dual.kind == DM_Power || s_dual.kind == DM_Torpedo) && p && p->jts == jts::Jump && !FSlyBusy3(p);
        if (s_dual.p == p && s_dual.kind != DM_None && !fLifted) DualOver();
        return;
    }
    static const bool s_fSpins = std::getenv("S2COOP_TESTDUALSPIN") != nullptr;   // tests
    if (s_fSpins && s_dual.kind == DM_None) DualSpin(p);
    const bool fTri = FBtnTake(p, BTN_TRIANGLE, 0.2f), fSq = FBtnTake(p, BTN_SQUARE, 0.2f);
    const bool fBusy = s_dual.p == p && s_dual.kind >= DM_Power;
    if (fTri)
    {
        if (s_dual.kind == DM_Spin || (!fBusy && g_clock.t - s_dual.tSpinEnd < 0.6f)) s_dual.fTorpedo = true;
        else if (!fBusy && s_dual.count >= 3 && g_clock.t - s_dual.tSwing < 0.9f) DualSpin(p);
        else if (!fBusy) DualPower(p);
    }
    else if (s_dual.fTorpedo && s_dual.kind != DM_Spin && s_dual.kind != DM_Torpedo) DualTorpedo(p);
    else if (!fBusy)
    {
        const bool fEarly = s_dual.kind == DM_Swing && g_clock.t - s_dual.tMove < slycoop::dual::swing_gap;   // a swing is seen before the next
        if (fSq && fEarly) s_dual.pending = std::min(s_dual.pending + 1, 3);
        else if (fSq) DualSwing(p);
        else if (s_dual.pending && !fEarly) { --s_dual.pending; DualSwing(p); }
    }
    if (s_dual.kind == DM_Swing) p->vecVel *= 0.25f;
    else if (s_dual.kind == DM_Spin) p->vecVel *= 0.8f;
}
// Every update: the blows and the ends
void OpenDualUpdate3(SLY* p)
{
    if (s_dual.p != p || s_dual.kind == DM_None) return;
    if (!g_fDualCanes) { DualOver(); s_dual = DUAL{}; return; }
    const float t = g_clock.t - s_dual.tMove;
    const glm::vec3 v = VelAloPos(p->palo), ahead = p->matHeading[0];
    const auto go = [&](const glm::vec3& d, float s) { SetAloVelocityTo(p->palo, glm::vec3(d.x * s, d.y * s, v.z)); };
    switch (s_dual.kind)
    {
    case DM_Swing:
        if (!FDualGround(p) || (s_dual.pasega ? FAsegaRetracted(s_dual.pasega) || t > 0.6f : t > 0.38f)) { DualOver(); return; }
        if (!s_dual.tick && t >= 0.12f) { ++s_dual.tick; if (CDualStrike(p, 150.0f, 0.3f, 1)) DualSay("hits"); }
        break;
    case DM_Power:
        if (t > slycoop::dual::length(slycoop::dual::blow_) || (!FDualGround(p) && p->jts != jts::Jump)) { DualOver(); return; }
        go(ahead, slycoop::dual::speed(slycoop::dual::blow_, t));
        if (!s_dual.tick && t >= 0.175f) { s_dual.tick = 1; DualWhoosh(p); }
        if (t >= 0.19f && t <= 0.3f && CDualStrike(p, 170.0f, -1.1f, 2, 102.0f)) DualSay("hits");   // each one once
        break;
    case DM_Spin:
    {
        const float g = slycoop::dual::length(slycoop::dual::turn_);
        if (t > g || !FDualGround(p)) { DualOver(); return; }
        if (s_dual.whoosh < 2 && t >= 0.08f + 0.2f * float(s_dual.whoosh)) { ++s_dual.whoosh; DualWhoosh(p); }
        if (s_dual.tick < 4 && t >= 0.2f * g * float(s_dual.tick + 1)) { s_dual.aploHit.clear(); ++s_dual.tick; if (CDualStrike(p, 230.0f, -1.1f, 3)) DualSay("hits"); }
        break;
    }
    case DM_Torpedo:
    {
        if (t > slycoop::dual::torpedo_end || (!FDualGround(p) && p->jts != jts::Jump)) { DualOver(); return; }
        go(ahead, slycoop::dual::speed(slycoop::dual::torpedo_, t));
        static constexpr float s_at[] = {0.15f, 0.21f, 0.27f, 0.33f, 0.39f, 0.45f, 0.51f, 0.57f}, s_whoosh[] = {0.19f, 0.24f, 0.335f, 0.5f, 0.55f};
        if (s_dual.whoosh < 5 && t >= s_whoosh[s_dual.whoosh]) { ++s_dual.whoosh; DualWhoosh(p); }
        if (s_dual.tick < 8 && t >= s_at[s_dual.tick]) { s_dual.aploHit.clear(); if (CDualStrike(p, 260.0f, -1.1f, ++s_dual.tick < 8 ? 1 : 2)) DualSay("hits"); }
        break;
    }
    case DM_Roll:
        if (t > 0.45f || !FDualGround(p)) { DualOver(); return; }
        go(s_dual.dir, t < 0.36f ? 620.0f : 420.0f);
        break;
    default: break;
    }
}
int OpenDualBlow(const LO* ploSender, const LO* ploVictim)
{
    if (!g_fDualCanes || !s_dual.p) return 0;
    bool fMine = false;
    for (const LO* plo = ploSender; plo; plo = plo->paloParent) fMine |= plo == s_dual.p->palo;
    if (!fMine) return 0;
    if (s_dual.force) return s_dual.force;
    if (s_dual.kind == DM_None) return 0;
    if (s_dual.kind != DM_Swing || std::find(s_dual.aploHit.begin(), s_dual.aploHit.end(), ploVictim) != s_dual.aploHit.end()) return -1;   // the other moves deal their own blows
    s_dual.aploHit.push_back(ploVictim);
    return 1;
}
bool OpenDualSafe(const ACTOR* pa) { return pa && g_fDualCanes && s_dual.p == pa && (s_dual.kind == DM_Spin || s_dual.kind == DM_Torpedo); }
bool OpenDualLeft() { return g_fDualCanes && (s_dual.kind == DM_Swing || s_dual.kind == DM_Power) && s_dual.fMirror; }
int OpenDualPoseKind(float* pt, bool* pfLeft)
{
    SLY* p = PslyGlobal();
    if (!g_fDualCanes || !p) return -1;
    const int kind = s_dual.p == p ? s_dual.kind : int(DM_None);
    *pt = g_clock.t - s_dual.tMove;
    *pfLeft = OpenDualLeft() && s_dual.p == p;
    return kind == DM_Torpedo ? slycoop::dual::torpedo_ : kind == DM_Power ? slycoop::dual::blow_ : kind == DM_Spin ? slycoop::dual::turn_ : slycoop::dual::none;
}
