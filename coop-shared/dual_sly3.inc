// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// Sly 3's dual canes (included at the end of sly.cpp). The same moves as in Sly 2: Square, quick swings, right, left and both
// crossed; after three, Triangle: a spin on the move; Triangle in it or just after: the torpedo; Triangle else: a strong blow;
// Circle on the move with nothing to use: a roll. Sly 3's own combos (combo3.cpp) rest meanwhile, on the ground.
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
    int kind = DM_None, count = 0, pending = 0, chain = 0, tick = 0;
    float tSwing = -10.0f, tMove = 0.0f, tSpinEnd = -10.0f, tPowerEnd = -10.0f;
    bool fMirror = false, fTorpedo = false;
    int force = 0;                    // the blow being dealt: 1 light, 2 strong
    glm::vec3 dir{1, 0, 0};           // the roll's way
    std::vector<const LO*> aploHit;
    SLY* p = nullptr;
} s_dual;
void DualSay(const char* sz) { static const bool s_f = std::getenv("S2COOP_SHARE_TRACE") != nullptr; if (s_f) std::fprintf(stderr, "[Dual] %s t %.2f\n", sz, g_clock.t); }
bool FDualGround(const SLY* p) { using namespace jts; return p->jts == Stand || p->jts == Run || p->jts == Walk || p->jts == Target || p->jts == Sneak; }
int CDualStrike(SLY* p, float sReach, float gFront, int force)
{
    std::vector<LO*> aplo;
    OpenDualFriends(aplo);
    for (const auto& up : g_psw->aploAll)
        if (up && up->fInWorld && up.get() != p->palo && PguardFromLo(up.get())) aplo.push_back(up.get());
    const glm::vec3 at = PosAloCenter(p->palo), ahead = p->matHeading[0];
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
    s_dual.p = p, s_dual.kind = kind, s_dual.tMove = g_clock.t, s_dual.tick = 0;
    s_dual.aploHit.clear();
    if (kind != DM_Roll) DualWhoosh(p);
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
    s_dual.kind = DM_None;
    if (kind == DM_Spin) s_dual.tSpinEnd = g_clock.t;
    if (kind == DM_Power) s_dual.tPowerEnd = g_clock.t;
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
    if (!FDualFree(p)) { if (s_dual.p == p && s_dual.kind != DM_None) DualOver(); return; }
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
        const bool fEarly = s_dual.kind == DM_Swing && g_clock.t - s_dual.tMove < 0.25f;   // a swing is seen before the next
        if (fSq && fEarly) s_dual.pending = std::min(s_dual.pending + 1, 2);
        else if (fSq) DualSwing(p);
        else if (s_dual.pending && !fEarly) { --s_dual.pending; DualSwing(p); }
    }
    if (s_dual.kind == DM_Swing) p->vecVel *= 0.25f;
    else if (s_dual.kind == DM_Power) p->vecVel *= 0.08f;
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
        if (t > 0.38f || !FDualGround(p)) { DualOver(); return; }
        if (t < 0.12f) go(ahead, 260.0f);
        if (!s_dual.tick && t >= 0.10f) { ++s_dual.tick; if (CDualStrike(p, 150.0f, 0.3f, 1)) DualSay("hits"); }
        break;
    case DM_Power:
        if (t > 0.48f || !FDualGround(p)) { DualOver(); return; }
        if (t > 0.06f && t < 0.17f) go(ahead, 330.0f);
        if (!s_dual.tick && t >= (s_dual.fMirror ? 0.10f : 0.17f)) { ++s_dual.tick; if (CDualStrike(p, 200.0f, 0.1f, 2)) DualSay("hits"); }
        break;
    case DM_Spin:
        if (t > 0.52f || !FDualGround(p)) { DualOver(); return; }
        if (s_dual.tick < 3 && t >= 0.10f + 0.14f * float(s_dual.tick)) { s_dual.aploHit.clear(); if (CDualStrike(p, 230.0f, -1.1f, ++s_dual.tick < 3 ? 1 : 2)) DualSay("hits"); }
        break;
    case DM_Torpedo:
        if (t > 0.72f || !FDualGround(p)) { DualOver(); return; }
        if (t < 0.6f) go(ahead, 750.0f);
        if (s_dual.tick < 8 && t >= 0.12f + 0.06f * float(s_dual.tick))
        {
            s_dual.aploHit.clear();
            if (s_dual.tick == 3 || s_dual.tick == 6) DualWhoosh(p);
            if (CDualStrike(p, 170.0f, -0.4f, ++s_dual.tick < 8 ? 1 : 2)) DualSay("hits");
        }
        break;
    case DM_Roll:
        if (t > 0.45f || !FDualGround(p)) { DualOver(); return; }
        go(s_dual.dir, t < 0.36f ? 620.0f : 420.0f);
        break;
    default: break;
    }
}
int OpenDualBlow(const LO* ploSender, const LO*)
{
    if (!g_fDualCanes || !s_dual.p) return 0;
    bool fMine = false;
    for (const LO* plo = ploSender; plo; plo = plo->paloParent) fMine |= plo == s_dual.p->palo;
    return !fMine ? 0 : s_dual.force ? s_dual.force : s_dual.kind != DM_None ? -1 : 0;   // the moves deal their own blows
}
bool OpenDualSafe(const ACTOR* pa) { return pa && g_fDualCanes && s_dual.p == pa && (s_dual.kind == DM_Spin || s_dual.kind == DM_Torpedo); }
bool OpenDualLeft() { return g_fDualCanes && s_dual.kind == DM_Swing && s_dual.count % 3 == 2; }
int OpenDualPoseKind(float* pt)
{
    using namespace jts;
    *pt = g_clock.t - s_dual.tMove;
    SLY* p = PslyGlobal();
    if (!g_fDualCanes || !p) return 0;
    switch (s_dual.p == p ? s_dual.kind : int(DM_None))
    {
    case DM_Torpedo: return 2;
    case DM_Swing: return s_dual.count % 3 == 0 ? 8 : s_dual.count % 3 == 1 ? 6 : 7;
    case DM_Power: return s_dual.fMirror ? 10 : 9;
    case DM_Spin: return 11;
    case DM_Roll: return 15;
    default: break;
    }
    if (p->mode != -1 || FSlyBusy3(p) || FPcCarm(p->palo) || sly3::NCombo3State(p) != -1) return 0;
    if (p->jts == Jump) return VelAloPos(p->palo).z < -120.0f ? 13 : 12;
    return p->jts == Stand ? 3 : p->jts == Run || p->jts == Walk ? 4 : p->jts == Target ? 5 : 0;
}
