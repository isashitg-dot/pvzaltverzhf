# OFFSETS_REPORT — PvZ 2: AltverZ 1.8.3f (`libPVZ2.so`, arm64-v8a)

| Item | Value |
|---|---|
| Package (from `AndroidManifest.xml`) | `com.ea.game.pvz2_auz` (not `pvz2_altz`), versionName 8.3.0, versionCode 675 |
| Launcher activity | `com.popcap.PvZ2.PvZ2GameActivity` (`smali_classes2`) |
| Native load order | `<clinit>`: `c++_shared` → `Nimble` → `PVZ2` → `Snowie` |
| ABIs in APK | `arm64-v8a` only (no `armeabi-v7a`) |
| `libPVZ2.so` GNU build-id | `e90f9fb3dc4d00f52cbf1e4d7cc9225c115983f2` |
| Address model | First `PT_LOAD` has `p_vaddr = 0`; VA == file offset for `.text`/`.rodata`. Runtime address = `dlpi_addr` (load bias) + VA. |

The mod refuses to install hooks if the running `libPVZ2.so` has another build-id.

## Method

1. **libSnowie.so first.** `libSnowie.so` uses And64InlineHook (`A64HookFunction`). All hooks pass through the wrapper
   `0xc0a7c(offset, replace, orig)`, which resolves `libPVZ2.so` base from `/proc/self/maps` (`0xc08b0`). Emulating the
   73 call sites recovered 64 distinct `libPVZ2.so` targets (`modmenu_src/tools/re/snowie_hooks.json`). One of them,
   `0x12738f0`, is `Plant::Update`, which this mod also hooks (Dobby chains over Snowie's patch).
2. **RTTI → vtables.** 4513 typeinfo records were rebuilt from `R_AARCH64_RELATIVE` relocations
   (`tools/re/rtti.py`). The primary vtables for `5Board`, `5Plant`, `6Zombie`, `11BoardEntity`, `10SeedPacket`,
   `7SunBank`, `10PlayerInfo` and `7TimeMgr` were then diffed slot by slot against their base classes.
3. **Reflection decoder.** PvZ2 registers every reflected member as `AddProperty(cls, std::string name, offset, type)`.
   `tools/re/refl.py` emulates the SSO string construction and recovers name → offset (993 registration functions,
   5441 members). This gave exact runtime field offsets (`Board.m_sunCurrency = 0x184`, `Zombie.m_hitpoints = 0x178`,
   `SeedPacket.m_cooldownEndTime = 0x1c4`, …). The same decoder also recovers method pointers (for example,
   `Zombie::GetHitpoints = 0xc40744`).
4. **Field-writer search.** For each field, `tools/re/fieldw.py` lists every function that stores to it.
   Capstone disassembly or headless Ghidra 10.4 decompilation then confirmed each candidate.
5. **Ownership check.** Caller functions were mapped to the RTTI classes whose vtables contain them. For example,
   `CoinsAwardFulfiller` calls `0x123e734`, so `0x123e734` is `AddCoins`.

## v2 crash fix: hooks shared with libSnowie.so

v1 crashed after the player pressed Play. Cause: two of the mod's targets are also hooked by `libSnowie.so`.

| Function | VA | libSnowie replacement |
|---|---|---|
| `Plant::Update` | `0x12738f0` | `0x90e14` |
| `Plant::TakeDamage` | `0x1278a14` (computed in Snowie as `0x127897c + 0x98`) | `0xad044` |

Snowie installs its hooks from an `.init_array` constructor (`0xaf2d8`) with And64InlineHook. When the
replacement is within ±128 MB, it writes a single `B` and its trampoline resumes at `target+4`
(`libSnowie 0xb8f90: add x1, x19, #4`). Otherwise it writes `[NOP] LDR X17,#8; BR X17; .quad`
(constant at `libSnowie 0x27ee8`). v1's Dobby patch overwrote `target+4..+16`. So the first time Snowie
called its original, execution landed inside Dobby's patch and the game crashed. This happens as soon
as a plant updates in a level.

v2 reads the first instruction of every target before it hooks. If it finds either And64InlineHook pattern,
it hooks the destination (Snowie's replacement) instead. The resulting chain is
game → Snowie stub → mod hook → Snowie logic → original. All other targets are not Snowie targets
(64 static + 6 dynamic targets checked).

## Verified functions (hooked or called)

| Function | VA | Signature (AAPCS64) | Evidence |
|---|---|---|---|
| `Board::Update` | `0xab6064` | `void(Board*)` | `5Board` vtable slot `0x108`; `switch(m_boardState @+0xe0)`; frame counter `+0x380`; pause early-out |
| `Board::AddSun` | `0xaa4070` | `void(Board*, int)` | `sun(+0x184) = min(max, sun+amount)`; fires the sun-changed delegate |
| `Board::SpendSun` | `0xabae38` | `bool(Board*, int)` | not enough → `0xab297c` flash, return 0; else `sun -= amount`, return 1 |
| `Board::HasEnoughSun` | `0xabaf74` | `bool(Board*, int)` | `return sun + bonus() >= cost` (48 bytes) |
| `SeedPacket::GetCooldownDuration` | `0x12275bc` | `float(SeedPacket*)` | vtable slot `0x1b8`; `StartCooldown (0x1229474)` stores `now + result` to `m_cooldownEndTime` |
| `SeedPacket::UpdateCooldown` | `0x12294f4` | `void(SeedPacket*)` | vtable slot `0x130`; `now >= m_cooldownEndTime` → `SetState(2)` |
| `SeedPacket::UpdateAffordable` | `0x1227df4` | `void(SeedPacket*, int sun)` | `m_packetFlags bit0 = (PlantProps::GetCost <= sun)`; fed `Board.m_sunCurrency` |
| `Zombie::TakeDamage` | `0xc43b90` | `void(Zombie*, const DamageInfo*)` | `6Zombie` vtable slot `0x118` (BoardEntity: `ret`); armor split (`m_armor +0x218`) then body `0xc450bc`: `m_hitpoints -= info.damage` |
| `Zombie::Update` | `0xc3d7a0` | `void(Zombie*)` | vtable slot `0xe8`; `elapsed(+0x160) += scale * TimeMgr.dt` |
| `Plant::TakeDamage` | `0x1278a14` | `void(Plant*, DamageInfo&)` | `5Plant` slot `0x118`; no damage in plant-food state; `m_PlantHealth(+0xa4) -= info.damage`; `m_lastDamageType = info.flags` |
| `Plant::Update` | `0x12738f0` | `void(Plant*)` | `5Plant` slot `0xe8` (same slot as `Zombie::Update`); also a libSnowie hook target |
| `PlayerInfo::AddCoins` | `0x123e734` | `void(PlayerInfo*, int)` | field `c @+0x124`; callers: `CoinsAwardFulfiller`, `PresentTypeCoin` |
| `PlayerInfo::SpendCoins` | `0x123e78c` | `void(PlayerInfo*, int)` | `+0x124 -= min(coins, amount)` |
| `PlayerInfo::AddGems` | `0x1240514` | `void(PlayerInfo*, int, bool)` | field `g @+0x12c`; callers: `GemsAwardFulfiller`, `TutorialGrantUnusedFakeGemsAction` |
| `PlayerInfo::SpendGems` | `0x12405fc` | `void(PlayerInfo*, int)` | callers: `SeedChooser`, `PointOfLossModule` |
| `PlayerInfo::AddSprouts` | `0x1245590` | `void(PlayerInfo*, int)` | field `spr @+0x3c8`; callers: `SproutsAwardFulfiller`, `PresentTypeSprout` |
| `PlayerInfo::AddTickets` ("Iron Hands") | `0x123e870` | `void(PlayerInfo*, int, bool)` | field `t @+0x130`; callers: `TicketsAwardFulfiller`, `Board::OnCollectableCollected` |
| `Collectable::Update` | `0x64f0fc` | `void(Collectable*)` | slot `0xe8`, shared by every `Collectable*` class |
| `Collectable::Activate` | `0x64f998` | `void(Collectable*)` | slot `0x198`; fires the delegate that `Board` init (`0xa99d24`) binds to `Board::OnCollectableCollected 0xa9c5cc` |

`DamageInfo` layout: `+0x0` source pointer (read only when `flags & 5` at byte `+0x12`, null-checked), `+0x8 float damage`,
`+0x10 u64 flags`, then several `std::vector`s up to `0x80`. The game builds a zero-initialised `DamageInfo` itself
(`Zombie::Heal 0xc4779c`), so the mod's Kill All uses the same zeroed layout.

Globals: `TimeMgr* @0x256a010` (`now +0x24`, `dt +0x28`); `PlayerInfoMgr* @0x2569fa8` (`PlayerInfo* = vtbl[0x18](mgr)`);
`LawnApp*` through GOT `0x2511918`, `Board* = LawnApp+0x9a8`.

Every hooked function starts with plain prologue instructions. No branch targets fall inside its first 16 bytes, so
the Dobby trampoline region is safe.

## Feature map

| Menu control | Implementation | Status |
|---|---|---|
| Sun Multiplier 1–20x | `Board::AddSun`: `amount *= m` if `amount > 0` | ✅ |
| Seed Recharge Speed 1–20x | `GetCooldownDuration` result `/ m` | ✅ |
| Instant Recharge | duration → 0; `UpdateCooldown` clamps the pending end time to `now` | ✅ |
| Damage Multiplier 1–50x | `Zombie::TakeDamage`: `info.damage *= m`, restored after the call | ✅ (armor included) |
| One Hit Kill | `info.damage = 9999999` | ✅ |
| Plant Action Speed 1–10x | `Plant::Update`: dt scaled, and the next `m_launchTime` moves closer by `1/m` | ✅ |
| Zombie Speed 0–5x | `Zombie::Update`: `TimeMgr.dt` scaled for the call (0 = freeze) | ✅ |
| Global Game Speed | — | ⛔ omitted (no verified time-advance site) |
| Free Planting | `HasEnoughSun → true`, `SpendSun(0)`, `UpdateAffordable(sun = INT_MAX)` | ✅ |
| Auto-Collect | `Collectable::Update`: if flags have none of `0x10/0x20/0x40`, `state != 1` and `moveState < 3`, call `vtbl[0x198]` (same path as a tap) | ✅ |
| God Mode | `Plant::TakeDamage` returns early | ✅ (paths that destroy plants without damage, for example instant kills, are not blocked) |
| Infinite Plant Food | `Board.m_plantfoodCount` refilled to 3 every frame in `Board::Update` | ✅ |
| Plant Everywhere / 100% Shovel Refund | — | ⛔ omitted |
| Kill All Zombies | button → 0.25 s window; each `Zombie::Update` applies a zeroed `DamageInfo` with lethal damage | ✅ |
| Instant Win Level | — | ⛔ omitted (candidate `0xab0774` not proven) |
| Iron Hands Multiplier 1–20x / Add 100 Iron Hands | `PlayerInfo::AddTickets` amount × m; button calls it on the game thread | ✅ (Iron Hands = tickets, assumed: the name is only in the OBB) |
| Coin Multiplier 1–20x | `PlayerInfo::AddCoins` amount × m | ✅ |
| Add 50,000 Coins / 500 Gems / 50 Sprouts | button → `Board::Update` calls `AddCoins` / `AddGems(…, true)` / `AddSprouts` | ✅ (runs on the next in-level frame) |
| Free Shop / Spend Gems = 0 | `SpendGems(0)`, `SpendCoins(0)` | ✅ (shop affordability checks still apply) |
| Unlock All Plants & Costumes | — | ⛔ omitted |

Omitted features show as disabled `(unavailable)` controls in the menu. The native layer rejects values for them.
