// Offsets for libPVZ2.so of PvZ 2: AltverZ 1.8.3f (package com.ea.game.pvz2_auz, versionName 8.3.0).
// ABI: arm64-v8a. All values are virtual addresses relative to the libPVZ2.so load bias
// (p_vaddr of the first PT_LOAD is 0, so VA == file offset for .text).
// See OFFSETS_REPORT.md for how every value was verified.
#pragma once
#include <cstdint>

namespace off {

// GNU build-id of the libPVZ2.so these offsets belong to. Hooks are not installed on mismatch.
static constexpr const char* kBuildId = "e90f9fb3dc4d00f52cbf1e4d7cc9225c115983f2";

// ---- Board (RTTI 5Board) ----
static constexpr uintptr_t Board_Update            = 0xab6064;  // void(Board*)             vtbl slot 0x108
static constexpr uintptr_t Board_AddSun            = 0xaa4070;  // void(Board*, int)
static constexpr uintptr_t Board_SpendSun          = 0xabae38;  // bool(Board*, int)
static constexpr uintptr_t Board_HasEnoughSun      = 0xabaf74;  // bool(Board*, int)
static constexpr uintptr_t Board_fld_sunCurrency   = 0x184;     // int   (reflection: m_sunCurrency)
static constexpr uintptr_t Board_fld_plantfoodCnt  = 0x140;     // int   (reflection: m_plantfoodCount)

// ---- SeedPacket (RTTI 10SeedPacket) ----
static constexpr uintptr_t SeedPacket_GetCooldownDuration = 0x12275bc; // float(SeedPacket*) vtbl slot 0x1b8
static constexpr uintptr_t SeedPacket_UpdateCooldown      = 0x12294f4; // void(SeedPacket*)  vtbl slot 0x130
static constexpr uintptr_t SeedPacket_UpdateAffordable    = 0x1227df4; // void(SeedPacket*, int sun)
static constexpr uintptr_t SeedPacket_fld_cooldownEnd     = 0x1c4;     // float (reflection: m_cooldownEndTime)

// ---- Zombie (RTTI 6Zombie) ----
static constexpr uintptr_t Zombie_TakeDamage = 0xc43b90;   // void(Zombie*, const DamageInfo*) vtbl slot 0x118 (armor + body)
static constexpr uintptr_t Zombie_Update     = 0xc3d7a0;   // void(Zombie*)                    vtbl slot 0xe8

// ---- Plant (RTTI 5Plant) ----
static constexpr uintptr_t Plant_TakeDamage  = 0x1278a14;  // void(Plant*, DamageInfo&)        vtbl slot 0x118
static constexpr uintptr_t Plant_Update      = 0x12738f0;  // void(Plant*)                     vtbl slot 0xe8 (also hooked by libSnowie)
static constexpr uintptr_t Plant_fld_launchTime = 0xd0;    // float (reflection: m_launchTime)

// ---- DamageInfo (runtime struct, 0x80 bytes, zero-initialisable) ----
static constexpr uintptr_t DamageInfo_fld_damage = 0x8;    // float
static constexpr size_t    DamageInfo_size       = 0x80;

// ---- TimeMgr singleton (RTTI 7TimeMgr) ----
static constexpr uintptr_t g_TimeMgr          = 0x256a010; // TimeMgr* (lazy singleton pointer)
static constexpr uintptr_t TimeMgr_fld_now    = 0x24;      // float current game time
static constexpr uintptr_t TimeMgr_fld_dt     = 0x28;      // float frame delta

// ---- PlayerInfo (RTTI 10PlayerInfo) ----
static constexpr uintptr_t g_PlayerInfoMgr          = 0x2569fa8; // object*, PlayerInfo* = (*vtbl[0x18])(obj)
static constexpr uintptr_t PlayerInfoMgr_vt_Get     = 0x18;
static constexpr uintptr_t PlayerInfo_AddCoins      = 0x123e734; // void(PlayerInfo*, int)
static constexpr uintptr_t PlayerInfo_SpendCoins    = 0x123e78c; // void(PlayerInfo*, int)
static constexpr uintptr_t PlayerInfo_AddGems       = 0x1240514; // void(PlayerInfo*, int, bool)
static constexpr uintptr_t PlayerInfo_SpendGems     = 0x12405fc; // void(PlayerInfo*, int)
static constexpr uintptr_t PlayerInfo_AddSprouts    = 0x1245590; // void(PlayerInfo*, int)
// Tickets (save key 't' @ +0x130). AltverZ shows this currency as "Iron Hands".
static constexpr uintptr_t PlayerInfo_AddTickets    = 0x123e870; // void(PlayerInfo*, int, bool)

// ---- Collectable (RTTI 11Collectable; shared by Sun/Coin/Gem/Plantfood/Sprout/Ticket/Mint) ----
static constexpr uintptr_t Collectable_Update        = 0x64f0fc; // void(Collectable*) vtbl slot 0xe8
static constexpr uintptr_t Collectable_vt_Activate   = 0x198;    // vtbl slot: fires the event Board::OnCollectableCollected (0xa9c5cc) handles
static constexpr uintptr_t Collectable_fld_flags     = 0x88;     // 0x10 destroying, 0x20 collected, 0x40 not collectable
static constexpr uintptr_t Collectable_fld_state     = 0x90;     // 1 = collected
static constexpr uintptr_t Collectable_fld_moveState = 0x168;    // 3/4/5 = scripted move to bank

}  // namespace off
