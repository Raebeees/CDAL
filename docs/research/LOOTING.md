# Looting and gathering: five-build offline contract

**No safe single-site `game.request.collect(target)` or scope-free nearby-loot
read is established.** This is research and IDs only. IDs **660-669** identify
native interaction requests, their receivers, internal timers and two condition
sites. They do not enable a Lua helper, a pet policy or a gathering multiplier.
BSX Lua host code is unchanged.

**Checked** means instructions or data inspected in the named binary, at the
addresses below. **Inferred** means an interpretation or future design.
**Reported** means a supplied mod's documentation or the earlier hook census;
it is not independent gameplay evidence. A matching signature proves an address
only after checking its body/caller. None of this work is an in-game test.

## Inputs and evidence

Game addresses are hexadecimal **RVAs**, not absolute pointers. The supplied
images have preferred base `0x140000000`; use the actual module base at runtime.
Member offsets and ASI-relative addresses are labelled separately. All images
and mod packages were read only; no game or mod binary was executed.

| Build | Input | PE timestamp | SizeOfImage |
|---|---|---|---|
| 2976 | `2976.cddump` | `6AB28F00` | `173AB000` |
| 3392 | `1.0.0.3392.cddump` | `6AE2C6A6` | `1435A000` |
| 3424 | `1.0.0.3424.exe` | `6AE387F2` | `145B9000` |
| 3446 | `1.0.0.3446.exe` | `6AE46DD0` | `14268000` |
| 3460 | `1.0.0.3460.exe` | `6AE58024` | `13EE0000` |

**Checked:** each timestamp/size matches the build database. The 3392 executable was not available, so its memory dump was used. The mapping scripts ran outside the repository; their final proof recorded **50/50** unique ID/build resolutions to the checked sites, following protected entry jumps and RTTI descriptor data. Supplemental prologue matches are leads, not complete ABIs.

| Build | Input SHA-256 |
|---|---|
| 2976 | `c2543079f48acf02cc51cf6e165482d379592bc51927a49a06dc813ec3921a9a` |
| 3392 | `fc69f3a905f6739700aecf373ef8a6f732c59ec5befdc81b5df1d239cf21a709` |
| 3424 | `d4855c08998638f07fa8fae08bd6249261f10c8fec2215effc29cb339e7fa525` |
| 3446 | `fec07be1b725a46624d31fcd74bf3730ea809765226cea6bde01607ab2d79f66` |
| 3460 | `4e38ce1d8fe98eee7be0e26026a1d24ea6a17e80aa88e906b5f3ed553af11f63` |

## What the five mods do

Versions below identify the inspected files in the read-only `asi-mods/mods`
corpus. Their UI descriptions are not promises that these ASIs support all five
images. In particular, old patterns, internal event numbers and cached layouts
must not be carried into a new build unchanged.

| Mod / inspected file version | Mechanism and evidence boundary | Classification for a later BSX design |
|---|---|---|
| Master Looter **3402**, `17640-1.6.50` | **Checked ASI:** constructs internal pickup/catch/reward events and calls 219; scans ownership, physics, node-arm and pet-condition sites. **Reported:** nearby filtering, corpse search, gathering, ore breaking to retain mining yield, and separate loose/body pet filters. The body-filter route can remove newly acquired items; it is not merely a pre-pickup predicate. | Target selection would be a read; one ordinary collection would be a typed client request. Corpse filtering, ore break, pet filters and item deletion are separate operations. |
| Desert Tooling **3369**, `15350-0.6.0` | **Checked:** embedded catch-count pattern reaches the native constructor call below; the recorded loader is a GimmickInfo materializer. **Reported:** synthetic pickup/catch events, a spatial-update pump, pre-parse yield edits plus live cached-row reapplication, and five dispatch-table fields written from a worker. | Collection request, yield policy and dispatch policy are three distinct contracts. No single hook safely implements all three. |
| AutoLoot Reupload **3326**, `14065-7.0` | **Checked ASI strings/patterns:** dispatcher and ownership/actor helpers; only 10 of 25 extracted patterns uniquely resolve on 2976. **Reported:** repeated ground/plant/corpse collection, with a free/all ownership option, for an older game build. The signature labelled as position reaches a bool-returning scoped predicate, not a float3 getter. | Historical automation lead; neither its raw actor walk nor ownership bypass is a safe read/request contract. |
| Enhanced Pets **3735**, `17331-1.1.1` | **Checked patterns/historical hook placements:** shares 45/48/219, pet conditions and node-arm paths; also 345 and 394. **Reported current README:** loose-item filtering does not delete items already acquired; hunting/foraging and configured pack-size scaling are additional behavior. Shared binary helpers do not prove that every Master Looter feature is active here. | Pet selection/ownership policy and synthetic collection are separate. Configured pack size is not proof of live pet identity or count. |
| KukuVacuum **3649**, `17465-0.9.6` | **Checked ASI:** installer at ASI `1BA67-1BBCE` pairs sixteen native addresses with detours, including dispatcher, break request/ack/timer, parameter-copy and scene paths. Several detours only observe and forward. **Reported:** normal pack activation/cooldown, physical attraction, native catch, mode-dependent destruction/throw, optional equipment stripping, Spirit costs and particle trails. | Physical movement, destruction, catch, costs and appearance cannot be represented as one collect request or one scalar policy. |

**Checked Master Looter witness:** ASI `465B0` calls its event constructor
`47AE0`, writes pickup mode/key/selectors at payload `+3/+4/+8`, or catch key
and byte at `+3/+7`. `466B0` requests an **11-byte** reward event and writes
two keys at `+3/+7` (`467DB`, `46802`, `46806`). `488E0` dispatches the built
pickup and optional reward through the resolved 219 function at ASI `489FC`
and `48A19`. `47AE0` allocates native event storage, sets descriptor/routing
fields, and writes the three-byte internal header. This bypasses the client
interaction builder below. It is not evidence that 219 is an ordinary collect
request or that the historical reward buffer is valid on later builds.

**Checked Kuku witness:** its 219 detour (`22130`) observes event keys and
descriptor mode, then forwards. The detour at ASI `26EF0` first calls the
original native `2953C80`, then gates extra work on enablement, TLS recursion,
return address `10869BCB` and vptr `5B203F0` on 2976. That is a private context
gate, not a general scheduler. Its parameter-copy detour `15CC0` calls the
original first, compares a TLS-selected source, then passes float triples to a
native helper with destination `+88`; the enclosing `15E60` detour establishes
and restores that TLS selection around the original call. Colour/effect meaning
is **inferred** from the packaged behavior. Preserve this distinction from a
loot transaction; do not expose the copied native parameter block to Lua.

**Reported consequences needing independent checks:** Desert Tooling explicitly
excludes wells because a synthetic bucket pickup yielded water but did not
replenish the bucket. Its dispatch guide says duration, skill, worker-count and
reward changes have different start/payment timing, with conditional save
banking. These statements are useful negative leads, not five-build proof of
save behavior. No dispatch-field offset or safe table-writer ownership is
certified here. GUI/graphics hooks and every optional ASI feature are outside
the callable contracts established by this map.

## Reused IDs and new observation anchors

**Checked catalog:** reuse 1/6 for world/player identity, 45/46 for inventory,
48 for physics, 122/145/146/263 for native item construction/planning/cleanup,
219 for dispatch, 300-306/319 for actor registry/scopes, 333 for the native
clock, 335/336 for client sending, 338/339 for server character scopes,
340/341/349 for server dispatch/drain, 345/346 for discard, and 394 for the
dead-drop timer. No existing ID is renamed or reallocated.

Only **660-669** are added. Their full descriptions and signatures live in
`db/symbols/looting.json`. Values are `resolved`, with offline checks, rather
than claims of in-game verification. **No prototype metadata is supplied**:
native selector/descriptor arguments, condition inputs and complete callable
ownership contracts are not all established.

| ID / native entry | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| 660 `ClientInteractionActorComponent::RequestPreemption` | `9B5EB0` | `AB8700` | `AB8F00` | `AB8FC0` | `AB9B10` |
| 661 `ClientInteractionActorComponent::RequestDoStep` | `9B56D0` | `AB7F30` | `AB8730` | `AB87F0` | `AB9340` |
| 662 `TrocTrInteractionPreemptionStepReq::Receive` | `29E8FA0` | `2C63560` | `2C64CF0` | `2C66640` | `2C6A180` |
| 663 `TrocTrInteractionDoStepReq::Receive` | `29E9490` | `2C63AF0` | `2C65280` | `2C66BD0` | `2C6A710` |
| 664 `TrocTrProcessPickUpItemOnceTimer::Execute` | `2C34570` | `2ECB100` | `2ECC900` | `2ECE250` | `2ED1DA0` |
| 665 `TrocTrPushCharacterToInventoryOnceTimer::Execute` | `2C33CA0` | `2ECA680` | `2ECBE80` | `2ECD7D0` | `2ED1320` |
| 666 `TrocTrInteractionRewardOnceTimer::Execute` | `2C329F0` | `2EC93C0` | `2ECABC0` | `2ECC510` | `2ED0060` |
| 667 `ConditionData_IsPetLooting::Evaluate` | `226F1E0` | `243CC80` | `243DF10` | `243F0C0` | `2442840` |
| 668 `InteractionOwnership::CheckTakeOrSteal` | `25D8570` | `27FBCD0` | `27FCF80` | `27FE130` | `2801700` |
| 669 `ClientRequest::BuildInteractionPreemption` | `BB3AB0` | `CD55F0` | `CD5DF0` | `CD5EB0` | `CD72F0` |

**Client acknowledgement receivers (`6585`-`6588`, offline checked across `1.0.0.2976` through `1.0.0.4014`):** four client-side `pa::Troc` slot-2 (`+0x10`) receivers mirror the server request handlers `662` and `663` with identical `ErrorCode* Receive(pa::Troc*, ErrorCode* out_err, PacketContext* ctx)` ABI (`ctx+0x18` packet pointer, `ctx+0x10` byte length, `payload_len` at `packet+3` == `total_len - 5`):
- `6585` `TrocTrInteractionPreemptionStepSuccessAck::Receive` (`0xD6B0B0` on `3850`, `0xD8B710` on `3999`, `0xD8B7E0` on `4014`): 29-byte payload (`4,4,4,4,4,4,1,4`); `packet+9` interactor key, `packet+13` target key, `packet+17` interaction key.
- `6586` `TrocTrInteractionPreemptionStepFailAck::Receive` (`0xD6B6C0` on `3850`, `0xD8BD20` on `3999`, `0xD8BDF0` on `4014`): 23-byte payload (`4 + [4,4,4,4,1,1,1]`); `packet+5` routing/owner actor key, `packet+9` target key, `packet+13` interaction key, `packet+17` server error code (`reason`).
- `6587` `TrocTrInteractionDoStepSuccessAck::Receive` (`0xD6BB80` on `3850`, `0xD8C1E0` on `3999`, `0xD8C2B0` on `4014`): 20-byte payload (`4,4,4,4,4`); `packet+9` interactor key, `packet+13` target key, `packet+17` interaction key.
- `6588` `TrocTrInteractionDoStepDoInteractionSuccessAck::Receive` (`0xD6C030` on `3850`, `0xD8C690` on `3999`, `0xD8C760` on `4014`): 16-byte payload (`4,4,4,4`); `packet+9` interactor key, `packet+13` target key, `packet+17` interaction key.

**Checked resolution:** 660/661 use primary RTTI slots `+180/+188`; 662-666
use their named Troc primary slot `+10`; 667 uses primary slot `+A8`. 668 uses
the common checked body pattern; 669 uses a unique call-site recipe from 660,
resolving the public entry rather than its protected body. Each recipe has one
match at the checked site on every supplied image.

## Native client path and identity

**Checked, all five:** 660 has component RCX, writable i32 status RDX, borrowed
target R8 and interaction-row ordinal R9W, plus further native selector inputs.
It reads the owner through component `+8`, acquires the owner's read and write
locks, checks phase/pending/time state, constructs a native action descriptor
through owner component-table `+58`, and separately obtains a controlled-actor
reference from `WorldSystem::sInstance -> +30`. It uses that reference for
packet routing. The payload owner and target keys are full dwords from `+60`.
Their equality to the controlled actor is **not established by this wrapper**.

| Checked field/call in 660 | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Phase member offset | `2A` | `2A` | `2A` | `2A` | `2A` |
| Pending member offset | `D8` | `F0` | `F0` | `F0` | `F0` |
| Time / last-target member offsets | `158 / 150` | `170 / 168` | `170 / 168` | `170 / 168` | `170 / 168` |
| Read-lock call (319) | `9B5EF6` | `AB874A` | `AB8F4A` | `AB900A` | `AB9B5A` |
| Write-acquisition call | `9B5F3D` | `AB8794` | `AB8F94` | `AB9054` | `AB9BA4` |
| Controlled-reference helper | `8B44E0` | `99C1C0` | `99C9F0` | `99CAB0` | `99D600` |
| Call to controlled-reference helper | `9B6096` | `AB88F6` | `AB90F6` | `AB91B6` | `AB9D06` |
| Call to 669 | `9B6122` | `AB8986` | `AB9186` | `AB9246` | `AB9D96` |

**Checked, all five:** 661 reads the owner under 319, requires phase `<5`, a
non-`FFFF` row at `+28`, a nonzero interaction key at `+20`, and reads step
state at `+2C`. It resolves the interaction definition, acquires a controlled
reference, and builds the DoStep request. It is a continuation of native state,
not a target selector. Both wrappers have paths that write status zero without
proving a packet was sent. Locks/references are released through native cleanup.

| Checked builder path | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| 669 protected body | `A44A8D0` | `9FA5630` | `A110830` | `9E93DE0` | `9E3E4D0` |
| 669 call to 335 | `A44AAF3` | `9FA5860` | `A110A42` | `9E93FFC` | `9E3E6E8` |
| 661 call to DoStep builder | `9BC7720` | `992AE41` | `9AB4DB7` | `982150B` | `981A9B1` |
| DoStep builder body | `A44B3D0` | `9FA73B0` | `A111970` | `9EA07F0` | `9E416A0` |
| DoStep call to 335 | `A44B573` | `9FA754A` | `A111B0A` | `9EA097D` | `9E41834` |
| Existing sender 335 | `35C670` | `3A5470` | `3A5570` | `3A55B0` | `3A5A30` |

**Checked, all five:** 669 serializes six u32-width fields and one byte,
**25 payload bytes**. R8/R9 and four stack pointers supply these fields;
EDX is homed but is not a serialized payload field. The DoStep builder
serializes four u32-width fields, **16 payload bytes**. Actor virtual `+168`
provides the route byte; `FF` refuses sending. Framework 336 and its `+112`
gate precede sender 335 with session **4**, outer flag **0**, selector **10**.
Keep the native serializer, header, route and synchronous packet-copy lifetime.
Do not turn the observed widths into a guessed public function signature.

**Checked, all five:** 662/663 receive descriptor RCX, writable status RDX and
native execution context R8, returning the status pointer. Context `+18` is
the packet and `+10` its length. They check parsing/consumption before native
processing. 662 uses server-character scope 339; 663 reaches the step handler.
These are server execution points, not calls to make from Lua FRAME.

| Checked receiver continuation | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| 662 call to 339 | `29E91EC` | `2C637F0` | `2C64F80` | `2C668D0` | `2C6A410` |
| Server preemption handler | `2B36860` | `2DC34C0` | `2DC4AF0` | `2DC6440` | `2DC9F90` |
| Server step handler | `2C44080` | `2EDBE40` | `2EDD610` | `2EDEF60` | `2EE2AB0` |
| Preemption-success acknowledgement | `BB4130` | `CD5C70` | `CD6470` | `CD6530` | `CD7970` |
| Preemption-failure acknowledgement | `BB4680` | `CD6280` | `CD6A80` | `CD6B40` | `CD7F80` |
| Step-success acknowledgement | `BB4AC0` | `CD6740` | `CD6F40` | `CD7000` | `CD8440` |
| DoInteraction-success acknowledgement | `BB4F10` | `CD6BF0` | `CD73F0` | `CD74B0` | `CD88F0` |
| Auto-pickup failure acknowledgement | `BAF5A0` | `CD09B0` | `CD11B0` | `CD1270` | `CD26B0` |

**Checked:** acknowledgement identities above are named RTTI slot-2 receivers.
**Inferred:** which manual loot/gather action reaches each request/ack pair,
whether an ack means inventory publication, and correlation under simultaneous
pet/manual work all require traces. No complete one-request collect lifecycle
or universal completion event is claimed.

## Descriptor data and internal timers

**Checked, all five:** the static initializers install the named RTTI vtables
into these descriptors. Their data contains session at `+8`, event number at
`+C`, selector at `+16`, min/max lengths at `+18/+1A` and mode at `+1C`.
These are image defaults, not a claim that live descriptors cannot change.

| Descriptor address | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Preemption request | `6A77400` | `6EA53A0` | `6EA73A0` | `6EAA3A0` | `6EAE3A0` |
| DoStep request | `6A77490` | `6EA5430` | `6EA7430` | `6EAA430` | `6EAE430` |
| Pickup timer | `6A81060` | `6EAF510` | `6EB1510` | `6EB4510` | `6EB8510` |
| Catch timer | `6A80B50` | `6EAEF70` | `6EB0F70` | `6EB3F70` | `6EB7F70` |
| Reward timer | `6A80490` | `6EAE8B0` | `6EB08B0` | `6EB38B0` | `6EB78B0` |

| Checked descriptor values | 2976 | 3392 / 3424 / 3446 / 3460 |
|---|---|---|
| Preemption ID; session; min/max; mode | `A6F; 4; 5/7FC6; 1` | `BC0; 4; 5/7FC6; 1` |
| DoStep ID; session; min/max; mode | `AA0; 4; 5/7FC6; 1` | `C01; 4; 5/7FC6; 1` |
| Pickup ID; session; exact length; mode | `809; 7FFFFFFE; 13; 1` | `80E; 7FFFFFFE; 13; 1` |
| Catch ID; session; exact length; mode | `800; 7FFFFFFE; 8; 1` | `804; 7FFFFFFE; 8; 1` |
| Reward ID; session; exact length; mode | `7F8; 7FFFFFFE; 11; 1` | `7FC; 7FFFFFFE; 15; 1` |

Exact timer lengths in this table are decimal; the client bounds `5/7FC6`
and other numbers are hexadecimal. All five descriptors use selector `10`.
Client descriptor min/max bounds are not the
size of one specific serialized request. The builder/receiver pair is needed
to establish that request's layout.

**Checked 664, all five:** R8 is a native envelope, with acting context at
`+0` and payload at `+18`. Payload byte `+3` selects branches; u32 `+4` is
resolved through a server actor reference. Selectors `+8/+9/+A` and u16 `+B`
feed one pickup branch. Modes 3, 1/4 and 0/5 reach different native operations;
mode 6 exits early. It can report zero with no inventory change. It cleans
temporary item lists and native references. The planner/capacity continuation
is independently recorded in [stack-limit pickup witnesses](STACK_LIMITS.md#picking-up).

**Checked 665, all five:** payload key `+3` is resolved with 339. The acting
context supplies Inventory::GetHolder (45); byte `+7` feeds the native
character-to-inventory operation. Temporary `C8`-stride owned item values are
destroyed through the native item destructor, storage is freed natively, and
the reference is released through 305. Do not shallow-copy or substitute host
allocation. Catchable-creature classification is **inferred**, not a permission
to insert arbitrary living actors.

**Checked 666, all five:** payload keys `+3/+7` feed definition lookups;
the receiver follows envelope `+0 -> actor+68 -> component-table+98` and
invokes reward processing. Later builds require four additional payload bytes.
Neither lookup success nor zero status proves reward delivery. Never synthesize
these envelopes or replay the old 11-byte reward payload on later builds.

| Checked native continuation | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| 664 protected body | `108366A0` | `EA282E0` | `EBD8DB0` | `E9BC7B0` | `E820330` |
| 664 server target-scope helper | `2A827B0` | `2D04C80` | `2D062B0` | `2D07C00` | `2D0B750` |
| 664 mode-3 operation | `2AA8D30` | `2D2D3A0` | `2D2E9D0` | `2D30320` | `2D33E70` |
| 664 mode-1/4 operation | `2AA85B0` | `2D2CC10` | `2D2E240` | `2D2FB90` | `2D336E0` |
| 664 mode-0/5 operation | `2AA9BB0` | `2D2E240` | `2D2F870` | `2D311C0` | `2D34D10` |
| 665 character-to-inventory operation | `2B42A80` | `2DCF430` | `2DD0A60` | `2DD23B0` | `2DD5F00` |
| 666 reward operation | `2B380E0` | `2DC4E20` | `2DC6450` | `2DC7DA0` | `2DCB8F0` |
| DoInteraction once-timer | `2C34CD0` | `2ECB860` | `2ECD060` | `2ECE9B0` | `2ED2500` |
| Existing dead-drop timer 394 | `2C31430` | `2EC7B80` | `2EC9380` | `2ECACD0` | `2ECE820` |

**Checked/inferred boundary:** these are internal native operations and cleanup
paths. Their observed call sites do not establish player authority, range,
theft permission or a safe calling thread. Preserve the dispatcher ownership
rules in [REQUEST_PIPELINE](REQUEST_PIPELINE.md), including immediate execution
and mode-1 allocation-failure fallback. 219 is not a plugin work scheduler.

## Yield, pet and auxiliary mod sites

**Checked, all five:** Desert Tooling's embedded catch pattern identifies
`mov r8d,1` before a call to existing 145. This supplies quantity **one** to
native item construction; construction alone neither allocates a unique item
identity nor commits an inventory change. **Reported mod adjustment:** Bugs/Fish
multiply this quantity by a configured 1-100 factor. Restricting such an edit
to the correct creature, owner and execution phase remains unproven.

| Checked catch-count witness | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Call to 145 after the constant-one setup | `2B42FC5` | `2DCF98C` | `2DD0FBC` | `2DD290C` | `2DD645C` |
| Existing constructor 145 | `2409970` | `25F4580` | `25F5830` | `25F69E0` | `25FA160` |

**Checked, all five:** the GimmickInfo loader has an ordinal-indexed cache at
manager `+58`. A populated slot skips construction; a miss allocates a native
row, constructs the matching RTTI type, deserializes it and publishes its pointer.
The row allocation shrinks from `0x680` bytes to `0x390` after 2976. The manager
load method can replace the cache array. **Inferred:** a load-hook-only policy
misses existing rows; a live writer needs proven cache generation and native
writer ownership. Process-lifetime cache claims in a mod README cannot replace
that contract. No raw/parsed yield member or dispatch-table offset is added as
a CDAL ID.

| Checked definition path | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| GimmickInfo materializer | `38BA40` | `3D83E0` | `3D84E0` | `3D8520` | `3D89A0` |
| GimmickInfo constructor | `180B9B0` | `1944480` | `19456E0` | `19462B0` | `1949450` |
| Definition reader | `1501E40` | `1705740` | `1706870` | `1707420` | `170A530` |
| Cache-slot publication | `38BC6A` | `3D860E` | `3D870E` | `3D874E` | `3D8BCE` |
| GimmickInfoManager table loader | `18117E0` | `194B010` | `194C270` | `194CE40` | `194FFE0` |
| Cache-array replacement | `1811989` | `194B207` | `194C467` | `194D037` | `19501D7` |

**Checked, all five:** 667 obtains actor references/read locks inside condition
evaluation. A distinct `ConditionData_HasInteraction` implementation is also
hooked by the pet mods. 668 returns AL/bool, takes an actor-owned component
with owner at `+8` and a borrowed target in R8, and has further inputs including
an entry-stack byte. Its body performs actor-kind, key/ownership and scoped
checks. **Inferred:** the Take/Steal name follows mod usage and the native
caller's conversion of true to interaction decision 2. Do not treat it as a
fully classified public predicate, force its answer, or infer local pet-owner
identity from either condition receiver.

The following are **checked address/structural correspondences**, supplementing
the core contracts. Quoted labels come from mod use and are **inferred**; unnamed
rows intentionally have no public callable name or ABI. Kuku's short detours
for break request/ack/timer and several scene paths capture inputs before
forwarding; a recorded hook alone does not mean that site changes eligibility.

| Supplemental site | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Existing 219 | `27745F0` | `29A2960` | `29A3BF0` | `29A4DC0` | `29A8370` |
| Native event allocator used by mods | `1439060` | `16161E0` | `1617310` | `1617EC0` | `161AFD0` |
| HasInteraction condition | `2256820` | `2422690` | `2423920` | `2424AD0` | `2428250` |
| "Node-arm" helper | `2113760` | `22D11A0` | `22D2420` | `22D35D0` | `22D6A50` |
| ClientGimmickActorComponent slot `7D0` | `909620` | `9C42D0` | `9C4B00` | `9C4BC0` | `9C5710` |
| "Area sweep" pump | `387BDA0` | `3B4CF60` | `3B4E570` | `3B4FE70` | `3B539A0` |
| Shared mod helper, meaning unclassified | `E4283B0` | `CE55C60` | `CF345F0` | `CD4A620` | `CC8BFE0` |
| Kuku extra-work context | `2953C80` | `2BBB5F0` | `2BBCD80` | `2BBE6D0` | `2BC1FA0` |
| BreakSceneObject request | `29BFFF0` | `2C33BE0` | `2C35370` | `2C36CC0` | `2C3A600` |
| BreakSceneObject acknowledgement | `B897E0` | `C9BF90` | `C9C790` | `C9C850` | `C9DB80` |
| DropItemOnGimmickBreak timer | `2C36260` | `2ECCEF0` | `2ECE6F0` | `2ED0040` | `2ED3B90` |
| Kuku parameter-copy entry | `4B1D00` | `55D200` | `55DA90` | `55DB00` | `55E4C0` |
| Parameter-copy caller | `4B4590` | `55FB70` | `560400` | `560470` | `560E30` |
| Kuku observed scene path | `543860` | `5F9080` | `5F9910` | `5F9980` | `5FA360` |
| Kuku observed builder | `B7B190` | `C8C130` | `C8C930` | `C8C9F0` | `C8DD20` |
| Builder caller | `74B8C0` | `825110` | `825940` | `825970` | `826310` |
| Kuku scene helper | `374ABF0` | `3A18680` | `3A19C90` | `3A1B590` | `3A1F0C0` |
| Kuku scene result observer | `373A490` | `3A07F00` | `3A09510` | `3A0AE10` | `3A0E940` |
| Kuku auxiliary path | `9381D30` | `92964B0` | `93D9C60` | `91F4250` | `9130BB0` |
| Kuku equipment-related lead | `2AE1650` | `2D69120` | `2D6A750` | `2D6C0A0` | `2D6FBF0` |
| Kuku effect-related lead | `45A3820` | `4899D50` | `489B710` | `489D010` | `48A0B40` |

**Coverage limit:** Kuku's update hook at 2976 `8B6060`, called at `AD277F`,
was inspected, but its tested body/call patterns do not resolve on the four
later builds. It is not assigned an ID or silently replaced with a nearby
function. The auxiliary matches above do not establish all downstream physics,
effect, stripping, dispatch-table or definition-member semantics. They must
not be presented as a complete five-build port of any supplied mod.

## Nearby targets, threads and a later implementation

**Checked boundary, all five:** the existing actor registry/read-scope paths
300-304/319 still require native synchronization. 304/319 include blocking
acquisition and unbounded contention retries; guarded SEH reads establish
readability, not actor lifetime or lock ownership. The player-position helper
does not authorize a walk of arbitrary actors. See
the scope-read contract (`bsx/lua/READS_CONTRACT.md`).
No scope-free authoritative nearby-loot array was established here.

**Inferred future read design:** a bounded observation at an already locked
native registry traversal could copy keys with an epoch. Even that needs proof
that the particular lock covers target classification/position fields; it must
not retain actor pointers or call Lua under the lock. Reacquisition and bounded
cleanup would still be needed before a request. The current implementation
decision is to keep nearby loot queries unavailable, with no raw-walk fallback.

**Thread result:** no calling OS thread, FRAME equivalence or safe lock phase
is proven for collection on any of the five builds. Native client methods,
server timers, loader callbacks, pet conditions and the mods' worker/pump paths
are different contexts. Existing equip observations on 3460 do not establish
this interaction contract. Static TLS accesses and a mod's "game-thread" label
cannot prove which live thread owns an actor or dispatcher.

The smallest proposed implementation is a **typed Changes-tier client request**
for one target, not a read or a policy. Its exact acceptance requirements are:

1. Keep it unavailable until a traced ordinary loose-item/gather interaction
   identifies one supported native action, its selector inputs and completion
   correlation. Exclude corpse search, wells, mounted/live-attached nodes,
   insects/fish, ore destruction, pets, Kuku motion and dispatch from that first
   allowlist unless each is separately proven to use that same action.
2. Accept only a copied target key with world/controlled-player generation,
   never a pointer, row address, packet number, user-supplied selector or fabricated
   native descriptor. Require exact-build and declared-ID availability, Changes
   folder/hash approval, the verified client execution phase and fresh controlled
   actor/component ownership. Refuse the console and unavailable target reads.
3. Revalidate the one target immediately before use: generation, full key,
   type, native eligibility, native range/visibility requirements, theft,
   capacity, action/tool availability and idle interaction state. Unknown means
   refusal. Reuse the game's own action selection and construction. Do not
   infer metre scale from the mods' distance settings.
4. Let the native interaction lifecycle perform preemption and subsequent steps.
   660/669 are research anchors for the first send; 661 cannot be called to force
   completion. Do not write phase/pending/timestamp fields, shorten cooldowns,
   enqueue timers through 219, call a server receiver, mint item values, alter
   rewards or patch ownership results. No safe single adjustment site is
   authorized by this map.
5. At a later proven adapter, use the equipment request's lazy typed sender-335
   observation pattern with one invocation token, correct route and expected
   builder. Preserve all native arguments/results. Return queue acceptance
   separately from preemption/step acknowledgement and inventory confirmation.
   Only one target may be in flight per owner; never retry an uncertain send.
6. Native scopes, serializer buffers, temporary items, actor release, capacity
   checks, tool/animation progression, theft consequences and world-node cleanup
   stay native. Copy scalar outcomes only after the native owner has released
   its scopes. A timeout cancels host tracking; it cannot undo a queued action.

**Typed-policy decision:** no collect policy is added. A future pet rejection
filter or catch-yield policy would need a separately proven single native site,
complete register/stack preservation, fresh controlled owner/pet equality and
native eligibility. The existing [policy framework](../../bsx/lua/POLICIES.md)
requires a compiled per-name registry, default-off INI gate, Changes hash
approval, FRAME-only bounded scalar publication, one owner, CDAL owner
`BSX.Lua` at priority 0, and reset before teardown. Native hook threads execute
no Lua. That framework does not authorize guessed condition results or shared
definition-table writes; definition multipliers additionally need generation,
other-writer and restoration proof.

## Cleanup, persistence and live acceptance

**Inferred design requirements:** clear target observations, owner tokens and
pending confirmations on save load, controlled-character replacement, world
transition, script stop/reload/error and host teardown. Cancel work before
teardown and never restore cached actor/component pointers. Already accepted
native work may still complete; observe or abandon its result, never compensate
by deleting inventory, replacing a node or sending a second request.

Collection, theft, destruction and reward receipt can affect persistent game
state. This map does not prove their save ordering or reversibility. Mod INI
settings persisting across launches are separate from save data. For any later
definition policy, resetting the definition does not remove items already
awarded; neither deleting rewards nor silently splitting items is an acceptable
reset. The reported well failure is a required lifecycle test case.

Live work is **not performed or authorized by this mapping change**. Before a
later implementation enables anything, obtain these distinct checks on each
supported build:

- Trace ordinary manual pickup/gather with exact build, full keys, controlled
  owner/component equality, native thread/TLS, FRAME boundaries, lock phase,
  selectors, 660/669/335, 662/663 and matching acknowledgements. Preserve the
  original path, arguments, errors and native fault propagation.
- Distinguish no send, accepted send, failed preemption, interrupted step,
  completed interaction and actual inventory/node change. Cover bag full,
  stackable-but-full bag, ownership/theft, quest/merchant items, out of range,
  obstruction, competing interaction and target disappearance.
- Separately trace plant, loose item, corpse, ore break, insect/fish, pet,
  well and Kuku activation. Reject any family whose builder, lifecycle or
  completion differs; include a negative test that no timer is synthesized.
- Exercise save/reload, death/respawn, travel, title return, controlled-character
  changes and script reload while pending. Prove stale keys/pointers cannot be
  used, no retry duplicates a reward, and wells/nodes replenish normally.
- For any later target read, measure bounded work and lock acquisition/release
  under contention, streaming and teardown. Fake zero-call/timeout tests do not
  prove native lock safety. For pet/yield policies, also prove ownership,
  original-result forwarding, native-thread coexistence and reset behavior.

Until these requirements are met, the valid implementation result remains
**unavailable** for collect and nearby-loot queries. The checked IDs support
observation and further mapping; they are not a gameplay-ready API.
