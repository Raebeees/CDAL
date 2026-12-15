# Offline combat event mapping

IDs 380-394 are **checked offline** on 2976, 3392, 3424, 3446 and 3460. They locate native observation points. The later [opt-in implementation](#implemented-opt-in-subset-api-3) uses a limited subset for BSX/Lua observations; the original mapping alone adds no callable Lua game functions. No game process was opened for this work. Realm names below come from RTTI and native call paths; OS thread identity, FRAME affinity and gameplay coverage are **inferred**, pending the probes below.

The strongest client candidates are the decoded target-result handler (381), decoded death notification (387), and client revive implementation (391). They are richer observations than a raw stat delta. A complete `OnHit(attacker, target, weapon, damage, flags)` contract is **not established**: the weapon instance, applied damage and critical/block/parry meanings remain unknown. The mapped attack code is result post-processing, not a proven pre-damage resolver. Do not enable a public HIT event by labelling an arbitrary float as damage.

## Controlled action layers and projectile scope

Offline review of game images 1.0.0.3999 and 1.0.0.4014 followed the two direct calls from `ConditionData_ActionFrameTag::Evaluate` into the tag test and span collector. The control component has two layer slots. A combined selector in the native condition checks both. It does not imply a third layer. The checked reader in `bsx/lua/action_reader.hpp` validates the component displacements, layer loads, instance and descriptor chain, elapsed value, duration and span layout against original instructions. These checks use existing CDAL IDs and never invoke either callee.

A copied sample contains the clip time and the existing animation runtime's tag classifications. A clip can carry attack tags outside the sampled window. The recovery flag marks a matching span only. There is no established layer-to-body mapping, skill key, exact emission edge, cancellation result or damage result here. Compare [Action Inspector](../../bsx/lua/examples/action_inspector) against observed hits, interruptions, swaps and world changes before depending on the timings.

The game's own strings, including Korean action and projectile terms, and the stored slots for `pa::TrocTrCreateProjectileFromFrameEventReq::Slot2` and `pa::TrocTrStartActionReq::Slot2` lead to context-dependent request handling. `pa::ServerProjectileActorComponent::Slot54` concerns objects created for a projectile. `pa::ServerFrameEventAttack::Slot1` is a jump stub. None establishes a safe launch contract. The animation and action chart binary readers describe asset loading. Photo pose control can take over base layers and cannot establish combat-safe blending.

Before proposing a native emitter, independently verify a game-owned producer and consumer, their argument ownership, execution thread and cleanup on interruption. Compare successful releases with rejected actions, held casts and interrupted ones. Confirm distinct skill, source and projectile identities before attributing an impact. For playback, verify the live mask, blend weights, locomotion coexistence and restore path. The [API 10 visual helper](../guides/BSX_ABILITIES.md) uses existing VFX and collision queries only.

## Evidence and scope

Input images were the permitted `2976.cddump`, `1.0.0.3392.cddump`, `1.0.0.3424.exe`, `1.0.0.3446.exe`, and the day5 copy of `1.0.0.3460.exe`. The permitted 3392 EXE was absent, so its capture was used. All addresses below are RVAs. The catalog contains per-family byte signatures or an exact RTTI vtable/slot recipe. Each matching variant was checked to have one match, and every result was compared with the disassembled target. The [instruction witnesses](witnesses/COMBAT_MAPPING_WITNESSES.tsv) record 155 checks across the five builds, including caller edges, flag writes, lookup operands and RTTI slots. Signature uniqueness alone was not accepted as identity evidence.

The permitted mod survey and hook-map reports supplied leads: Damage Numbers and Show Enemy HP Bars With Damage Number hooks lead to existing ID 10; the parry mods lead to existing eligibility/counter hooks, including 156/215. Those are leads, not proof that an attack landed. Black Star's two extracted patterns were checked separately; their nonunique/unresolved results are recorded in the evidence appendix. No ASI was loaded or copied into this tree.

Two rejected mappings matter: the later server target-result sender at 3460 `02B0B130` is inlined into 2976 `028B0F30`, so it has no new cross-build function ID. A short prologue for the client handler matched unrelated 2976 `00E5CF10`; the checked 2976 target is `00451020`, called by `00B59496`. Longer family signatures replaced that false lead.

## Common observation rules

These are Windows x64 native contracts. `S` means RSP **at entry**, before pushes; arguments 5 onward are at `S+28`, `S+30`, and so on (hex). `p` is an opaque pointer, `u8/u32/u64` are unsigned integers and `i64` is signed. Native booleans consume only their low byte. Internal names assigned here describe checked behaviour; they are not recovered source names.

All actor/component/container pointers are borrowed. Existing native calls supply live objects, scoped references, definitions and thread-local simulation state. A reference does not lock actor fields. Copy actor keys under the appropriate native read/write scope and release scopes before callbacks. Never queue actor pointers, packet pointers, native scope objects or result-record pointers. A hook must preserve the full native call, return value, all flags and the original ordering; it must not perform a second native call to generate an event.

**Delivery design:** exact-build-gated CDAL typed detours copy bounded scalar payloads into a host-owned queue. Drain that queue on BSX FRAME for Lua. Record producer thread and a monotonic sequence, report queue loss, cancel pending records on world teardown, and never associate unrelated stat deltas by timestamp alone. Client realm does not prove FRAME-thread execution. The implemented subset below queues native subscribers too.

For the void candidates below, inspected code/callers do not supply or consume a meaningful scalar result; `void` is an **inferred source-level return type**. Integer output-pointer and AL-return contracts are checked. Preserve register argument positions even where a particular implementation ignores an argument.

## 380: ServerAttackActorComponent::PostProcessTargets

**Checked contract:** `i32* (p component, i32* result, p attack, p targets)`; RCX/RDX/R8/R9, no stack arguments. RTTI slot `+240` on every build. It writes zero to the native result and returns that pointer; this is not a per-target damage or success result. `targets+0` is the row array and `targets+8` a u32 count. Each row begins with a native target scope: actor at `+8`, valid byte at `+10`. The loop skips invalid rows. Row stride is **0x1F0 on 2976, 0x1F8 on the other four builds**.

**Checked sources:** `attack+78` is the attacker actor; actor key is actor `+60`. `attack+190 -> +48 -> u32[0]` supplies the skill definition key used in target notifications. Row `+1B8..+1D3` is a 28-byte result descriptor. Bit meanings, weapon instance and an applied-damage member are unresolved. The function sends result notifications, runs follow-up processing and mutates native result state. It is not a pure reader or a reliable once-per-attack site.

**Inferred context/helper sketch:** server simulation, `on("hit", callback)` after checked per-row processing, with an explicit phase if this server source is exposed. Entry can snapshot the already built rows, but neither entry nor return proves final damage. Do not call this function from Lua: list construction, owner scopes, lock ordering and side effects are native responsibilities. Never use a fixed row stride across builds.

## 381: ClientAttackActorComponent::HandleTargetResult

**Checked call shape:** `void (p target_attack_component, p decoded_result)`; RCX/RDX, no stack arguments. ID 382 calls it with `actor->components(+68)->attack(+80)` and a stack-owned decoded result. The component's owner at `+8` is the target. `u32[result+0]` is looked up as the attacker key; `u32[result+20]` is passed to the skill-definition lookup. The corresponding server packet builder copies the attacker key and skill key into those fields. The shared 28-byte descriptor occupies `+4..+1F`.

The rest of the record is build-dependent and opaque. In particular a float at `+28` participates in reaction processing; it is **not checked as damage**. Do not expose the raw structure as a stable Lua table or interpret descriptor masks as critical, blocked or parried. The handler looks up the source in a reference-owning client scope, applies actor-kind/validity gates and runs client reaction/presentation paths. It can return without applying a reaction, and has no success result.

**Inferred context/helper sketch:** client dispatch, a typed two-argument after detour for `on("hit", callback)`. Snapshot the stable keys/descriptor before the borrowed record expires, queue only after normal return, and call it a *target-result observation*. The required complete damage/weapon/flag semantics remain a release blocker. Calling it from a script would replay client effects without authoritative damage.

## 382: TrocTrPostProcessAttackResult_AttackTargetAck::Execute

**Checked contract:** `i32* (p request, i32* result, p envelope)` in RCX/RDX/R8; no stack arguments; returns `result`. It checks the native envelope, reads the payload pointer at `envelope+18`, deserializes target identity and the target-result record, resolves the target, then calls 381. It writes an error/result code and may return before the decoded handler. Envelope `+0` participates in native actor context; it is not a standalone network byte array.

**Inferred context/helper sketch:** client acknowledgement processing. Use this three-argument typed detour for diagnostic ordering and decode failures, not an additional HIT source alongside 381. An `on("hit", ...)` helper should consume 381's decoded copy once. A fabricated request/envelope is unsafe; validation, actor lifetime and serializer setup belong to native dispatch.

## 383: TrocTrPostProcessAttackResult_AttackTarget_SkillAck::Execute

**Checked contract:** the same three-argument `i32* (request, result, envelope)` envelope ABI; RTTI slot `+10`. It reads `envelope+18`, deserializes a different skill-target payload, and follows a separate native reaction path instead of calling 381. It writes `result` and returns that pointer. Its payload is **not** the layout accepted by 381.

**Inferred context/helper sketch:** client skill-result dispatch. Instrument before/after with a typed detour to measure whether this covers additional hit cases or duplicates ordinary target results. A future `on("hit", ...)` needs a separately checked decoder and duplicate policy before this path is included. Do not manufacture a skill packet or call the executor from Lua. Scalar skill-result payload semantics beyond the envelope ABI remain unresolved.

## 384: TrocTrPostProcessAttackResult_AttackerAck::Execute

**Checked contract:** `i32* (request, result, envelope)` in RCX/RDX/R8, no stack arguments; returns and writes `result`. It reads `envelope+18`, validates/deserializes an attacker-side record and dispatches separate native feedback. This is a different acknowledgement class from both target acknowledgements.

**Inferred context/helper sketch:** client attacker feedback. Use typed before/after diagnostics to correlate with 381/383; do not emit another OnHit solely because an attacker acknowledgement arrived. The full decoded attacker payload and exactly-once relation to target acknowledgements are unresolved. No direct Lua call is safe.

## 385: StatusComponent::ApplyHpDelta

**Checked contract:** `u8 (p stat_container, u64 native_time, i64 requested_delta, p source_actor_or_null, u8 f0, u8 f1, u8 f2, u8 f3, u8 f4, u8 f5, i64* out_hp)`. RCX/RDX/R8/R9 are the first four; six byte flags occupy `S+28..S+50`; `out_hp` is `S+58`. This is the separate stat container, **not the status actor component**. ID 10's HP branch calls this function, drops its selector argument and inserts an internal zero flag. Other callers can call it directly. It obtains native actor locking and definition data itself; that does not make arbitrary thread/context entry safe.

The AL return is the native update result. On the successful update path, `out_hp` receives the resulting HP row value, **not an applied-damage amount**. Early refusals need not write it. The routine also handles a secondary depletion/incapacitation path: word `status+272` on 2976 / `+292` later is set to `1` on that branch, versus `0x100` on the death branch. Thus ID 317's adjacent dead byte becomes 1 only on the latter branch. The post-update native record retains source key/time and sticky outcome bytes; it is not necessarily one event per hit.

**Inferred context/helper sketch:** current native simulation realm. A typed 11-argument before/after diagnostic can compare requested delta, AL and the conditionally written HP output with attack/death observations. This may support a future `on("health_changed", ...)`; it cannot independently establish OnHit or OnKill. Do not implement `game.stats.add` through this entry: client/server ownership, definitions and dispatch remain required, and the existing mutation helper stays disabled.

### Server damage records

Offline checks on 1.0.0.3999 and 1.0.0.4014 traced the server regeneration worker call (6510) into `StatChange::ApplyByKey` (2314). Server status slot 52 (5508) registers a record only when the thread has none. Slot 53 reads it. Slot 54 clears the matching record. ID 385 reads the active record to decide depletion and later records attribution and the outcome. Calling it through ID 10 without an active record can change HP before a fault.

In the per-actor pass, the direct call to `CharacterStaticStatus::Lookup` (6206) follows registration. On entry, R14 is the status component. RBP is RSP + 0x108, the worker return is at RBP + 0x68 and the record starts at RBP − 0x60. Its owner is at +0, status at +0x10, timestamp at +0x18 and registration result at +0x4C. The native epilogue finalizes the outcome. BSX uses the record for validation only and never manufactures or closes one. See [PF-159](../pitfalls/README.md#pf-159-arc-beacon-left-the-client-alive-at-zero-server-hp).

The experimental requested pass uses the same server function on the command drain (341). The worker supplies the target status, a pointer to a 32-bit result, game time and elapsed milliseconds. BSX passes zero elapsed. The terminal call (6511) must still lead to ID 10. The observer checks the BSX return site instead of the worker only during that call, then matches the saved result pointer, timestamp and elapsed value at RBP + 0x78, +0x80 and +0x88. The caller must receive its result pointer back with a zero result. A clean pass with no claim may leave the request for the timer. A fault disables further requested passes for the session. Check timing, regeneration and notification delivery in live play. An offline frame check cannot establish scheduling or all effects of an extra pass.

## 386: CommonStatusActorComponent::HandleDead

**Checked contract:** `i32* (p victim_status, i32* result, p nullable_source_actor, u8 reason, u8 flag_a, u8 flag_b, u8 flag_c, p native_record)`. RCX/RDX/R8/R9 then `S+28/+30/+38/+40`; returns `result`, writes zero on the completed path. This ID resolves to the actual body (possibly relocated by protection), not necessarily the original low-RVA jump thunk.

It acquires/releases the victim actor's native write scope, writes word `status+272/+292 = 0x100`, then dispatches virtual callbacks. With a nonnull source it calls slot `+300` on 2976 / `+2F8` later (server implementation 388). It then calls `+308` / `+300` (server implementation 389) regardless of source. Already-dead input does **not** suppress all callbacks. The reason and three byte flags are opaque. The final native record pointer is required; its complete layout is unresolved.

**Inferred context/helper sketch:** common client/server implementation, not a single realm. A typed eight-argument detour can observe death handling with checked owner identity, but an entry/exit dead-byte edge at this function alone cannot cover every death: HP processing can already set that byte in 385. `on("death", ...)` needs per-actor/world-generation transition tracking and a validated notification policy. The client source 387 is a candidate for deferred Lua; tracing must establish whether another client mirror has already applied its dead byte. Calling this to implement `game.actor.kill` is unsafe: it can issue repeated notifications and requires a constructed native record and valid attribution context.

## 387: ClientStatusActorComponent::HandleDeadNotification

**Checked contract:** `i32* (p victim_status, i32* result, u32 source_key, u8 reason, u8 flag_a, u64 native_time, u8 flag_b)`; RCX/RDX/R8D/R9B then `S+28/+30/+38`. Returns `result`. ID 390 resolves the victim and supplies these decoded fields. This handler resolves `source_key` through the client actor manager with a reference-owning scope; invalid lookup is converted to null. It constructs a zeroed local record and calls 386, forwarding its seventh argument as 386's `flag_a`, fifth as `flag_b`, and zero as `flag_c`. It also updates client bookkeeping involving the controlled actor. The original numeric source key may therefore be available when no source actor is loaded. Interpreting the decoded u64 as time is inferred; its width and forwarding are checked, but a hook must preserve it as an opaque native scalar until that interpretation is confirmed.

**Inferred context/helper sketch:** client notification, typed seven-argument after detour for `on("death", callback)` and a derived `on("kill", callback)`. Payload: victim key from `status+8 -> actor+60`, original source key, reason/flags, native time, and known/unknown attribution status. Only a checked dead transition plus normal native completion should qualify as a new death; error code alone is insufficient because 386 can repeat callbacks. A nonzero source key is not yet a proven player/owner killer key. Queue scalar copies; never retain the scoped source pointer. No standalone Lua mutation call.

## 388: ServerStatusActorComponent::NotifyAttributedDeath

**Checked contract:** `void (p victim_status, p nonnull_source_actor, u8 reason, u64 native_time, u8 flag_a, u8 flag_b, p native_record)`; RCX/RDX/R8B/R9 and `S+28/+30/+38`. The checked caller is 386's source-present virtual callback, slot `+300` on 2976 / `+2F8` later. It asks for another actor scope and conditionally substitutes the scope's actor for the source before downstream attribution processing. The actor-scope substitution is checked; interpreting it as ultimate killer/owner credit is **inferred**. It performs multiple follow-up notifications and actor-dependent side effects.

**Inferred context/helper sketch:** server attribution observation, typed seven-argument detour. Useful to validate the killer field of `on("kill", ...)`, particularly projectiles, summons, ownership and self-kills. Entry source and normalized downstream actor must be logged separately. It is a callback on the **victim's status**, not a ready-made killer notification. Do not call it from Lua or emit a second kill event independently of 387/386.

## 389: ServerStatusActorComponent::NotifyDead

**Checked contract:** `void (p victim_status, p nullable_source_actor, u64 native_time, u8 reason, u8 flag_a)`; RCX/RDX/R8/R9B and `S+28`. Slot `+308` on 2976 / `+300` later is called by 386 even without a source. The implementation reads victim owner `status+8`, native time/context and status state, runs several follow-up routines and changes native state. Some forwarded arguments are not consumed by this override; preserve their ABI positions.

**Inferred context/helper sketch:** server death follow-up, five-argument diagnostic detour for ordering relative to 388 and the client death acknowledgement. A single universal death-broadcast producer and exactly-once loot relation are **not established** by this entry. It cannot safely implement a script-side death notification or respawn operation.

## 390: TrocTrNotifyHandleDeadAck::Execute

**Checked contract:** `i32* (request, result, envelope)`, RCX/RDX/R8, no stack arguments. It checks length/envelope/request gates, reads `envelope+18`, decodes target key, source key, reason, byte flags and native time, resolves target context, obtains the status component through `actor+68 -> +20`, and calls 387. Returns/writes `result`; failed or ignored dispatch is not a death.

**Inferred context/helper sketch:** client death dispatch. Typed before/after diagnostics can establish ordering and measure discarded notifications. Future `on("death", ...)` should use 387's decoded arguments rather than decoding this wire representation in a plugin. Do not instantiate native requests or envelopes from Lua.

## 391: ClientStatusActorComponent::Revive

**Checked call shape:** `i32* (p status, i32* result, u64 native_time)` in RCX/RDX/R8; no stack arguments; RTTI slot `+170`. The native caller forwards the third argument, although this client override does not consume it. It acquires the actor's native write scope, restores status-related state and clears dead byte `+273` on 2976 / `+293` later and the adjacent incapacitation byte. It writes zero to `result` and returns that pointer on completion. The notification chain from 393 reaches this implementation on all five builds.

**Inferred context/helper sketch:** client revive completion, typed three-argument after detour for `on("revive", callback)`, restricted to a tracked dead-to-not-dead transition and a copied controlled-player key when requesting player-only delivery. A cleared dead byte alone is not the full alive predicate. This is not proof that the player has spawned, moved to the destination, or regained control. Do not call it to implement resurrection: client restoration alone cannot perform the server operation.

## 392: ServerStatusActorComponent::Revive

**Checked contract:** `i32* (p status, i32* result, u64 native_time)`, RCX/RDX/R8, no stack arguments; RTTI slot `+170`. It first obtains a native owning scope for `status+8` and can refuse through `result`. On the completed path it restores status/HP-related state, clears dead and adjacent incapacitation bytes, runs native callbacks and sends a notification, then writes zero and returns `result`. Timestamp units are inferred; preserve the native value.

**Inferred context/helper sketch:** server revive operation. Typed before/after diagnostics correlate server restoration with 393/391. This is a candidate for a future approved `game.player.revive()` only after owner/context construction, dispatch thread, request policy and world lifecycle are established. None is implemented here; do not call the client or server override with a guessed status pointer.

## 393: TrocTrNotifyHandleReviveAck::Execute

**Checked contract:** `i32* (request, result, envelope)`, RCX/RDX/R8, no stack arguments, output-pointer return. It validates/deserializes `envelope+18`, finds the affected actor, then its native handler reaches 391 through one wrapper. The witness table records that call chain on each build. This notification is separate from `TrocTrReviveAck`, the acknowledgement of a revive request.

**Inferred context/helper sketch:** client notification. Use typed before/after diagnostics to establish which player revival routes reach 391. `on("revive", ...)` should not be emitted at both sites. No Respawn/WorldReady event follows automatically from either acknowledgement. No direct Lua invocation.

## 394: TrocTrProcessLootingDeadDropOnceTimer::Execute

**Checked contract:** `i32* (request, result, envelope)`, RCX/RDX/R8, no stack arguments, output-pointer return. It reads `u32[envelope->payload(+18)+3]`, resolves that actor in the server registry, checks the native scope valid byte, and routes to the actor's `components(+68)->+C8` component. It passes the actor/context from `envelope+0`, a writable local result, and zero flag arguments to the downstream routine. A zero key, absent actor or component can produce no work; a normal return/zero result does not prove an item dropped.

**Inferred context/helper sketch:** a delayed server dead-drop/looting trigger, supported by the RTTI class name and native lookup. Use a three-argument diagnostic detour to relate it to death and observe failures. A future `on("loot_drop", ...)` would still need a downstream committed-item observation. This is neither a universal OnKill source nor a safe `game.actor.drop_loot()` helper; timer/envelope ownership and inventory effects are native responsibilities.

## Proposed event contracts

The following table records the original research proposals. Only the narrower opt-in subset below is implemented; unresolved fields remain omitted.

| Proposed observation | Hook and typed phase | Scalar payload sources | Thread and delivery | Remaining blocker |
|---|---|---|---|---|
| OnHit / target result | 381, two-argument after; 380 server correlation; 383 coverage probe | target component owner key; attacker `result+0`; skill definition `+20`; opaque descriptor `+4..+1F` | Client inferred; owned copy queued to FRAME | Applied damage, weapon instance, critical/blocked/parried flags, skill-path coverage, duplicate policy |
| OnDeath | 387, seven-argument after, checked dead transition | victim owner key; source-key argument; reason/flags/time; native result and old/new dead state | Client inferred; queue to FRAME | Actor-key generations, missing source, repeat/save-load behaviour, scope-safe key/dead sampling |
| OnKill | Derived once from the same accepted death; 388 attribution probe | victim key, raw source key, separately validated credited-killer key | Same queue/sequence as OnDeath | Projectile/summon/owner attribution; do not assume raw source means player killer |
| Player OnRevive | 391, three-argument after, player-key match and dead-to-not-dead transition | player key; transition; result; forwarded native time only if valid at this caller | Client inferred; queue to FRAME | Full alive state and control restoration; repeat notifications |
| Player respawn | No qualified complete hook | Old/new player keys plus revival/loading/position observations, if proven | Unresolved | Replacement actor, save/reload, relocation and world-ready ordering; no new event 9 |
| Combat state | Existing ID 80, event 15 before / event 24 after | Existing HUD/requested boolean contract | Existing caller-thread contract; Lua needs its documented dispatch | No change here; HUD setter calls are not deduplicated combat transitions |

A maintainer's in-game 3460 run observed ID 10 on the server simulation thread. That single observation was not repeated for this map. It must not be generalized to every call of 385, to every build, or to the client acknowledgement paths. Keep raw STAT_CHANGE and semantic target-result observations separate.

## Implemented opt-in subset (API 3)

BSX API 3 adds HIT 26, DEATH 27 and REVIVE 28; KEY uses event 25. No new CDAL IDs are needed. See the [native payload and installation contract](../../bsx/EVENTS.md#combat-events-api-3) and [Lua fields](../../bsx/lua/README.md#combat-observations-native-bsx-api-3).

**Checked afresh on all five images:** 130 disassembled instruction witnesses in [COMBAT_EVENTS_WITNESSES.tsv](witnesses/COMBAT_EVENTS_WITNESSES.tsv), including client-handler owner/key/skill operands, acknowledgement calls and death stack arguments, common death writes, revive writes/results, and read-scope acquire/release operands. Input SHA-256 and PE identities were also checked. The permitted 3392 EXE was absent; its permitted capture was used. The original fingerprint/address matrix above still applies. The full disassembly and the read-only verifier ran outside the repository.

| Implemented operation | IDs / checked layout | Evidence boundary |
|---|---|---|
| HIT snapshot | 381; component owner `+8`; decoded attacker `+0`, skill `+0x20`; Actor::Key 306 | `void(component, result)` return is source-level inference; no success/damage interpretation |
| Death snapshot | 387; status owner `+8`; Actor::Key 306; DeadFlag 317 (`+0x273` on 2976, `+0x293` later) | Seven arguments forwarded, including all three stack arguments. Normal zero result plus sampled `0 -> nonzero` dead state required |
| Revive snapshot | 391; same owner/key/dead fields | Three arguments forwarded. Normal zero result plus sampled `nonzero -> 0` required; full alive predicate is unknown |
| Scoped reads | ReadLockScope::Acquire 319; borrowed actor lock pointer `+8`; lock vtable release `+0x20` with mode 1 | Checked constructor/native release instructions; no scope is queued or retained across the chain/callback. Reentrancy at these detour boundaries is inferred until traced |

Owner/lock members and release slot are named constants without offset IDs, supported by the checked instructions. Every used function address comes from CDAL; offset IDs 306/317 are resolved and checked, not replaced by constants. The native caller supplies the lifetime-owning context. This adapter does not enumerate actors, reacquire references later, or resolve a source key into a guessed killer.

Client sources are used exclusively; neither a server simulation thread nor a client acknowledgement establishes FRAME affinity. Both C and Lua callbacks receive only scalar copies on a later FRAME. Lifecycle observers 33/41/39/37 (and selector offsets 199/200) are required. Save/load-request entries and title ticks advance a cancellation epoch, discard queued/in-flight old captures and logically reset per-key transition state. A callback already admitted may finish. There is no WORLD_READY dependency or stat-mutation change.

Only 381 supplies HIT observations; 383's separate skill path is deliberately excluded pending its decoder/duplicate evidence. No damage, weapon, critical/block/parry or credited-killer field is exposed. Death's `source_key` is raw source identity, so no KILL event is derived. HP can mark a victim before 387 starts: an already-dead first sighting is suppressed instead of inventing an edge. Keys reused within an epoch, missed sampling and actor-tracker saturation can also undercount. The bounded queue reports drops. These limits require the following probes; opt-in is not gameplay validation.

## Required in-game probes

1. At 380/381/382/383/384 and existing 10, log build, module+RVA, OS thread ID, FRAME thread ID, per-thread call depth, sequence, native time, actor keys and return phase. Use one ordinary hit, multi-target/area hit, damage-over-time tick, fall damage and no-damage interaction. Establish coverage and ordering before correlating damage. Do not pair by time alone.
2. At 381, record the stable descriptor and bounded build-specific raw result bytes during normal, critical, guard, perfect parry and dodge cases. At 385 record requested delta, AL, and output HP only when written, with old/new HP read under native scopes. Match these against visible HP changes; distinguish mitigation, absorbed damage and requested delta. Identify the actual weapon instance separately from skill definition.
3. At 386/387/388/389/390, record dead byte before/after, raw source key, source and normalized attribution actor keys, flags/reason, native result, producer thread, world generation and sequence. Exercise player kill, NPC kill, self/environment death, projectile/summon kill, unloaded killer and repeated death notification. Demonstrate exactly one accepted death; establish credited-killer evidence separately before deriving a future kill event.
4. At 394 and the downstream loot completion, record target key, context actor key, native result, thread and actual created item identities. Check delayed drops, no-loot actors and repeated timer delivery; this timer alone is not item-creation proof.
5. At 392/393/391, existing save/loading events and FRAME, log old/new controlled-player key, dead/alive predicates, native result, transform and control availability. Test same-actor revive, checkpoint respawn, replacement actor and load/save restoration. Only then distinguish OnRevive from OnRespawn. WORLD_READY retains its separate opt-in/readiness contract.
6. Stress the preview queue with world teardown, missing actors, bursts and callback faults. Check bounded storage, loss reporting, lifecycle cancellation, ordering and that no Lua callback runs on the producer's simulation thread.

## Address matrix

| ID / symbol | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| 380 `ServerAttackActorComponent::PostProcessTargets` | `028B0F30` | `02B04480` | `02B057E0` | `02B06F70` | `02B0A530` |
| 381 `ClientAttackActorComponent::HandleTargetResult` | `00451020` | `004F48C0` | `004F4BC0` | `004F4C30` | `004F55F0` |
| 382 `TrocTrPostProcessAttackResult_AttackTargetAck::Execute` | `00B59280` | `00C63420` | `00C63C20` | `00C63CE0` | `00C65010` |
| 383 `TrocTrPostProcessAttackResult_AttackTarget_SkillAck::Execute` | `00B595E0` | `00C638B0` | `00C640B0` | `00C64170` | `00C654A0` |
| 384 `TrocTrPostProcessAttackResult_AttackerAck::Execute` | `00B58F50` | `00C62FB0` | `00C637B0` | `00C63870` | `00C64BA0` |
| 385 `StatusComponent::ApplyHpDelta` | `017AC040` | `018DE710` | `018DF970` | `018E0540` | `018E3650` |
| 386 `CommonStatusActorComponent::HandleDead` | `0C76CF30` | `0B732A50` | `0B86E470` | `0B6E6E30` | `0B5293B0` |
| 387 `ClientStatusActorComponent::HandleDeadNotification` | `0902F790` | `08FF38F0` | `09150BF0` | `08F552F0` | `08E75470` |
| 388 `ServerStatusActorComponent::NotifyAttributedDeath` | `02941D60` | `02BA58D0` | `02BA7050` | `02BA89A0` | `02BABF00` |
| 389 `ServerStatusActorComponent::NotifyDead` | `02942350` | `02BA5EB0` | `02BA7630` | `02BA8F80` | `02BAC4E0` |
| 390 `TrocTrNotifyHandleDeadAck::Execute` | `00B764A0` | `00C869B0` | `00C871B0` | `00C87270` | `00C885A0` |
| 391 `ClientStatusActorComponent::Revive` | `0062E550` | `006ECE80` | `006ED700` | `006ED6F0` | `006EE230` |
| 392 `ServerStatusActorComponent::Revive` | `02946F00` | `02BAB720` | `02BACEA0` | `02BAE7F0` | `02BB20C0` |
| 393 `TrocTrNotifyHandleReviveAck::Execute` | `00B76D40` | `00C87300` | `00C87B00` | `00C87BC0` | `00C88EF0` |
| 394 `TrocTrProcessLootingDeadDropOnceTimer::Execute` | `02C31430` | `02EC7B80` | `02EC9380` | `02ECACD0` | `02ECE820` |

## Black Star pattern check

**Checked:** two string signatures extracted read-only from `BlackStarDamageAmplifier.asi` V1.0. They do not identify a unique site on any checked build. No conclusion about its runtime fallback behaviour is implied.

| Pattern | 2976 matches | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| `48 89 5C 24 18 4C 89 4C 24 20 48 89 54 24 10 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 20 FE FF FF 48 81 EC E0 02 00 00` | 0 | 0 | 0 | 0 | 0 |
| `48 89 5C 24 ?? 4C 89 4C 24 ?? 48 89 54 24 ?? 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 ?? ?? ?? ?? 48 81 EC ?? ?? ?? ??` | 20 | 17 | 17 | 17 | 17 |


## Input fingerprints

| Build | Bytes | SHA-256 |
|---|---:|---|
| 2976 | 389722112 | `c2543079f48acf02cc51cf6e165482d379592bc51927a49a06dc813ec3921a9a` |
| 3392 | 339058688 | `fc69f3a905f6739700aecf373ef8a6f732c59ec5befdc81b5df1d239cf21a709` |
| 3424 | 336264088 | `d4855c08998638f07fa8fae08bd6249261f10c8fec2215effc29cb339e7fa525` |
| 3446 | 332786072 | `fec07be1b725a46624d31fcd74bf3730ea809765226cea6bde01607ab2d79f66` |
| 3460 | 329084312 | `4e38ce1d8fe98eee7be0e26026a1d24ea6a17e80aa88e906b5f3ed553af11f63` |

## Perfect guard and evade window

**Result: a timing-only adjustment is identifiable inside ID 156, but a complete, controlled-defender-only millisecond policy at one adjustment site is not established. Keep `game.combat.just_window` unavailable.** This is a research/ID handoff, not a Lua implementation. In particular, the later builds have another timing path that does not call 156, and the conversion from attack phase to elapsed milliseconds remains unknown. Do not replace either limitation with an unconditional success return.

**Checked evidence:** all five permitted images were disassembled again, including 2976's chained function ranges, both calls to 156, their enclosing caller, its native parent and RTTI, timing/range initializers and existing controlled-actor offset recipes. The fingerprints in the preceding table were reproduced. The absent 3392 EXE was replaced by the explicitly permitted 3392 capture; 3460 came from the day-6 `bin` copy. [Instruction/data witnesses](witnesses/COMBAT_JUST_WINDOW_WITNESSES.tsv) give exact RVAs and bytes. The four later 156 bodies are identical after masking relative branches/calls and RIP displacements; normalized SHA-256 is `e08e33979ba6b0c4cb59df624debf512022af58f70221f886c2c6060cec2635d`. Masking establishes structural equality, not semantic identity of every called helper. No game process, live data or ASI was loaded.

All addresses in this section are **RVAs**, including mod addresses, which are relative to the named ASI. Names assigned to these new IDs describe the checked code. Statements marked **inferred** are not prerequisites that a later adapter may silently assume.

### ID 156 ABI and two different results

**Checked on every listed build:** Windows x64, five arguments, one stack argument, logical return in **AL**. Preserve the complete call once, including the floating-point argument's positional register. The existing prototype remains valid; its former *defender combat object* description was wrong and is corrected in the catalog.

| Argument | Native location | Checked meaning |
|---|---|---|
| combat | RCX | Combat object of the nearby **attacker**, obtained by the caller as `[[attacker+0x68]+0x40]+0xC0` |
| position | RDX | Pointer to the **defender** position; planar comparison reads float x at `+0`, z at `+8` |
| range | XMM2.low f32 | Extra radial allowance derived from the defender; not a timing parameter |
| mode | R9B | Native callers pass 1 for guard, then 0 for evade; other values are not an API contract |
| timing | entry RSP+0x28 | Writable one-byte bool-out. The native caller initializes it to false separately before each call. No null-pointer guarantee |
| return | AL | Native eligibility/range result, independent of bool-out; it is not proof that damage was blocked or a perfect animation played |

| Build | 156 entry | Guard call | Evade call | Native range compare | Timing compare (591) |
|---|---|---|---|---|---|
| 2976 | `008738B0` | `00A3119B` | `00A31211` | `00873BC5` | `00873A94` |
| 3392 | `00956BB0` | `00B36EB3` | `00B36F02` | `009570ED` | `009571BE` |
| 3424 | `009573E0` | `00B376B3` | `00B37702` | `0095791D` | `009579EE` |
| 3446 | `00957410` | `00B37773` | `00B377C2` | `0095794D` | `00957A1E` |
| 3460 | `00957F50` | `00B38183` | `00B381D2` | `0095848D` | `0095855E` |

**Checked 2976:** a selected action-mask bit sets an eligibility latch *before* the event-row loop. Missing/nonoverlapping timing rows do not clear that latch. Matching overlapping rows write bool-out; subsequent matching rows can overwrite it. After both action slots, the latch permits a planar range test, which supplies AL. Consequently AL=1 can leave bool-out untouched; AL=0 from range failure can coexist with an already-written bool-out. Preserve those combinations and the caller's AL gate. The output is not an accumulated OR of timing successes.

**Checked 3392/3424/3446/3460:** the function validates and copies action state under native read scopes, checks each row's mode/difficulty and interval, then evaluates its native shape/fallback range. The first passing row writes bool-out and returns AL=1. Exhaustion returns AL=0 without writing bool-out. Failed attack/resource/shape lookup, interval and range paths remain native. Do not perform a second evaluation, change candidate ordering, or treat the output as an output that is always written.

For finite inputs, the checked interval branches reject when `previous > current` or `end <= start`; they also reject when `start > previous && start >= current`, or when `previous >= end && current >= end`. Retain the actual floating-point branches for unordered/nonfinite inputs rather than replacing them with a guessed interval predicate.

### Timing sources, modes and units

**Checked on all five:** the selected action state supplies float previous/current phase at `+0x20/+0x24`. Each resource row supplies float start/end at `+0/+4`. The timing bool is the strict comparison:

```text
threshold = end - (end - start) * live_fraction
timing = current > threshold
```

There is no fixed millisecond duration in that expression. The native static initializer writes **0.5** to the live fraction and its adjacent `+4` default copy. `0.5` is **dimensionless**. A zero in an uninitialized disk image is not its runtime default. The same fraction applies to both modes.

| Checked source | 2976 | 3392 / 3424 / 3446 / 3460 |
|---|---|---|
| Action slots | Combat object's `+0x28` context, slots at context `+0x88/+0x90`; associated component gate uses state `+0x110` | Same context/slots; gate uses `+0x118`, with additional resource-valid byte checks at `+0x111` |
| Timing row source | State `+0x18` points to resource R; header `R+0x38`, byte count `header+0x6A`, u16 byte offset `header+0x68`, blob pointer `R+0x48` | Resource R from copied state `+0x18`; header `R+0x28`, byte count `header+0x9A`, u16 byte offset `header+0x98`, blob pointer `R+0x38` |
| Row address | `blob + byte_offset + index*12` | `blob + byte_offset + index*16` |
| Guard versus evade | Difficulty clamped to integer 0..2. Guard selects event kinds `1F/20/21`; evade `22/23/24`. State `+0xD0` bitset and row byte `+8` must match the selected kind | Row byte `+8` equals mode (1 guard, 0 evade); row byte `+9` equals clamped difficulty 0..2 |
| Additional row fields | Not the later row ABI | `+0xA/+0xB` select optional native shape processing; `+0xC/+0xD` feed the native shape lookup. Missing required objects skip the row |

The 2976 kind tables are at `055B57B8` (guard) and `055B57B4` (evade). Its row and interval checks are at `00873A2E` and `00873A4B`; the later corresponding 3460 sites are `00958277..00958285` and `0095828B..009582C3`. These operands are checked on each later build by the matching complete body, not copied from 2976.

**Units boundary:** the row floats and action-phase floats are checked as quantities in the same native phase domain. Seconds are **inferred**, not verified. Their producer/asset conversion, animation-speed scaling and relation to wall time have not been traced end to end on all five builds. There is no proven `guard_ms / 1000` or `evade_ms / 1000` conversion here. The `1000.0` multiplication visible elsewhere in 156 and its caller reconstructs x/z world coordinates from a sector word and local float; it is **not timing evidence**. The resource's serialized row name/key and a numeric stat affecting its times are also unresolved. Do not label a phase difference as milliseconds.

**Checked native range:** squared x/z distance is compared with `(native_radius + defender_allowance + 2.5)^2`. Later builds can obtain the radius/position through a row-selected native shape; their fallback uses the attacker position/radius. The host must preserve both paths, every lookup and every failure. The constants below are spatial values, not timing windows.

| Build | Fraction data (592) | Fraction initializer store | Spatial allowance data | Spatial initializer store |
|---|---|---|---|---|
| 2976 | `06CB4F28` | `000EB423` | `06CB4ED8` | `000EB343` |
| 3392 | `070F2438` | `000FADD3` | `070F23E8` | `000FACD3` |
| 3424 | `070F4268` | `000FADD3` | `070F4218` | `000FACD3` |
| 3446 | `070F7258` | `000FADD3` | `070F7208` | `000FACD3` |
| 3460 | `070FB368` | `000FADD3` | `070FB318` | `000FACD3` |

### Defender identity and the additional timing path

**Checked:** 590 receives the target component in RCX and retains it in R13. Its owner at offset **593 = 8** supplies the defender position, radius and key. R14 later holds each nearby attacker; the argument to 156 therefore cannot identify the controlled defender. RDX at 590 entry is the native spatial-query context, not that defender. No new prototype is attached to 590 because its context/return contract is incompletely classified; it is an observation anchor, not a callable helper.

The immediate parent is `ClientTargetActorComponent` RTTI slot `+0x108`. Before calling 590 it checks actor virtual predicates `+0x108/+0x178` and the dead byte. The checked ClientActor `+0x178` implementation tests `actor+0xA0 == WorldSystem->ActorManager(+0x30)->User(+0x58)` and nonzero `actor+0x94`. This establishes the native local-user association check; **it does not prove equality to the currently controlled actor across possession/character switches**.

| Build | Candidate update (590) | Parent | ClientActor local-user predicate |
|---|---|---|---|
| 2976 | `00A30DA0` | `00A26A60` | `004FE260` |
| 3392 | `00B36A40` | `00B2C330` | `005B1840` |
| 3424 | `00B37240` | `00B2CB30` | `005B20D0` |
| 3446 | `00B37300` | `00B2CBF0` | `005B2140` |
| 3460 | `00B37D10` | `00B2D600` | `005B2B20` |

**Proposed identity rule, pending live ownership/reentrancy validation:** observe 590, read its borrowed owner only under the existing native lifetime/read rules, and compare with the fresh controlled actor through existing IDs 1/193/194. The independent user-actor controlled pointer (191) must agree when used. Those existing offset recipes were rechecked on all five images. Carry only a bounded, nesting-safe thread-local observation across the original chain; an unknown/stale owner, changed world generation, mismatch or nested unbound call gets native behavior. Never cache the first object seen at 156 as the player, identify the defender by position equality, reacquire an already-held lock, or dispatch Lua from either native site. This is a design requirement, not a validated host adapter.

**Checked later-build path:** after the actor loop, 590 also evaluates copied 16-byte records from the defender's combat object `+0x40` array / `+0x48` count. It tests record type byte `+0xC`, flags at `+0xD/+0xE`, scalar `t` at `+8`, and actor key at `+0`. Type 6 requires `t <= L6` and marks timing when `t <= L6*fraction`; type 2 similarly uses L2. Types 6/2 are **not guard/evade mode tags**: the separate flags/input gates can send a record's result to guard, evade or both. Other types retain their own native handling. Publication uses component keys `+0x230/+0x234` and timing bytes `+0x238/+0x239`, keeping the first selected candidate. These are candidate observations, not a confirmed parry outcome.

| Build | L6 difficulty 0 / 1 / 2 | L2 difficulty 0 / 1 / 2 | Shared-fraction read in 590 |
|---|---|---|---|
| 2976 | No copied-record loop in this caller | No copied-record loop in this caller | None |
| 3392 | `071027A8 / 071027F8 / 07102848` | `07102898 / 071028E8 / 07102938` | `00B36FE3` |
| 3424 | `071045D8 / 07104628 / 07104678` | `071046C8 / 07104718 / 07104768` | `00B377E3` |
| 3446 | `071075C8 / 07107618 / 07107668` | `071076B8 / 07107708 / 07107758` | `00B378A3` |
| 3460 | `0710B6D8 / 0710B728 / 0710B778` | `0710B7C8 / 0710B818 / 0710B868` | `00B382B3` |

**Checked constants on each later build:** L6 defaults are `2.0 / 1.5 / 1.0`; L2 defaults `0.2 / 0.15 / 0.1`. Their initializer stores are respectively `0012E4A3 / 0012E5A3 / 0012E6A3` and `0012E7A3 / 0012E8A3 / 0012E9A3`. The scalar's producer and its units remain unresolved; a remaining-time/impact-time interpretation is **inferred**. Calling it an input-age timer, damage, or milliseconds is not justified by these consumers.

### What the inspected mods change

**Checked statically in the exact files selected by the matrix rows:**

| Mod / local version | ASI RVA evidence | Behavior, distinct from a bounded window policy |
|---|---|---|
| Ultra Parry and Dodge 607, `5041-0.1.2/files/parry-evade.asi` | Finalizer `000060A0`, range promotion `0000617F..000061BD` | Uses per-mode configuration and a captured distance-squared sample. Can promote native false to true within configured assist range; on an accepted native/assist result writes bool-out true. INI defaults are GuardAssist/EvadeAssist Range=2.5, not milliseconds |
| Ultra Parry and Dodge continued 2987, `14780-2.01.00/files/parry-evade.asi` | Native call `0000359A`, tail to finalizer `000035FA`, finalizer `000049F0`, output stores `00004A90/00004BBE` | Forwards the five arguments, then uses mode/thread-local sample/configuration to override the result/output. An enabled in-range assist can succeed when original AL was false; original true can also force timing true. Missing sample and native failure handling are therefore not the proposed native-preserving policy |

Their internal tags `0x1F/0x20` for guard/evade are not the native 2976 difficulty-dependent event-kind table. No compatibility pass for these ASIs on the five game builds is claimed, and their source-lock/thread/sample mechanisms are not proof of controlled-defender ownership. The inspected README/INI descriptions do not establish a native timing contract.

Checked ASI SHA-256, respectively: `d233204b90db962437219e1cbc86463d8221aa315f79634384404595f19354eb`, `78ca827e717a9eb696eb65aaf49e751e0d68e2c7051b8b0843f3c272528ce0b1`. Only bytes/configuration were read; no mod was copied or executed.

### IDs and exact handoff policy

**Checked additions:** 590 `ClientTargetActorComponent::UpdateJustCandidates` (function), 591 `Combat::JustTimingCompare` (code), 592 `Combat::JustTimingFraction` (data), and 593 `ClientTargetActorComponent::Owner` (offset, **8 on all five**). Their addresses are in the tables above. Every successful signature/recipe variant has exactly one match and produces the disassembled site on all five builds. The owner recipes include an exact instruction expectation after following the native call. IDs **594-599 remain unallocated**. No BSX ABI, Lua host implementation or native calling permission is added.

**Separation result:** on the ID-156 path alone, changing only XMM2.low at 591 changes its timing comparison without changing its native AL/range decision. This is one *candidate adjustment site*, with different register/stack contracts on 2976 and later builds. It still needs the defender context from 590/593. It does not cover the later copied-record path. Changing 592 globally would reach both paths but lose defender locality and independent guard/evade control. Overriding AL/output after 156 loses the original timing evidence; overriding final candidate flags after 590 loses the selected record's phase evidence. None satisfies the requested complete one-site contract. This is a bounded negative result, not a proof that a future adapter with additional mapped sites is impossible.

**Required behavior for the parallel policy job now:** keep the helper absent, or return unavailable with `just-window milliseconds and complete controlled-defender timing are not verified`. A nonzero request must not install a hook, read game pointers, change global data, force output/AL, or fall back to the existing mods' behavior. An all-zero reset may clear only host-owned policy state. IDs being resolvable does not remove this refusal.

**Proposed eventual public contract, contingent on closing the blockers:** `game.combat.just_window{guard_ms=G, evade_ms=E}` takes exactly two finite integer values **0..250 inclusive**. They mean additional milliseconds at the early edge of the existing perfect tail, not total window duration, range or automatic input; 0 leaves that mode native. These bounds are a conservative **host design choice**, not a proven safe engine range. Reject fractional, negative, nonfinite, missing or unknown fields. Do not silently clamp. If a phase-to-ms conversion is proven, the ID-156-only threshold would be `max(start, native_threshold - converted_extension)`, never later than the native threshold. Apply it only with finite operands, `end > start`, fraction in `[0, 1]`, a finite nonnegative converted extension and an adjusted threshold no greater than the native threshold; otherwise leave the native comparison untouched. Preserve native true results. A future complete implementation must separately map the copied-record path and revise the one-site requirement explicitly before enabling this contract.

Preserve native mode/difficulty selection, interval and geometry checks, action/resource/actor eligibility, native inputs, candidate order, bool-output write/no-write behavior, AL, non-timing failures, lock/ref cleanup and every unrelated defender. Changes approval, exact-build witnesses, single policy ownership/conflict refusal, immutable native snapshots, bounded nesting, reload/fault cancellation and world/controlled-actor invalidation remain required. No Lua callback may run on these detours. No writes to shared fractions, resource rows, range limits or saved actor state are authorized by this mapping.

### Remaining checks before enabling anything

1. **Offline blocker:** trace the phase writers and serialized resource fields to an explicit time conversion on every build, including animation-speed changes. Trace the copied-record producer and scalar units, its type/flag meanings, and how it joins the native action/damage pipeline. A familiar-looking 0.15 constant is not enough.
2. **Live identity/thread probe:** observe 590 owner, exact controlled pointers/key, parent local-user predicate, mode, native producer thread, FRAME thread, depth and world generation. Exercise character switching, possession, companions/NPCs, save/load and title transitions. Establish borrowed lifetime and lock/reentrancy safety before binding a policy context.
3. **Live outcome probe:** without modification, record original AL and bool-out before/after, selected row/type, start/end/previous/current, fraction and range decision. Correlate ordinary guard, perfect guard, ordinary evade, perfect evade, multiple enemies, boss/unblockable attacks, projectile/area attacks, no attack and out-of-range cases with actual damage and animation. Do not identify a perfect result solely from these candidate flags.
4. **After a qualified adapter exists:** fake-chain checks must cover both build families, both timing paths, all original AL/output combinations, untouched outputs, row overwrite/first-match behavior, null/faulted observation, nonfinite scalars, foreign/unknown defenders, reentrancy, conflict, replacement and cancellation. For any permitted timing change, demonstrate unchanged native failures and no extra evaluation. The current Python and catalog tests are not those future native-detour tests.
5. **Live policy acceptance:** baseline, zero/reset and each allowed nonzero mode independently; minimum/maximum bounds; animation speed and frame-rate variation; other hook owners; reload/disable during combat; world/actor replacement. Confirm restoration and no companion/NPC changes. Until these checks and the offline blockers close, the refusal above remains the contract.
