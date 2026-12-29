// reset.h: what every feature forgets when a game is loaded, a new one starts or the player leaves for the main menu, and
// what must be finished before a save (life.h runs both; v2/review/FAULTS.md F2-F4, F6, F10). Included last. Only state about
// the world that is going away: actors, timers, poses, a throw under way. Tables, clips read and settings stay.
#pragma once

namespace life
{
void ResetAll()
{
    // the player
    mv::Reset();
    mv::g_spring = mv::Spring{};
    mv::g_airStartMs = -1;
    mv::g_landMs = -1e9;
    mv::g_prevAir = false;
    mv::g_eyeGround = mv::g_eyeTakeoff = -1.f;
    mv::st::g_haveState = false;
    mv::st::g_changeMs = -1e9;
    mv::st::g_crouchW = 0.f;
    jf::g_wasAir = false;
    jf::g_landMs = -1e9;
    jf::g_air = 0.f;
    g_aimWeapon = 0;  // the aim model is set up again for whatever is in hand
    g_aimHavePos = false;
    g_recoilRebase = true;
    g_sightsU = 0.f;
    g_sightsOn = false;
    g_travel.clear();
    shot::g_preFiredMs = -1;
    shot::g_preFiredWeapon = nullptr;
    shot::g_heldDecActor = nullptr;
    shot::g_heldDecCount = 0;
    shot::g_shotMs = shot::g_prevShotMs = -1;
    shot::g_holdMs = -1;
    shot::g_airMs = -1e9;
    shot::sc::g_inScope = shot::sc::g_steadying = shot::sc::g_keyTaken = shot::sc::g_pressed = shot::sc::g_released = false;
    shot::sc::g_animT = shot::sc::g_cripT = 0.f;
    shot::sc::g_speed = 1.f;
    shot::sc::g_ironT = shot::sc::g_ironYaw = shot::sc::g_ironPitch = 0.f;
    fpa::g_clip = fpa::g_tc = -1;
    fpa::g_tcHave = false;
    fpa::g_tcW = 0.f;
    memset(cam::g_kick, 0, sizeof cam::g_kick);
    cam::g_gaitN = cam::g_rateN = 0;
    cam::g_gaitHave = false;
    cam::g_sprU = cam::g_sprW = 0.f;
    fpp::Reset();
    if (void* pl = Player())
        fpp::FovTake(pl);
    cam::g_ourShake = 0.f;
    cam::g_deferStagger = false;
    cover::g_cd = cover::CoverData{};
    cover::g_tapSneak = 0;
    cover::g_overPressed = cover::g_refuse = false;
    cover::g_downW = 0.f;
    // a bash or a throw under way: dropped, the gun it was going to give back belongs to the game that is gone
    melee::g_phase = melee::kIdle;
    useit::Reset();
    pa::Reset();
    melee::g_gun = melee::g_gunXl = melee::g_grenadeForm = nullptr;
    melee::g_attackPolls = 0;
    melee::g_attackRate = melee::g_equipMult = 1.f;
    melee::g_viewApplied[0] = melee::g_viewApplied[1] = 0.f;
    melee::g_keyHeld = melee::g_keyUsed = false;
    melee::g_tUp = melee::g_keyDownMs = -1;
    tp::g_havePos = false;
    if (tp::g_on)
        tp::Off();  // the settings borrowed: back to the game's
    cam::g_lendFade.Back((float*)(cam::kFadeTimeSetting + 4));
    arc::g_trigStart = -1;
    arc::g_show = false;
    xh::g_injects = 0;
    // everyone else
    hr::g_queue.clear();
    hr::g_ending.clear();
    hr::g_track.clear();
    hr::g_busyUntil.clear();
    kb::g_push.clear();
    tw::g_st.clear();
    sm::Reset();
    ga::Reset();
    ap::g_st.clear();
    nav::g_bodies.clear();
    EnterCriticalSection(&ai::g_cs);
    cq::g_strikes.clear();
    LeaveCriticalSection(&ai::g_cs);
    EnterCriticalSection(&es::g_gaits.cs);
    es::g_gaits.of.clear();
    LeaveCriticalSection(&es::g_gaits.cs);
    dn::Reset();
    lean::Reset();
    dg::g_pending.clear();
    dg::g_slide.clear();
    dg::g_last.clear();
    da::g_dying.clear();
    da::g_settle.clear();
    da::g_carried.clear();
    da::g_motion.clear();
    xp::g_preActor = nullptr;
    shot::g_lastReact.clear();
    shot::g_hitNow = shot::g_killHit = shot::g_rollTarget = shot::g_trackActor = nullptr;
}

void InstallResets()
{
    OnReset(&ResetAll);
    OnSave(&da::FinishAll);  // the dying: their kill runs now, so no save holds a person at 0 health held still
}
}  // namespace life
