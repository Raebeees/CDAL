# Audio and combat call research

This is an offline, incomplete call-contract investigation. It does not add a
Lua service or authorize calling these functions from FRAME. “Checked” below
means disassembled in the named image; “inferred” means a plausible
interpretation that still needs evidence. No game, ASI or sound bank was run.
The mod files were inspected as data. All addresses in this page are RVAs,
unless described as offsets inside a bank or inside an ASI.

The checked images are 1.0.0.2976, 3392, 3424, 3446, 3460, 3462 and 3479.
Each PE timestamp and image size matched its build record. The existing
signatures for IDs 156, 1051 and 1056 and the new signatures for IDs
1680–1684 were checked with CDAL's pattern and operations parser: each
applicable signature produced one match and the stored result on each image.
The two signatures for 1682 cover different instruction sequences.

| Build | Reader 1056 | LoadBank 1680 | MemoryCopy 1681 | Evaluator 156 | Distance 1682 | Capture 1683 | Condition 1051 |
|---|---|---|---|---|---|---|---|
| 2976 | `45F1550` | `45A2040` | `45A27B0` | `8738B0` | `873BC5` | `28FA3C1` | `360BE0` |
| 3392 | `48E7A70` | `4898570` | `4898CE0` | `956BB0` | `9570ED` | `2B583C1` | `3A9B00` |
| 3424 | `48E9430` | `4899F30` | `489A6A0` | `9573E0` | `95791D` | `2B59B41` | `3A9C00` |
| 3446 | `48EAD30` | `489B830` | `489BFA0` | `957410` | `95794D` | `2B5B2D1` | `3A9C40` |
| 3460 | `48EE860` | `489F360` | `489FAD0` | `957F50` | `95848D` | `2B5E891` | `3AA0C0` |
| 3462 | `48EEE40` | `489F940` | `48A00B0` | `957F50` | `95848D` | `2B5EBC1` | `3AA0C0` |
| 3479 | `48EED70` | `489F870` | `489FFE0` | `957F20` | `95845D` | `2B5EB71` | `3AA0C0` |

The PE export directory identifies 1680 as
`?LoadBank@SoundEngine@AK@@YA?AW4AKRESULT@@II@Z`, and 1681 as
`?LoadBankMemoryCopy@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIAEAI1@Z`.
These are different overloads. The signature for 1681 finds an instruction
inside that export, moves back to the entry and checks its prologue. It
distinguishes MemoryCopy from the very similar MemoryView entry. A signature
match does not establish that either call is safe at an arbitrary site.

## File-backed sound effects in the API 10 experiment

Separate offline checks on 1.0.0.3999 and 1.0.0.4014 matched the numeric
exports to IDs 1680 and 2041. Game calls pass a bank ID and zero to 1680.
The experiment requests the file-backed bank only on a refused event and
treats result 1 as an acquired reference. It submits a matching numeric
unload with a null memory view, callback and cookie, and type zero. No
script gets a bank handle or a memory-load operation. These checks do
not establish frame latency, teardown completion or audibility. See
[PF-158](../../pitfalls/README.md#pf-158-arc-beacon-had-no-launch-or-impact-sound).

## Ambient Sounds Boost

### Reader and bank loading

**Checked on seven builds:** ID 1056 is a normal Win64 entry, without an
entry jump. `RCX` is a mutable reader state, `EDX` is the unsigned byte count,
and `RAX` is the requested span or null. The complete two-argument shape is
now in its prototype metadata. The body selects a remaining count using the
state's `+0x20` index, subtracts the request and advances either pointer
`+0x50` or `+0x10`. If too few bytes remain, it allocates and records a
temporary pointer at `+0x38`, invokes a fill helper and returns the requested
span only on a complete fill. Failure frees that allocation and returns null.
The underlying stream and success-path buffer lifetime are not established;
the result is not an owned buffer that a script may retain.

The direct-call search inspected executable `E8 rel32` candidates and decoded
their containing exception-table ranges to verify instruction boundaries.
It found **25** direct calls to 1056 on each build. Their call RVAs are the
reader RVA in the first table plus these hexadecimal offsets:

```text
39D  773  A82  D72  1063  13A2  1692  1982  1C72  1F62
2252 2543 2853 2B63 2E72 5348 574A 6FB7 7B33 7FEC 836B
B88B5 B8C83 B8F93 B92A3
```

For example, the call at `1056+0x773` passes its containing object's `+8`
as the state and the dword at the input record's `+1` as the size; it saves
the returned span and checks null. Its return address is `1056+0x778` on all
seven builds. The other call sites are enumerated above, but their full
argument producers, locks and lifetime paths have not all been classified.
Indirect calls, tail jumps, exception-table gaps and actual thread identity
are not covered by the direct-call search.

**Checked on seven builds:** 1680 takes two 32-bit inputs in ECX and EDX and
returns the engine's 32-bit status in EAX. Its callers below load the first
input from a native object's `+0x0C`, pass zero in EDX and test the status
against 1. The entry checks engine state and constructs a native request.
The exact meaning of the second input and all status values, lock ownership,
reentrancy and execution thread remain unknown, so no prototype is added.

| Build | Two boundary-verified direct calls to 1680 | Calls to 156: guard / evade |
|---|---|---|
| 2976 | `386F872`, `3873330` | `A3119B`, `A31211` |
| 3392 | `3B40D62`, `3B444A0` | `B36EB3`, `B36F02` |
| 3424 | `3B42372`, `3B45AB0` | `B376B3`, `B37702` |
| 3446 | `3B43C72`, `3B473B0` | `B37773`, `B377C2` |
| 3460 | `3B477A2`, `3B4AEE0` | `B38183`, `B381D2` |
| 3462 | `3B47B62`, `3B4B2A0` | `B38183`, `B381D2` |
| 3479 | `3B47A92`, `3B4B1D0` | `B38153`, `B381A2` |

**Checked on seven builds:** 1681 takes a source pointer in RCX, byte count
in EDX and two pointers to 32-bit values in R8 and R9. Its exported name
identifies the memory-copy overload; its body passes both output pointers to
a helper, then places the source pointer and count into a native request.
The retained ASI calls it for its static bank and checks status 1 and both
result values. No direct `E8` callers to 1681 were found in the seven images;
the ASI calls the resolved address indirectly. Whether the request copies
before return, retains the source, can reenter, or runs on a particular
thread is unknown. The individual output meanings are not fully checked, so
no 1681 prototype is added. Do not infer a lifetime from its export name.

### What the retained bank and ASI actually change

The inspected Ambient Sounds Boost file is `CrimsonDesert_AmbientMixer.asi`,
SHA-256 `7430518a8f13cb95d14a6f868d42cb5201b3f8af5e84590fc0bb6485e757007b`.
It is the retained 3479-specific file; g8's earlier 3462 observation concerned
another build-specific image. The 3479 file has its own embedded bank and
checks the game fingerprint before installing its two hooks. Its INI reports
nature, footsteps, town, background music and combat percentages. Footsteps
may also affect other sounds sharing that audio channel.

**Checked in that ASI and its embedded bank:** the bank passed to 1681 has
length `0xDE96`, starts `BKHD`, and has bank ID `0x50C63A23`. Its chunks
are `BKHD`, `INIT`, `STMG`, `HIRC`, `ENVS`, and `PLAT`. The `HIRC` chunk
contains 261 length-delimited objects in this copy. These offsets are inside
this specific embedded bank, not addresses in the game executable or a
general promise about other banks:

| Setting | HIRC object ID | Bytes changed in this embedded bank |
|---|---|---|
| Nature | `68C90554` | float at `+0x9574`, initially -2 |
| Footsteps | `8316986A` | float at `+0x5DD6`, initially -4 |
| Town | `6271F742` | property byte at `+0x9528`, value at `+0x952D`, initially 0 |
| Background music | `1899AC8D` | property byte at `+0x1CE0`, value at `+0x1CE4`, initially 0 |
| Combat | `E665F71D`, `B568056F`, `4A6B443E`, `4E62FB95` | floats at `+0x6201`, `+0x7F01`, `+0x8735`, `+0x8830`, initially -2, -2, -5.5, -6 |

The ASI checks a collection of IDs, property bytes and original float bits
before changing its copy. It converts percentages to an approximate
logarithmic gain using its own approximation; zero uses a -96 value. The
nature and footstep gains are added to the listed original values, while
town and music also involve property-byte changes. Combat adds its gain to
four different original values. This does not prove that the same layout is
present in a future bank, or that all current game assets use this copy.

The 3479 reader hook calls the original once. Its 59-byte special case
requires return RVA `48EF4E8`, a size of `0x3B` and several checked object
bytes. It then copies the object into one of 256 fixed-size slots, modifies
the property and gain to account for the difference between the footstep and
nature settings, and returns that slot. Four additional object IDs use
different size and full-byte checks; on a match the ASI copies to one of 256
larger slots and changes the dword at object `+8` to `F09C5249`. Unmatched
objects and null results go through. The allocator-free rings can be reused;
the mod's code does not prove that a slot stays live until every engine
consumer finishes. Thread safety beyond the atomic slot counter, wraparound,
the lifetime of both original and replacement buffers, bank unload and reload
remain **unknown**.

For the separate 1680 hook, the inspected ASI tries 1681 on its embedded
bank when the first input is `50C63A23`. If status or the checked output values
do not match, it forwards the original 1680 call. This is not merely a reader
after-hook and it is not evidence that a mod may invoke 1681 on FRAME.

### Proposed service, not implemented

`AudioMixer::configure(nature, footsteps, town, music, combat)` would accept
five copied, bounded percentages and publish an immutable configuration.
An adapter would act only in the original 1680/1056 invocation, preserve
unmatched calls, and report separately “configuration accepted”, “bank
substitution requested” and a later observed load result. Before any such
adapter can invoke 1681 or return replacement spans, it must establish the
caller thread and locks, exact bank/record identity, allocation and consumer
lifetime, unload and reload behavior, reentrancy, ring-wrap behavior and
failure cleanup. Reload, disable and game-world teardown must cancel pending
work without freeing any span still held by the engine. No host-owned site
currently has that proven contract, so the operation stays unavailable.

## Ultra Parry and Dodge

The existing 156 prototype covers five builds, not 3462 or 3479; it was not
extended here. **Checked at the two direct callers on all seven builds:**
RCX receives an attacker combat object, RDX a borrowed defender position,
XMM2.low a float range allowance, R9B the mode (1 then 0), and the entry
stack slot `RSP+0x28` points to a caller-initialized byte. The result in AL
and that timing byte are separate observations. The caller is ID 590, whose
component owner at offset ID 593 is the defender. The full 156 behavior,
native scopes and five-build ABI evidence are in
[COMBAT_MAPPING.md](../COMBAT_MAPPING.md#perfect-guard-and-evade-window).
The new two-build entry, caller and comparison observations do not by
themselves reapprove every return path or establish the native thread.

**Checked on seven builds:** ID 1682 is the comparison of XMM1.low, the
computed planar distance squared, against XMM3.low, the native range squared.
The inspected continued ASI's callback reads XMM1 from its saved mid-hook
context and records it by invocation mode. Its primary pattern locates
`873BC5` on 2976, and neither of its two retained patterns matches the later
images. On 3392 and later the analogous site is inside a row loop, after a
shape-selected or fallback distance calculation; it can occur multiple times
or not at all. On 2976 the comparison is followed by `setbe al`; later it is
followed by a conditional branch. The new signature records both families,
not a promise that the older ASI works unchanged on the later images.

**Checked on seven builds:** the ASI's primary player-capture pattern
matches ID 1683 inside shared server-actor predicate 215. RAX at this site
was loaded from the actor's `+0x68`. **Checked in the ASI:** the callback
reads saved-context slot `+0x170`, then follows its `+0x20` and `+0x40/+8`
paths, taking a key from the resulting object at `+0x60` when available.
**Inferred:** slot `+0x170` is the saved RAX, as in the locally available
SafetyHook context layout; the exact SafetyHook version compiled into the ASI
has not been independently established. Its tracking function stores the
observed actor, key and
component; its identity comparison accepts equality with the stored pointer
or nonzero key. This capture callback does not itself establish that the
observed actor is the currently controlled player. The INI reports stale and
relock timers, but the complete selection/relock path, ownership across
character changes and behavior for NPCs remain unverified. The shared
predicate is not a player-only hook.

`CombatAssist::configure(guard_range, evade_range)` would accept copied
finite scalars, then use an invocation- and thread-scoped capture across the
original 156 chain. A future native wrapper would need to distinguish nested
calls, absent or repeated samples and the changed later-build row semantics,
and correlate the 590 defender against a freshly verified controlled actor.
It would report a requested setting separately from an observed outcome and
cancel on reload, world change, actor change or disable. The current evidence
does not establish a safe controlled-player source, thread, reentrancy or
complete result semantics, so no host service is implemented. In particular,
these findings do not relax the existing restricted just-window policy.

## Guard Cancel

The inspected `CDGuardCancel.asi` version 2 has SHA-256
`22c0ed9d6437cda3768c664f1129ccd6056c0b98269811af7b32c923ad9c1977`.
Its hook callback forwards six native arguments: RCX, XMM1, R8, R9D and the
entry stack slots `+0x28/+0x30`. After the original call it observes the
first argument's dword `+0x48` and byte `+0x6A`, the low original result,
third argument, and its own recent-input state. The stored INI reports a
350 ms default recent-attack window. These are **ASI observations**, not
proof of the target's class, field meanings or complete prototype.

The retained 12-byte call-site locator has **zero executable-section
matches on every build**. The shortened suffix produces six candidate call
targets on 2976 and eight on each later build. None has the expected
vector move in the preceding 96 raw bytes; that bounded search does not prove
control flow or exclude a different register allocation. Two 3479 examples
show why the suffix is
insufficient: `E7BDA0` is called with byte and word inputs, while `139B7F0`
receives multiple vector-register inputs. Neither establishes the ASI's
six-argument target. The suffix scan's possible target RVAs are listed below;
some lie inside split or undecoded ranges and none is approved as the hook.

| Build | Short-suffix candidate target RVAs |
|---|---|
| 2976 | `CF8400`, `3B14DE0`, `42BBFF0`, `44463D0`, `464DE00`, `488D264` |
| 3392 | `E79FE0`, `1396B70`, `42027F0`, `3DED8F0`, `45B2520`, `473C900`, `4944320`, `4B915F4` |
| 3424 | `E7A820`, `1397CA0`, `42041B0`, `3DEF1B0`, `45B3EE0`, `473E2C0`, `4945CE0`, `4B92FB4` |
| 3446 | `E7A8C0`, `1398730`, `4205AB0`, `3DF0AB0`, `45B57E0`, `473FBC0`, `49475E0`, `4B948B4` |
| 3460 | `E7BDF0`, `139B840`, `42095E0`, `3DF45E0`, `45B9310`, `47436F0`, `494B110`, `4B983E4` |
| 3462 | `E7BDF0`, `139B840`, `4209BC0`, `3DF49A0`, `45B98F0`, `4743CD0`, `494B6F0`, `4B989C4` |
| 3479 | `E7BDA0`, `139B7F0`, `4209AF0`, `3DF48D0`, `45B9820`, `4743C00`, `494B620`, `4B988F4` |

Other candidates and indirect dispatch remain unresolved;
no new Guard Cancel ID or prototype is allocated. A proposed
`GuardCancel::configure(timeout_ms)` would need the identified native target,
its original caller/argument/lock and thread contracts, a timestamped input
source and invocation-local state. Until those are checked, it must refuse
without installing a hook. It would cancel input state on focus loss, reload,
disable and actor/world replacement, and distinguish a request from an
observed successful guard.

## Combat Evolved condition dispatcher

**Checked on all seven builds:** ID 1051 is a direct function entry in RTTI
vtable slot 78 of `ClientCharacterControlActorComponent`; the searched direct
`E8` calls found none. The entry is not a jump thunk. RCX is the component;
RDX points to a pointer whose target starts with the condition code. The body
saves R8 and R9, reads entry stack argument 5 as a byte, and forwards stack
arguments 6 and 7 as full 64-bit values. After its own scope/guard path it
uses the code to select an indirect callback and forwards all seven
arguments. It returns the callback's low byte or value 2 on the checked
refusal paths. It must not be described as a bool: 2 is observable.

The image-base-adjusted pointer to 1051 occurs once in the readable
non-executable sections of each checked image, at the following slot RVA.
Searching one common encoding of `call [register+0x270]` produced the raw
candidate counts shown. On 3479 all 29 were decoded at instruction
boundaries, but their receiver types remain unproven; the search does not
cover every indirect-call encoding.

| Build | Pointer slot RVA | Raw indirect-call candidates |
|---|---|---|
| 2976 | `55B56D0` | 30 |
| 3392 | `5934AC0` | 29 |
| 3424 | `5936AA8` | 29 |
| 3446 | `5938B40` | 29 |
| 3460 | `593CB50` | 29 |
| 3462 | `593DB50` | 29 |
| 3479 | `593DB50` | 29 |

**Checked local call sequence on seven builds:** one of those candidates is
now code ID 1684. A native condition-expression evaluator makes this virtual
call for condition codes at least `0x83`. Its receiver in RCX is R13, and
R10 holds that receiver's vtable. If the receiver is the identified client
component, slot `+0x270` selects 1051; the same call can select an override
for a different receiver, so its runtime target and player identity still
need a trace. For smaller codes the nearby branch uses slot `+0x268` instead.

| Build | Evaluator entry | Indirect call, ID 1684 |
|---|---|---|
| 2976 | `242D370` | `242D684` |
| 3392 | `26188B0` | `2618BC4` |
| 3424 | `2619B60` | `2619E74` |
| 3446 | `261AD10` | `261B024` |
| 3460 | `261E2E0` | `261E5F4` |
| 3462 | `261E5F0` | `261E904` |
| 3479 | `261E5A0` | `261E8B4` |

Immediately before that call, the caller puts its selected record pointer
R15 into a stack slot and passes the address of that slot in RDX; R8 comes
from `[RSI+0x10]`, R9 receives the prior R8, and the three outgoing stack
slots contain a byte, R12 and `RBP+0x0C`. It stores the returned AL in the
result record at `RBP+4`, alongside the condition code and current index.
The stack slot itself is valid only for this call; the lifetime of the record
it points to is not established. On 3479 the enclosing evaluator also has
recursive paths. The caller's enclosing thread and any scopes held by its
own caller remain unknown.

The callback's actual R8/R9 and stack-argument meanings, writes through
forwarded pointers, lifetime and thread are not known. The condition table is
not a controlled-player check. A source scan did not establish every
indirect caller or the caller's held locks. Consequently 1051 has no prototype
metadata. The retained Combat Evolved code's chain checks use actor,
descriptor and input-history state in addition to the original result; a
generic AL override would not reproduce that relationship.

`ConditionChain::configure(...)` would accept copied settings, bind only an
identified native invocation with its original arguments and scope, and
preserve its return unless a fully mapped per-call predicate applies. It
would cancel history on input focus loss, reload, actor or world change, and
report observed state separately from the requested configuration. The
callback contracts, actor identity, native scheduling and lifecycle must be
resolved before any host-owned call or result adjustment is available.
