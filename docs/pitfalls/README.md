# Pitfalls register

Every problem a report, a mod author, a game patch or our own checks turned up, with what broke, why, what fixed it, and what is still open. It is the first thing to read when something new comes in, and the place where what we learned is written down, so the same mistake isn't made twice.

It is for everyone who handles a report or a patch: the maintainer, AI agents working on CDAL, and mod authors who want to know what has gone wrong before. Each entry has a fixed shape, so the register can later be split into one page per entry for a wiki.

## When to use it

1. **A report or a finding comes in** (a bug report, an author's message, an issue, a finding from patch day, the audit, the ID check or the mod lab). Search this page for the IDs, the game build and the symptom first. If an entry matches, follow its fix or workaround, and add what is new to that entry.
2. **Nothing matches:** add a new entry at the end (the next `PF-` number) and a row in the index, with the status `investigating`. Do it in the same pull request as the fix, or in its own pull request when there is no fix yet.
3. **A game patch lands:** patch day's pull request lists this step ([MAINTAINING.md](../maintainers/MAINTAINING.md#logging-the-patch-in-the-pitfalls-register)). Read every entry that isn't `fixed` and check it against the new build. Then add an entry for anything the patch broke that was not caught by a check, and for every new kind of change the patch made (a layout, a calling convention, a renumbering), even when the fix was easy.
4. **When an entry changes state** (fixed, a workaround found, found to be not fixable yet), update its status, the index row and the **Fix or workaround** line in the same pull request.
5. **Lessons** that change how mods or CDAL must work also go into the guide for them (for example [MOD_AUTHORS.md](../guides/MOD_AUTHORS.md) or [PORTING.md](../agents/PORTING.md)). The entry links that guide.

`python/tests/test_pitfalls.py` checks the shape: every entry has every field, a known status and a matching index row, and every ID it names exists.

## Statuses

| Status | Means |
|---|---|
| `fixed` | Fixed in CDAL, and a check or a rule keeps it from coming back. |
| `workaround` | Players and authors have a way around it; the cause (often in the game or another mod) stays. |
| `investigating` | We know about it and are working out the cause or the fix. |
| `open` | Known and not being worked on yet. |
| `not fixable yet` | Can't be fixed with what CDAL has now; the entry says what would be needed. |

## Index

| Entry | Title | Kind | Status |
|---|---|---|---|
| [PF-001](#pf-001-an-address-was-right-and-the-layout-behind-it-had-moved) | An address was right, and the layout behind it had moved | layout | fixed |
| [PF-002](#pf-002-the-audit-flagged-a-wrong-value-and-it-shipped-anyway) | The audit flagged a wrong value, and it shipped anyway | process | fixed |
| [PF-003](#pf-003-table-manager-descriptions-still-give-the-pre-205-layout) | Table manager descriptions still give the pre-2.05 layout | layout | fixed |
| [PF-004](#pf-004-a-signature-followed-a-jump-the-new-build-no-longer-has) | A signature followed a jump the new build no longer has | value | fixed |
| [PF-005](#pf-005-movement-controller-fields-moved-by-0x10-on-205) | Movement controller fields moved by 0x10 on 2.05 | layout | fixed |
| [PF-006](#pf-006-table-lookups-changed-their-calling-convention) | Table lookups changed their calling convention | contract | workaround |
| [PF-007](#pf-007-a-signature-anchored-on-a-message-number-found-another-sender) | A signature anchored on a message number found another sender | value | fixed |
| [PF-008](#pf-008-a-global-resolved-into-code-and-nothing-was-reported-broken) | A global resolved into code, and nothing was reported broken | value | fixed |
| [PF-009](#pf-009-two-ids-resolved-to-the-same-address) | Two IDs resolved to the same address | value | fixed |
| [PF-010](#pf-010-a-prologue-only-signature-matched-an-unrelated-function) | A prologue-only signature matched an unrelated function | value | fixed |
| [PF-011](#pf-011-ids-that-named-the-wrong-thing) | IDs that named the wrong thing | contract | fixed |
| [PF-012](#pf-012-vtable-slots-shifted-by-one) | Vtable slots shifted by one | layout | fixed |
| [PF-013](#pf-013-bsx-held-its-checked-contracts-after-an-item-row-grew) | BSX held its checked contracts after an item row grew | layout | fixed |
| [PF-014](#pf-014-bsx-stays-off-on-205) | BSX stays off on 2.05 | contract | fixed |
| [PF-015](#pf-015-the-game-hung-at-start-after-a-windows-update) | The game hung at start after a Windows update | hook | fixed |
| [PF-016](#pf-016-two-mods-hook-the-frame-timer-without-cdal) | Two mods hook the frame timer without CDAL | other mod | workaround |
| [PF-017](#pf-017-a-hang-blamed-on-fastload-came-from-another-mod) | A hang blamed on FastLoad came from another mod | other mod | workaround |
| [PF-018](#pf-018-cdal-hooks-on-a-function-another-mod-already-detours) | CDAL hooks on a function another mod already detours | hook | workaround |
| [PF-019](#pf-019-the-sdks-studio-command-line-closed-at-once-when-double-clicked) | The SDK's Studio command line closed at once when double-clicked | tool | fixed |
| [PF-020](#pf-020-patch-day-didnt-run-or-ran-twice) | Patch day didn't run, or ran twice | process | fixed |
| [PF-021](#pf-021-turning-cdal-off-in-dmm-deletes-it) | Turning CDAL off in DMM deletes it | other mod | workaround |
| [PF-022](#pf-022-the-report-tool-counted-the-updaters-backup-as-mods) | The report tool counted the updater's backup as mods | tool | fixed |
| [PF-023](#pf-023-a-crashed-run-was-gone-after-two-restarts) | A crashed run was gone after two restarts | tool | fixed |
| [PF-024](#pf-024-the-games-own-exit-skips-dll-shutdown-so-a-normal-quit-counts-as-failed) | The game's own Exit skips DLL shutdown, so a normal quit counts as failed | tool | fixed |
| [PF-025](#pf-025-a-second-game-start-filed-the-running-session-as-ended) | A second game start filed the running session as ended | tool | fixed |
| [PF-026](#pf-026-hang-notes-on-every-start-of-a-slow-pc) | Hang notes on every start of a slow PC | tool | fixed |
| [PF-027](#pf-027-outside-hook-notes-name-win32udll) | Outside-hook notes name win32u.dll | hook | fixed |
| [PF-028](#pf-028-a-mod-crashes-the-games-crash-reporter-because-it-runs-there-too) | A mod crashes the game's crash reporter because it runs there too | other mod | workaround |
| [PF-029](#pf-029-a-mod-makes-its-own-folder-in-bin64-and-the-lab-left-it-behind) | A mod makes its own folder in bin64, and the lab left it behind | tool | fixed |
| [PF-030](#pf-030-four-205-values-were-a-neighbouring-function-and-one-repair-left-a-mods-site) | Four 2.05 values were a neighbouring function, and one repair left a mod's site | value | fixed |
| [PF-031](#pf-031-game-build-1003732-broke-29-signatures-one-landed-on-a-shared-stub-and-one-function-changed-meaning) | Game build 1.0.0.3732 broke 29 signatures, one landed on a shared stub, and one function changed meaning | value | fixed |
| [PF-032](#pf-032-three-authors-asked-to-be-left-out-of-cdal) | Three authors asked to be left out of CDAL | process | fixed |
| [PF-033](#pf-033-a-mod-hidden-on-nexus-stayed-on-the-status-page) | A mod hidden on Nexus stayed on the status page | tool | fixed |
| [PF-034](#pf-034-a-port-called-done-left-the-program-the-mod-carries-unported) | A port called done left the program the mod carries unported | tool | fixed |
| [PF-035](#pf-035-two-item-fields-were-a-neighbouring-field-for-several-builds) | Two item fields were a neighbouring field for several builds | value | fixed |
| [PF-036](#pf-036-a-bsx-hold-did-not-carry-over-to-the-next-game-build) | A BSX hold did not carry over to the next game build | process | fixed |
| [PF-037](#pf-037-a-sublevel-lookup-took-its-ordinal-by-pointer-again-on-205) | A sublevel lookup took its ordinal by pointer again on 2.05 | contract | fixed |
| [PF-038](#pf-038-the-lua-byte-check-failed-scripts-that-had-a-working-alternative) | The Lua byte check failed scripts that had a working alternative | tool | fixed |
| [PF-039](#pf-039-equip-writes-to-the-stack-slot-after-its-fifth-argument) | Equip writes to the stack slot after its fifth argument | contract | fixed |
| [PF-040](#pf-040-code-ids-that-point-inside-an-instruction) | Code IDs that point inside an instruction | value | workaround |
| [PF-041](#pf-041-descriptions-that-name-another-instruction-than-the-address) | Descriptions that name another instruction than the address | contract | fixed |
| [PF-042](#pf-042-credits-written-in-a-form-the-credit-parser-cant-read) | Credits written in a form the credit parser can't read | tool | fixed |
| [PF-043](#pf-043-a-hook-site-moved-inside-a-block-whose-instructions-were-reordered) | A hook site moved inside a block whose instructions were reordered | value | fixed |
| [PF-044](#pf-044-function-ids-that-are-one-function-under-two-names) | Function IDs that are one function under two names | value | fixed |
| [PF-045](#pf-045-blind-runs-that-land-next-to-the-stored-address) | Blind runs that land next to the stored address | process | fixed |
| [PF-046](#pf-046-hook-records-that-are-no-place-in-the-game) | Hook records that are no place in the game | other mod | fixed |
| [PF-047](#pf-047-credit-history-that-the-records-dont-say-in-a-readable-form) | Credit history that the records don't say in a readable form | process | fixed |
| [PF-048](#pf-048-a-blind-run-disagreed-with-29-stored-values) | A blind run disagreed with 29 stored values | value | fixed |
| [PF-049](#pf-049-status-page-texts-that-didnt-follow-the-data) | Status page texts that didn't follow the data | tool | fixed |
| [PF-050](#pf-050-an-id-run-used-plain-ghidra-instead-of-the-rea-mcp) | An ID run used plain Ghidra instead of the REA MCP | process | fixed |
| [PF-051](#pf-051-a-function-named-as-a-settext-callee-reads-text) | A function named as a SetText callee reads text | contract | fixed |
| [PF-052](#pf-052-lab-runs-on-the-newest-build-that-the-works-on-column-ignored) | Lab runs on the newest build that the Works on column ignored | tool | fixed |
| [PF-053](#pf-053-no-game-addresses-for-mods-that-use-the-games-code) | "No game addresses" for mods that use the game's code | tool | fixed |
| [PF-054](#pf-054-other-game-versions-patterns-made-working-mods-look-broken) | Other game versions' patterns made working mods look broken | tool | fixed |
| [PF-055](#pf-055-what-the-mods-own-logs-said-was-thrown-away) | What the mods' own logs said was thrown away | tool | fixed |
| [PF-056](#pf-056-an-old-builds-addresses-were-matched-against-the-new-builds-ids) | An old build's addresses were matched against the new build's IDs | tool | fixed |
| [PF-057](#pf-057-two-rescans-in-one-clock-tick-counted-as-one) | Two rescans in one clock tick counted as one | tool | fixed |
| [PF-058](#pf-058-addresses-from-older-lab-runs-counted-as-the-new-builds) | Addresses from older lab runs counted as the new build's | tool | fixed |
| [PF-059](#pf-059-finished-work-waited-for-hours-with-nothing-to-wake-it) | Finished work waited for hours with nothing to wake it | process | workaround |
| [PF-060](#pf-060-a-mod-was-credited-with-another-mods-places) | A mod was credited with another mod's places | tool | fixed |
| [PF-061](#pf-061-a-pattern-that-matches-several-times-read-as-missing) | A pattern that matches several times read as missing | tool | fixed |
| [PF-062](#pf-062-a-pattern-scan-that-found-nothing-outranked-a-reading-of-the-mods-code) | A pattern scan that found nothing outranked a reading of the mod's code | tool | fixed |
| [PF-063](#pf-063-a-mod-file-gone-from-the-pc-wiped-its-scan) | A mod file gone from the PC wiped its scan | tool | fixed |
| [PF-064](#pf-064-a-busy-pc-turned-a-test-script-off) | A busy PC turned a test script off | process | fixed |
| [PF-065](#pf-065-studio-said-sign-in-to-github-for-every-sign-in-problem) | Studio said "sign in to GitHub" for every sign-in problem | tool | fixed |
| [PF-066](#pf-066-the-port-scan-missed-new-patterns-and-counted-code-the-cdal-build-leaves-out) | The port scan missed new patterns and counted code the CDAL build leaves out | tool | fixed |
| [PF-067](#pf-067-two-readings-agreed-on-an-address-the-mod-doesnt-use) | Two readings agreed on an address the mod doesn't use | tool | fixed |
| [PF-068](#pf-068-co-save-load-slot-wiped-when-roottitletick-ran-after-savegameloadslot) | Co-save load slot wiped when RootTitle::Tick ran after SaveGame::LoadSlot | contract | fixed |
| [PF-069](#pf-069-after-call-thunks-clobbered-ltcg-caller-reused-volatile-registers) | After-call thunks clobbered LTCG caller-reused volatile registers | hook | fixed |
| [PF-070](#pf-070-co-save-opened-the-native-save-pair-after-partition-1-on-a-brand-new-empty-slot) | Co-save opened the native save pair after Partition 1 on a brand-new empty slot | contract | fixed |
| [PF-071](#pf-071-manual-inventory-equip-and-unequip-did-not-emit-equip-events-on-1003732) | Manual inventory equip and unequip did not emit equip events on 1.0.0.3732 | hook | investigating |
| [PF-072](#pf-072-game-build-1003840-broke-869-signatures-and-grew-vtables-under-slot-signatures) | Game build 1.0.0.3840 broke 869 signatures and grew vtables under slot signatures | layout | fixed |
| [PF-073](#pf-073-patch-day-took-hours-showed-nothing-and-lost-a-stopped-runs-files) | Patch day took hours, showed nothing, and lost a stopped run's files | tool | fixed |
| [PF-074](#pf-074-game-build-1003840-changed-the-definition-table-and-row-layout) | Game build 1.0.0.3840 changed the definition table and row layout | layout | fixed |
| [PF-075](#pf-075-offset-signatures-that-read-without-checking-the-instruction) | Offset signatures that read without checking the instruction | value | fixed |
| [PF-076](#pf-076-a-call-through-a-tail-jump-helper-was-marked-changed-meaning) | A call through a tail-jump helper was marked changed meaning | process | fixed |
| [PF-077](#pf-077-an-id-labelled-changed-meaning-while-its-signature-still-worked) | An ID labelled changed meaning while its signature still worked | process | fixed |
| [PF-078](#pf-078-sceneobject-and-stringinfomanager-offsets-shifted-on-1003840) | SceneObject and StringInfoManager offsets shifted on 1.0.0.3840 | layout | fixed |
| [PF-079](#pf-079-cdal-gen-rewrote-unchanged-generated-files-with-lf-on-crlf-windows-checkouts) | cdal gen rewrote unchanged generated files with LF on CRLF Windows checkouts | tool | fixed |
| [PF-080](#pf-080-bufferedlog-dual-handle-writes-dropped-lines-after-seh-flushes-and-bsx-lab-missed-dated-lines) | BufferedLog dual-handle writes dropped lines after SEH flushes and bsx-lab missed dated lines | tool | fixed |
| [PF-081](#pf-081-bsx-overlay-clipped-right-side-labels-on-dropdowns-and-full-width-controls) | BSX Overlay clipped right-side labels on dropdowns and full-width controls | tool | fixed |
| [PF-082](#pf-082-sceneobject-untiled-local-transforms-and-child-scene-nodes-broke-attached-vfx-gizmos) | SceneObject untiled local transforms and child scene nodes broke attached VFX gizmos | layout | fixed |
| [PF-083](#pf-083-player-toolkit-truncated-the-item-catalog-at-1500-items-and-used-a-25-ms-capped-search) | Player Toolkit truncated the item catalog at 1500 items and used a 25 ms-capped search | tool | fixed |
| [PF-084](#pf-084-game-build-1003850-dropped-held-quarantines-and-hid-a-constant-store) | Game build 1.0.0.3850 dropped held quarantines and hid a constant store | tool | fixed |
| [PF-085](#pf-085-weapon-vfx-presets-used-y-ignored-equipped-mesh-parts-and-shared-drawnsheathed-sockets) | Weapon VFX presets used +Y, ignored equipped mesh parts, and shared Drawn/Sheathed sockets | tool | fixed |
| [PF-086](#pf-086-pausing-or-disabling-mods-leaked-gameplay-overrides-and-weapon-anim-speed) | Pausing or disabling mods leaked gameplay overrides and weapon anim speed | tool | fixed |
| [PF-087](#pf-087-weatherstate-override-flag-froze-clouds-bsx-cosave-ini-mismatch-re-prompted-approval-and-watchdogfilesystem-stalls-hit-live-mods) | WeatherState override flag froze clouds, BSX CoSave INI mismatch re-prompted approval, and watchdog/filesystem stalls hit live mods | contract | fixed |
| [PF-088](#pf-088-clear-skies-under-rainsnow-weather-overrides-and-rockprop-clipping-in-resume-anywhere) | Clear skies under rain/snow weather overrides and rock/prop clipping in Resume Anywhere | contract | fixed |
| [PF-089](#pf-089-weathercompose-overwrote-atmosphereconst2-cloud-overrides-and-dps-meter-hid-hostile-soldiers) | Weather::Compose overwrote AtmosphereConst2 cloud overrides and DPS Meter hid hostile soldiers | contract | fixed |
| [PF-090](#pf-090-port-scanner-false-positives-and-empty-known-limits-blocked-clean-studio-ports) | Port scanner false positives and empty Known limits blocked clean Studio ports | tool | fixed |
| [PF-091](#pf-091-ghidra-imports-ignored-the-heap-setting-and-were-killed-by-a-small-wsl-limit) | Ghidra imports ignored the heap setting and were killed by a small WSL limit | tool | fixed |
| [PF-092](#pf-092-an-offset-string-signature-pinned-the-old-byte-so-a-stale-fallback-kept-the-old-offset) | An offset string signature pinned the old byte, so a stale fallback kept the old offset | value | fixed |
| [PF-093](#pf-093-request-ids-failed-on-utf-8-bom-descriptions-written-by-windows-powershell) | Request IDs failed on UTF-8 BOM descriptions written by Windows PowerShell | tool | fixed |
| [PF-094](#pf-094-effectparametermap-applyoverrides-had-a-0x94-byte-caller-contract-effecttype-at-0x11a-and-absolute-particlelifetime-seconds) | EffectParameterMap ApplyOverrides had a 0x94-byte caller contract, EffectType at +0x11A, and absolute ParticleLifeTime seconds | contract | fixed |
| [PF-095](#pf-095-setragdollpreset-takes-a-source-tag-in-edx-frees-ragdollpresetrequest-on-return-and-stores-transition-time-at-0x1c) | SetRagdollPreset takes a source tag in edx, frees RagdollPresetRequest on return, and stores transition time at +0x1C | contract | fixed |
| [PF-096](#pf-096-skinneddecallist-update-693-5-parameter-win64-abi-dropped-owner-actor-r8-and-5th-stack-byte) | SkinnedDecalList Update (693) 5-parameter Win64 ABI dropped owner actor (R8) and 5th stack byte | contract | fixed |
| [PF-097](#pf-097-enqueueimpulse-6146-attackbreakdesc-0x040x0c-hitbox-origin-scaling-shut-off-destruction) | EnqueueImpulse (6146) AttackBreakDesc +0x04..+0x0C hitbox origin scaling shut off destruction | contract | fixed |
| [PF-098](#pf-098-living-falls-crashed-on-id-338-single-deref-and-buildstatespecs-6208-indexed-hknpragdollstate-slots-rather-than-paragdollstate) | Living falls crashed on ID 338 single-deref, and BuildStateSpecs (6208) indexed hknpRagdollState slots rather than PARagdollState | contract | fixed |
| [PF-099](#pf-099-blood-emitter-tinting-ttcollisionfilter-offset-0x28-inverted-enableearlyfreeze-and-serveractor-logout-corpse-despawns) | Blood emitter tinting, TtCollisionFilter offset 0x28, inverted EnableEarlyFreeze, and ServerActor Logout corpse despawns | contract | fixed |
| [PF-100](#pf-100-blood-emitter-flags-and-overridevolumerendering-rejected-ground-decals-while-clientactormanager-capped-corpses-at-20) | Blood emitter flags and overrideVolumeRendering rejected ground decals while ClientActorManager capped corpses at 20 | contract | fixed |
| [PF-101](#pf-101-blood-ground-decal-sword-blacklist-5-pool-effectlimitmanager-eviction-thin-005m-y-box-and-skinneddecal-streaming-pop-in) | Blood ground-decal sword blacklist, 5-pool EffectLimitManager eviction, thin 0.05m Y-box, and SkinnedDecal streaming pop-in | contract | fixed |
| [PF-102](#pf-102-open-world-grass-blood-missed-on-layer-0x55-and-030-birth-scale-while-enablevelocitystabilizer-and-20x-per-bone-impulses-launched-dead-ragdolls) | Open-world grass blood missed on layer 0x55 and 0.30 birth scale while EnableVelocityStabilizer and 20x per-bone impulses launched dead ragdolls | contract | fixed |
| [PF-103](#pf-103-skinneddecal-emissive-glow-and-x-axis-roll-projection-on-kliff-plus-sprint-gated-bloody-footprints) | SkinnedDecal emissive glow and X-axis roll projection on Kliff plus sprint-gated bloody footprints | contract | fixed |
| [PF-104](#pf-104-overlay-250ms-widget-snap-back-save-load-tweak-wipes-batch-setter-early-aborts-and-combat-ragdoll-motor-hook-gaps) | Overlay 250ms widget snap-back, save-load tweak wipes, batch-setter early aborts, and combat ragdoll motor hook gaps | contract | fixed |
| [PF-105](#pf-105-spawnbyevent-mud-footprints-rendered-zero-particles-and-unconfirmed-targetresult-or-canactorscollide-calls-triggered-phantom-0-hp-npc-hits) | SpawnByEvent mud footprints rendered zero particles and unconfirmed TargetResult or CanActorsCollide calls triggered phantom 0-HP NPC hits | contract | fixed |
| [PF-106](#pf-106-emittervariationdata-alias-hash-zeroed-all-footprint-emitters-while-limb-whip-stacked-death-impulses-and-frame-0-depenetration-catapulted-dead-ragdolls) | EmitterVariationData alias hash zeroed all footprint emitters while Limb-Whip, stacked death impulses, and Frame-0 depenetration catapulted dead ragdolls | contract | fixed |
| [PF-107](#pf-107-suppressing-clientframeeventrotate-6266-in-combat-froze-player-turn-speed-while-test-blood-foot-decals-embossed-glossy-hollow-rims) | Suppressing ClientFrameEventRotate (6266) in combat froze player turn speed while test blood foot decals embossed glossy hollow rims | contract | fixed |
| [PF-108](#pf-108-spawned-prop-summoner-id-triggered-allycheck-rejection-on-wooden-guard-tower-while-breakrotationbash-props-lacked-multi-hit-chipping) | Spawned prop summoner ID triggered AllyCheck rejection on Wooden Guard Tower while BreakRotationBash props lacked multi-hit chipping | contract | fixed |
| [PF-109](#pf-109-inflating-id-6014-above-10-aborted-fracture-execution-before-debris-creation-while-uncapped-heavy-prop-chipping-broke-on-hit-1) | Inflating ID 6014 above 1.0 aborted fracture execution before debris creation while uncapped heavy-prop chipping broke on hit 1 | contract | fixed |
| [PF-110](#pf-110-unpaused-position-and-bloodphysics-getters-tripped-the-50-ms-watchdog-during-loading-in-havok-physics) | Unpaused position and blood/physics getters tripped the 50 ms watchdog during loading in Havok Physics | contract | fixed |
| [PF-111](#pf-111-imfontatlas-clearinputdata-cleared-mouse-cursor-customrects-and-faulted-dx12-overlay-frame) | ImFontAtlas ClearInputData cleared mouse cursor CustomRects and faulted DX12 overlay FRAME | contract | fixed |
| [PF-112](#pf-112-dx12-imgui-shutdown-destroyed-win32-main-viewport-platformuserdata-and-faulted-getwindowdpiscale-on-cjk-switch-or-resize) | DX12 ImGui shutdown destroyed Win32 main viewport PlatformUserData and faulted GetWindowDpiScale on CJK switch or resize | contract | fixed |
| [PF-113](#pf-113-unpaused-win32-systemmemorymousei18n-bindings-and-wall-clock-preemption-tripped-the-50-ms-watchdog-during-loading) | Unpaused Win32 system/memory/mouse/i18n bindings and wall-clock preemption tripped the 50 ms watchdog during loading | contract | fixed |
| [PF-114](#pf-114-calling-bsxi18nload-on-language-change-exhausted-the-16-catalog-limit-in-photo-studio-pose) | Calling bsx.i18n.load on language change exhausted the 16-catalog limit in Photo Studio Pose | contract | fixed |
| [PF-115](#pf-115-including-cdalhpp-in-non-shared-bsxlua-broke-all-native-gamephoto-settings) | Including cdal.hpp in non-shared BSX.Lua broke all native game.photo.* settings | contract | fixed |
| [PF-116](#pf-116-clearing-id-6007-scaling-tree-fall-timers-6011-and-6012-and-uncapped-addattackimpulsecount-broke-fallen-tree-trunk-wood-chopping) | Clearing ID 6007, scaling tree-fall timers 6011 and 6012, and uncapped AddAttackImpulseCount broke fallen tree trunk wood chopping | contract | fixed |
| [PF-117](#pf-117-stoplayer-left-layer-1-playing-on-pose-reset-and-paused-dt-froze-layer-5-facial-expressions) | StopLayer left Layer 1 playing on pose reset and paused dt froze Layer 5 facial expressions | contract | fixed |
| [PF-118](#pf-118-patch-day-waited-hours-on-the-ghidra-import-before-it-could-open-the-pull-request) | Patch day waited hours on the Ghidra import before it could open the pull request | tool | fixed |
| [PF-119](#pf-119-new-signatures-put-first-moved-the-guard-tests-known-lists-and-pinned-expects-sank-the-1003999-repairs) | New signatures put first moved the guard test's known lists, and pinned expects sank the 1.0.0.3999 repairs | tool | fixed |
| [PF-120](#pf-120-queuerequest-took-a-result-pointer-and-frame-event-vtables-lost-their-rtti-names-on-1003999) | QueueRequest took a result pointer and frame-event vtables lost their RTTI names on 1.0.0.3999 | contract | fixed |
| [PF-121](#pf-121-an-enrolled-mod-that-needed-its-authors-update-looked-like-it-only-waited-for-cdal) | An enrolled mod that needed its author's update looked like it only waited for CDAL | tool | fixed |
| [PF-122](#pf-122-mechanical-contract-changes-still-forced-a-separate-mod-update-even-with-cdal) | Mechanical contract changes still forced a separate mod update even with CDAL | contract | fixed |
| [PF-123](#pf-123-stamina-selector-1563-matched-equipleftmainweapon-on-1003840-and-1003850) | Stamina selector 1563 matched EquipLeftMainWeapon on 1.0.0.3840 and 1.0.0.3850 | value | fixed |
| [PF-124](#pf-124-fresh-resolve-dropped-previous-contract-adapters-before-patch-analyze-and-a-stale-cdal-resolve-rejected-newer-recipe-ops) | Fresh resolve dropped previous contract adapters before patch-analyze, and a stale cdal-resolve rejected newer recipe ops | tool | fixed |
| [PF-125](#pf-125-auto-repair-ai-burned-claude-batches-on-a-base-branch-whose-baseline-gate-tests-already-failed) | Auto-Repair AI burned Claude batches on a base branch whose baseline gate tests already failed | tool | fixed |
| [PF-126](#pf-126-characterinfomanager-vtable-65-matched-another-manager-on-1004014-and-bsxdraw-persisted-across-loading-screens) | CharacterInfoManager vtable 65 matched another manager on 1.0.0.4014 and bsx.draw persisted across loading screens | value | fixed |
| [PF-127](#pf-127-buildpushback-6256-shrank-to-6-args-and-postprocesstargethiteffects-6253-shifted-0x24-on-1003999-and-1004014) | BuildPushback 6256 shrank to 6 args and PostProcessTargetHitEffects 6253 shifted +0x24 on 1.0.0.3999 and 1.0.0.4014 | contract | fixed |
| [PF-128](#pf-128-enrolled-bsx-lua-mods-showed-requirements-met-on-unchecked-builds) | Enrolled BSX Lua mods showed Requirements met on unchecked builds | tool | fixed |
| [PF-129](#pf-129-a-condition-description-can-end-a-table) | A condition description can end a table | tool | fixed |
| [PF-130](#pf-130-coverage-totals-hid-adapters-and-a-shared-address-hold) | Coverage totals hid adapters and a shared address hold | tool | fixed |
| [PF-131](#pf-131-id-evidence-and-replacement-advice-outlived-their-builds) | ID evidence and replacement advice outlived their builds | contract | fixed |
| [PF-132](#pf-132-stored-values-still-resolve-after-their-original-signatures-stop-matching) | Stored values still resolve after their original signatures stop matching | value | investigating |
| [PF-133](#pf-133-two-inventory-flags-resolved-to-neighboring-fields) | Two inventory flags resolved to neighboring fields | layout | fixed |
| [PF-134](#pf-134-enrolled-mod-regressions-hidden-by-missing-direct-values) | Enrolled mod regressions hidden by missing direct values | tool | fixed |
| [PF-135](#pf-135-disk-resolution-made-a-new-dump-look-published) | Disk resolution made a new dump look published | tool | fixed |
| [PF-136](#pf-136-incomplete-analysis-and-generation-outside-the-candidate) | Incomplete analysis and generation outside the candidate | tool | fixed |
| [PF-137](#pf-137-an-interrupted-patch-could-leave-a-branch-without-a-pull-request) | An interrupted patch could leave a branch without a pull request | tool | fixed |
| [PF-138](#pf-138-patch-watch-waited-for-a-background-window-and-forgot-open-updates) | Patch watch waited for a background window and forgot open updates | tool | fixed |
| [PF-139](#pf-139-patch-day-repeated-unchanged-audits-and-delayed-tier-0-research) | Patch day repeated unchanged audits and delayed tier 0 research | tool | fixed |
| [PF-140](#pf-140-a-merged-database-appeared-ready-before-its-downloads-were-verified) | A merged database appeared ready before its downloads were verified | tool | fixed |
| [PF-141](#pf-141-neighboring-registrations-gave-the-wrong-class) | Neighboring registrations gave the wrong class | value | fixed |
| [PF-142](#pf-142-row-key-stores-can-omit-the-displacement) | Row key stores can omit the displacement | layout | fixed |
| [PF-143](#pf-143-the-address-survived-but-the-usage-notes-changed) | The address survived but the usage notes changed | contract | fixed |
| [PF-144](#pf-144-havok-controls-disagreed-with-runtime-settings-and-spawn-ownership) | Havok controls disagreed with runtime settings and spawn ownership | contract | fixed |
| [PF-145](#pf-145-photo-studio-presets-and-overrides-could-outlive-their-session) | Photo Studio presets and overrides could outlive their session | contract | fixed |
| [PF-146](#pf-146-lua-reload-and-pause-lost-track-of-script-work) | Lua reload and pause lost track of script work | contract | fixed |
| [PF-147](#pf-147-bsx-overlay-timed-out-before-the-first-frame) | BSX Overlay timed out before the first FRAME | contract | fixed |
| [PF-148](#pf-148-effectspawndesc-grew-by-8-bytes-on-1003999-and-1004014) | EffectSpawnDesc grew by 8 bytes on 1.0.0.3999 and 1.0.0.4014 | layout | fixed |
| [PF-149](#pf-149-photo-studio-pose-stuttered-after-returning-to-the-default-expression) | Photo Studio Pose stuttered after returning to the Default expression | contract | fixed |
| [PF-150](#pf-150-studio-check-and-port-scan-flagged-dual-build-code-and-win32-export-hooks) | Studio Check and port-scan flagged dual-build code and Win32 export hooks | tool | fixed |
| [PF-151](#pf-151-bsx-overlay-accepts-clicks-without-a-visible-cursor) | BSX Overlay accepts clicks without a visible cursor | contract | fixed |
| [PF-152](#pf-152-stale-spell-targets-and-queued-changes-mistaken-for-successful-hits) | Stale spell targets and queued changes mistaken for successful hits | contract | workaround |
| [PF-153](#pf-153-arc-beacon-shortcut-collided-with-game-controls) | Arc Beacon shortcut collided with game controls | contract | workaround |
| [PF-154](#pf-154-arc-beacon-gave-no-visible-response-without-a-target) | Arc Beacon gave no visible response without a target | contract | workaround |
| [PF-155](#pf-155-arc-beacon-reported-flight-without-a-visible-effect) | Arc Beacon reported flight without a visible effect | contract | workaround |
| [PF-156](#pf-156-arc-beacon-passed-through-enemies-and-ended-silently) | Arc Beacon passed through enemies and ended silently | contract | workaround |
| [PF-157](#pf-157-arc-beacon-looked-artificial-and-repeated-hits-left-low-hp-unchanged) | Arc Beacon looked artificial and repeated hits left low HP unchanged | contract | workaround |
| [PF-158](#pf-158-arc-beacon-had-no-launch-or-impact-sound) | Arc Beacon had no launch or impact sound | contract | workaround |
| [PF-159](#pf-159-arc-beacon-left-the-client-alive-at-zero-server-hp) | Arc Beacon left the client alive at zero server HP | contract | workaround |
| [PF-160](#pf-160-bsx-lua-and-cosave-rejected-wineproton-drive-and-host-mount-ancestors) | BSX Lua and CoSave rejected Wine/Proton drive and host mount ancestors | contract | fixed |
| [PF-161](#pf-161-first-manual-load-reached-save-completion-without-a-cosave-queue-record) | First manual load reached save completion without a CoSave queue record | contract | investigating |
| [PF-162](#pf-162-lua-reported-kliff-when-a-damiane-save-showed-two-different-player-actors) | Lua reported Kliff when a Damiane save showed two different player actors | contract | investigating |
| [PF-163](#pf-163-auto-repair-deleted-a-neighboring-symbol-when-an-opening-brace-lacked-indentation) | Auto-repair deleted a neighboring symbol when an opening brace lacked indentation | tool | fixed |
| [PF-164](#pf-164-hub-pending-notice-showed-download-status-unknown-during-patch-day) | Hub pending notice showed Download status unknown during patch day | tool | fixed |
| [PF-165](#pf-165-task-scheduler-job-object-terminated-detached-wave-2-auto-repair-ai-hook) | Task Scheduler job object terminated detached Wave 2 Auto-Repair AI hook | tool | fixed |
| [PF-166](#pf-166-enrolled-hybrid-mod-showed-working-after-patch-while-non-cdal-pinned-features-went-off) | Enrolled hybrid mod showed working after patch while non-CDAL pinned features went off | tool | fixed |
| [PF-167](#pf-167-midhook-on-a-call-site-and-earlier-chain-hooks-changed-callee-return-addresses) | MidHook on a call site and earlier chain hooks changed callee return addresses | hook | fixed |
| [PF-168](#pf-168-vtable-slots-can-agree-on-a-shifted-start) | Vtable slots can agree on a shifted start | value | fixed |
| [PF-169](#pf-169-studio-check-and-port-scan-flagged-rc-data-bins-sysdir-dxgi-loads-and-overlay-hook-wrappers) | Studio Check and port-scan flagged .rc data bins, sysdir DXGI loads, and overlay hook wrappers | tool | fixed |
| [PF-170](#pf-170-native-bsx-plugins-lacked-bsx-check-gating-in-enrolled-mod-status) | Native BSX plugins lacked BSX check gating in enrolled mod status | tool | fixed |
| [PF-171](#pf-171-bsx-lua-script-enrollments-omitted-runtime-ids-outside-manifest-uses) | BSX Lua script enrollments omitted runtime IDs outside manifest uses | tool | fixed |
| [PF-172](#pf-172-enrolled-asi-mods-hid-hardcoded-build-checks-and-rigid-witnesses-behind-passing-cdal-ids) | Enrolled ASI mods hid hardcoded build checks and rigid witnesses behind passing CDAL IDs | other mod | open |
| [PF-173](#pf-173-enrolled-site-pack-mods-showed-requirements-met-when-their-pack-failed-completely) | Enrolled site-pack mods showed Requirements met when their pack failed completely | other mod | open |
| [PF-174](#pf-174-published-nexus-archive-lagged-repository-fixes-on-an-enrolled-bsx-lua-script) | Published Nexus archive lagged repository fixes on an enrolled BSX Lua script | process | fixed |
| [PF-175](#pf-175-patch-day-did-not-cross-check-enrolled-mods-against-open-pitfalls) | Patch day did not cross-check enrolled mods against open pitfalls | process | fixed |
| [PF-176](#pf-176-patch-day-v2-wave-1-pr-bodies-omitted-the-steam-build-id-while-apisteamcmdnet-lag-caused-out-of-order-discord-patch-posts) | Patch Day v2 Wave 1 PR bodies omitted the Steam build ID while api.steamcmd.net lag caused out-of-order Discord patch posts | process | fixed |
| [PF-177](#pf-177-wave-2-auto-merge-stalled-on-generated-file-conflicts-and-markdown-link-hygiene-false-positives) | Wave 2 auto-merge stalled on generated-file conflicts and Markdown-link hygiene false positives | tool | fixed |
| [PF-178](#pf-178-the-4090-patch-reports-omitted-the-enrolled-mod-pitfall-review) | The 4090 patch reports omitted the enrolled mod pitfall review | process | open |
| [PF-179](#pf-179-a-bsx-program-update-replaced-the-experimental-lua-host-while-retaining-api-10-scripts) | A BSX program update replaced the experimental Lua host while retaining API 10 scripts | tool | open |
| [PF-180](#pf-180-private-companion-controls-and-focus-recovery-need-checks-beyond-bsx-sign-off) | Private companion controls and focus recovery need checks beyond BSX sign-off | contract | investigating |
| [PF-181](#pf-181-ai-chart-row-numbers-changed-while-the-event-keys-stayed-the-same) | AI chart row numbers changed while the event keys stayed the same | contract | investigating |
| [PF-182](#pf-182-an-incremental-msvc-build-reused-an-old-lua-host-after-include-changes) | An incremental MSVC build reused an old Lua host after include changes | tool | workaround |

Kinds: **layout** (struct offsets, row sizes, slots), **value** (an ID got the wrong address), **contract** (registers, arguments or meaning), **hook** (the hook manager), **tool** (CDAL's own tools), **process** (how we work), **other mod** (a clash with, or a bug in, another mod or loader).

## Entries

### PF-001: An address was right, and the layout behind it had moved

- **Status:** fixed
- **Kind:** layout
- **Reported:** 2026-11-16, by a mod author porting a flight mod, after their character lookup on 2.05 stopped recognising characters.
- **Builds:** 1.0.0.3663 (2.05). Earlier builds keep the old layout.
- **IDs:** 52, 53, 96
- **What broke:** `CharacterInfoManager::sInstance` (52) resolved to the right global on 2.05, but its description still said the row count is at +0x08 and the row directory at +0x28. On 2.05 the count is the u32 at +0x28, the rows are 0x18-byte entries at +0x20 with the row pointer at entry +0x08, and the key-to-row hash map moved from +0x6C/+0x68 to +0x54/+0x50. A mod that read the fields as described read the wrong data.
- **Root cause:** Every check on patch day proves *where* an ID is (its signature matches once, the audit finds it in the right kind of place, the matcher agrees). None of them read the description, so struct offsets written only in prose were never compared between builds. The sibling `ItemInfoManager` (92, 95) got the same change and its 2.05 note, but only because its signature broke and was repaired by hand; ID 52's signatures kept matching, so nobody looked at it. Nothing carried "this family of tables changed" over to the other tables (see [PF-003](#pf-003-table-manager-descriptions-still-give-the-pre-205-layout)).
- **Fix or workaround:** 52's description now gives the layout per build, with lifetime and threading notes; 53 describes its 2.05 body (2026-11-16). For mods: call `CharacterInfo::GetByRow` (53) instead of reading the table, or pick the offsets by build and switch the feature off on a build you don't know ([MOD_AUTHORS.md](../guides/MOD_AUTHORS.md#hooking), [PORTING.md](../agents/PORTING.md) recipe 5).
- **Check that catches it now:** the audit's layout check ([The value audit](../maintainers/MAINTAINING.md#the-value-audit), "Layout to re-read"): for every ID whose description gives struct offsets, it compares the offsets the code using the ID reads on both builds. It flags 52 on 2.05 against 2.04.08 (+0x08 is no longer read after loading the global, and the most-read fields moved from +0x6C, +0x68, +0x78 to +0x54, +0x50, +0x60), and flags nothing on 2.04.08 against 1.0.0.3527. It holds back `-AutoMerge` until the description names the new build.
- **Lessons:** A resolved address is not a checked layout. When one table, class or system turns out to have changed, check every ID of the same family on that build, not just the one that broke. Put layouts mods depend on into `offset` IDs where possible: those are compared on every patch ([PF-005](#pf-005-movement-controller-fields-moved-by-0x10-on-205)).

### PF-002: The audit flagged a wrong value, and it shipped anyway

- **Status:** fixed
- **Kind:** process
- **Reported:** 2026-11-16, found while checking PF-001.
- **Builds:** 1.0.0.3663 (2.05), 1.0.0.3732
- **IDs:** 3050, 6, 11, 65, 81, 87, 88, 89, 93, 104, 105, 108, 114, 203, 249, 307, 308, 414, 630, 683, 714, 766, 771, 807, 808, 1522, 1898, 1904, 2034
- **What broke:** `CharacterInfo::GetByKey` (3050) got a 2.05 value in the middle of an unrelated constructor ([PF-004](#pf-004-a-signature-followed-a-jump-the-new-build-no-longer-has)). The value audit flagged it on patch day ("the instruction here changed"), but 2.05's data was merged by hand after the repairs, and the flag was never followed up.
- **Root cause:** 2.05 changed so much that the audit flagged 68 values. Most of them were repaired on the branch, so the list read as "already handled", and nothing recorded which flags had been checked. Re-run on 2026-11-16, 29 of the 68 still had no sign that anyone had looked at them on 2.05: 3050, ten table-manager vtables that lost a slot (0xF to 0xE), actor and UI vtables that grew, and changed offsets and packet numbers (630, 249, 766, 771, 105).
- **Fix or workaround:** 3050 is "none: changed meaning" on 2.05 (2026-11-16). The audit now marks each flagged ID as re-checked or not, and lists the ones nobody re-checked first. An ID counts as re-checked when its description, or the source of one of its signatures, names the new build, so signing one off means writing down what was found; "not re-checked on <build>" doesn't count. The other 28 were re-checked offline against 1.0.0.3576 on 2026-11-16, and each description now says what 2.05 changed. 27 are right: the ten table-manager vtables lost their shared slot 9 (+0x48), so slots 10 to 14 moved down by one; the four actor vtables gained a slot at index 118 (+0x3B0), so later slots are one further on (334's slot moved from index 141 to 142); the UI and control-component vtables gained a slot at the end; 807, 808 and 414 only changed the run of code pointers around them; 11 indexes with RDX again; 105, 766 and 771 are new numbers read from the same instructions; 249 and 630 are fields that moved (+0x288 and +0x2D0). One is doubtful: on 2.05 the table that 1898's signature finds no longer holds `FirearmAnimation::Update` (1897) at +0xB8, and the only pointer to 1897 sits in another run of code pointers. On 2026-11-20 the table was found: a constructor installs another table at object offset zero (`lea rax,[table]; mov [rcx],rax` at 0x3186534 on 1.0.0.3663 and 0x318AA64 on 1.0.0.3732), and 1897 is its +0x18 entry. 1898 is now "none: changed meaning" on 1.0.0.3663 and 1.0.0.3732, and its signatures for 3392 to 3576 were removed so they can't find the old table again; a mod that replaces the slot needs a new ID.
- **Check that catches it now:** the **Re-checked** column of the audit's first table, and `not_rechecked` in its JSON ([When the audit flags a value](../maintainers/MAINTAINING.md#the-value-audit)).
- **Lessons:** A flag that nobody signs off is the same as no flag. Sign off every flagged ID on the branch, in its description, before merging by hand. A vtable whose slot count changed needs its slots compared one by one, because a slot an ID names may have moved. Two independent offline runs on 2026-11-18 agreed with this: the table 1898 finds is still the one the same initializer installs, its +0xB8 slot holds another function on 2.05, and the only pointer to 1897 is outside that table, which doesn't say which object owns it.

### PF-003: Table manager descriptions still give the pre-2.05 layout

- **Status:** fixed
- **Kind:** layout
- **Reported:** 2026-11-16, by the audit's first layout check on 2.05.
- **Builds:** 1.0.0.3663 (2.05), 1.0.0.3840, 1.0.0.3850
- **IDs:** 107, 111, 291, 682, 1225, 1226, 1572, 1720, 1894, 3161, 642, 1954, 1955, 106, 226, 334, 625, 735, 801, 1044, 1053, 1081, 1099, 1150, 1155, 3165
- **What broke:** The same change as PF-001, on the other info tables. Their descriptions said the count is at +0x08 and the row cache at +0x58; on 2.05 the code that loads these globals reads neither, and the hash-map fields moved the way 52's did (for example `StatusInfo::sTable` 291, `SkillInfo::sTable` 1572, `InteractionInfoManager::sInstance` 1720). The table loaders 642, 1954 and 1955 changed too, and 2.06 (`1.0.0.3840`/`1.0.0.3850`) shifted the definition-table entries to `+0x18` (count `+0x20`, stride `0x30`, row pointer `entry+0x20`, hash fields `+0x48/+0x4C/+0x58/+0x60`, [PF-074](#pf-074-game-build-1003840-changed-the-definition-table-and-row-layout)).
- **Root cause:** Layouts in prose were not compared between builds when 2.05 and 2.06 changed table-manager and row structures.
- **Fix or workaround:** Initial 2.05 offline checks updated pre-2.05 prose on 2026-11-16, and a full Ghidra/disassembly pass over `1.0.0.3850` on 2026-12-04 verified and closed every remaining open item across all 26 IDs (no `"not re-checked"` notices remain): all ten table managers follow the `2.06` layout (`+0x20` count, `+0x18` `0x30`-byte entries, `+0x20` row ptr) and have current row/lookup contracts recorded (`107` row `+0x0A`/`+0x0E`/`+0x60/+0x68` via `ReserveSlotInfo::ReadBinary`; `111` `0x18`-byte row name at `[[row+0x10]]`; `682` node stride `0xC0`; `1572` and `1894` lookups take `u16` by value in `EDX`; `1720` `0xD0`-byte row localized string at `+0x30`; `1894` row u16 list at `+0x60/+0x68`; `3161` stale pre-2.05 note removed); `642`/`1954` read `[rcx+0x10]` into the `0x30`-byte entry reallocator; `1955` is marked `changed meaning` on `2.06` (slot 10 `ret` stub, slot 11 protector jump); and all 13 functions reflect `1.0.0.3850` (`226` radius `+0x30`, `735` logout reason `0x59`, `106`/`1044`/`1053`/`1081`/`1099`/`1150` lookups passing `u16` by value in `EDX`, `1155` `+0x58/+0x60` unchanged, `3165` hash map `+0x28/+0x2C`).
- **Check that catches it now:** the layout check in `audit` flags any description whose named struct offsets vanish from the code on a new build; every `PF-003` description now records `1.0.0.3850`.
- **Lessons:** Check `LoadRow` / `ReadBinary` deserializers alongside lookups so moved row fields (like `107`, `111`, `1720`, `1894`) do not stay unmarked behind a checked manager pointer.

### PF-004: A signature followed a jump the new build no longer has

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-11-16, found while checking PF-001.
- **Builds:** 1.0.0.3663 (2.05)
- **IDs:** 3050, 53
- **What broke:** 3050's second signature found ID 53's small adapter and followed its `jmp` to the worker. On 2.05 the adapter and the worker are one function, so the jump it followed was another one, and 3050 resolved to `0x1F4C27C`, inside a constructor.
- **Root cause:** The recipe followed a jump without checking that the bytes before it were still the adapter.
- **Fix or workaround:** The signature now has `expect 0F B7 11 E9` before the jump, so it gives no value instead of a wrong one, and 3050 is "none: changed meaning" on 2.05 (2026-11-16).
- **Check that catches it now:** the value audit flags the instruction change ("the instruction here changed"); see PF-002 for why that wasn't enough on its own.
- **Lessons:** A recipe that follows a `call`, `jmp`, `rip` or `ptr` out of the matched bytes needs an `expect` on the bytes it relies on ([Adding a symbol](../maintainers/MAINTAINING.md#adding-a-symbol), the ops table).

### PF-005: Movement controller fields moved by 0x10 on 2.05

- **Status:** fixed
- **Kind:** layout
- **Reported:** 2026-11-13, by patch day on 2.05.
- **Builds:** 1.0.0.3663 (2.05)
- **IDs:** 630, 634, 1249, 2123, 2189
- **What broke:** The movement controller's fields moved by 0x10: the physics body from +0x2C0 to +0x2D0, the dispatch mode byte from +0x2EE to +0x2FE. Mods that hardcode those offsets read the wrong field on 2.05.
- **Root cause:** A game change. CDAL caught it, because 630 and 634 are `offset` IDs (the audit compares their values) and the code sites' signatures held the old displacement as fixed bytes, so they broke instead of matching.
- **Fix or workaround:** New values and signatures on 2.05, with a note naming 1.0.0.3663 in each description. Mods read the offsets from IDs 630 and 634 instead of hardcoding them.
- **Check that catches it now:** the value audit (`value: 0x2C0 -> 0x2D0`) and the signatures themselves.
- **Lessons:** This is what PF-001 should have looked like: a layout kept in an `offset` ID, or in a signature's fixed bytes, is checked on every patch.

### PF-006: Table lookups changed their calling convention

- **Status:** workaround
- **Kind:** contract
- **Reported:** 2026-10-29 (the DLC update) and 2026-11-14 (an author's character editor on 2.05).
- **Builds:** 1.0.0.3392 (DLC) and later; 1.0.0.3663 (2.05)
- **IDs:** 95, 109, 112, 115, 751, 2035, 3027, 106, 1044, 1099, 1150
- **What broke:** The game's `<Table>::GetByRow` lookups changed shape twice. On the DLC build the worker takes the row by value in EDX behind a small adapter that loads it from a `const u16*` in RCX (115 was retired for 751). On 2.05 the adapter and the worker are one function again, taking the `const u16*` in RCX, so the by-value workers some mods hook are gone: 2035 and 3027 are "none: changed meaning" there, and 13 `GetByRowValue` IDs have values on 1.0.0.3576 only. Their callers changed with them: on 2.05, 106, 1044, 1099 and 1150 pass a pointer to the row u16 (`add rcx,<field>` before the call) instead of the value in EDX.
- **Root cause:** A game change in every info table.
- **Fix or workaround:** Separate IDs for each shape (IDs 3363-3414 hold `GetByRow` and `GetByRowValue` for 13 tables). A mod that hooks a lookup must check which shape the running build has (`require()` the right ID) and switch the feature off on the other.
- **Check that catches it now:** signatures of the old shape stop matching; changed meanings are recorded in the build's `unavailable` map ([When a signature fails](../maintainers/MAINTAINING.md#when-a-signature-fails)).
- **Lessons:** When one table's lookup changes, all of them did. Never move an ID to code with a different calling shape; give the new shape a new ID.

### PF-007: A signature anchored on a message number found another sender

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-10-29, while repairing the DLC update.
- **Builds:** 1.0.0.3392 (DLC)
- **IDs:** 104, 105
- **What broke:** `ClientEquipment::SwapMessage_Send` and `_Id` resolved on the DLC build, to a different sender. The game had renumbered its messages (0xB14 to 0x84D), and the old signature, which held the message number, matched another function that used the old number for something else.
- **Root cause:** The signature was anchored on a constant the game is free to renumber.
- **Fix or workaround:** New signatures anchored on the caller.
- **Check that catches it now:** the value audit flags a changed `offset`-kind value (`105`: `value: 0x84D -> 0xC1A` on 2.05) and a changed instruction at a code site.
- **Lessons:** Anchor signatures on code shape and callers, not on message numbers, packet kinds or other constants.

### PF-008: A global resolved into code, and nothing was reported broken

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-10-30, after the DLC hotfix.
- **Builds:** 1.0.0.3424
- **IDs:** 96
- **What broke:** `CharacterInfoManager::sEmptyRow` (96) resolved into code on 1.0.0.3424, patch day said 0 IDs broken, and `-AutoMerge` would have published it.
- **Root cause:** Patch day only checked that each signature matched once.
- **Fix or workaround:** The value audit, which compares every value with the previous build's, and `resolve` refusing a data ID inside a function.
- **Check that catches it now:** the value audit's first table, and `resolve`'s refusal ([The value audit](../maintainers/MAINTAINING.md#the-value-audit)).
- **Lessons:** A signature that matches once can still find the wrong place; compare with the previous build.

### PF-009: Two IDs resolved to the same address

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-11-13, on patch day for 2.05.
- **Builds:** 1.0.0.3663 (2.05)
- **IDs:** 97, 98
- **What broke:** `EquipGroupInfoManager::sInstance` (97) and `sEmptyRow` (98) both resolved to one address, although they were different globals on 1.0.0.3576.
- **Root cause:** One signature found its neighbour's global.
- **Fix or workaround:** 97's signature was fixed. `resolve` prints a `WARN` and `validate` refuses a build where two address IDs that differed before share a value.
- **Check that catches it now:** **Same address** in the resolve report, and `validate` ([The value audit](../maintainers/MAINTAINING.md#the-value-audit)).
- **Lessons:** Globals next to each other are easy to swap; check the neighbours when one moves.

### PF-010: A prologue-only signature matched an unrelated function

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-11-14, by the audit's second opinion on 2.05.
- **Builds:** 1.0.0.3663 (2.05)
- **IDs:** 3020
- **What broke:** `Unclassified::CallsReleaseFromBountyTeleportation` (3020) matched an unrelated function 25 MB away. In an offline scan two genuine matches also looked unique when a patch created an earlier match.
- **Root cause:** Its signature was only a function prologue, which many functions share. The live scan stopped at its hit limit before discarding patch-only hits.
- **Fix or workaround:** A new signature, and the second opinion (matching the two builds' functions without the signatures) in every audit. Refill a truncated scan using uncovered matches, merge restored matches in order and discard old version 1 scan caches.
- **Check that catches it now:** the audit's **Second opinion** table; a high-confidence disagreement holds back `-AutoMerge`. `test_overlay_hit_limits` covers direct, prefetched and indexed scans.
- **Lessons:** A signature needs bytes that belong to that function, not just its prologue.

### PF-011: IDs that named the wrong thing

- **Status:** fixed
- **Kind:** contract
- **Reported:** found while re-checking contracts by disassembly on 1.0.0.2976, 3392 and 3424.
- **Builds:** 1.0.0.2976 (2.03.02) and later
- **IDs:** 135, 164, 178, 179
- **What broke:** `TodEngine::sInstance` (135) was an inline lock object, not the engine, and `Appearance::BatchEquip` (164) was a straight-path helper, not the batch equip.
- **Root cause:** The IDs were named from how published mod sources used the addresses, and the code there wasn't checked.
- **Fix or workaround:** Both are retired; use `Engine::sInstance` (178) and `Appearance::ApplyEquipmentBatch` (179) ([Retired and replaced IDs](../guides/MOD_AUTHORS.md#retired-and-replaced-ids)).
- **Check that catches it now:** the in-game ID check (`tools/id-check.ps1`) reads each global's class from RTTI and reports a `sInstance` that holds another class ([Checking every ID in game](../maintainers/MAINTAINING.md#checking-every-id-in-game)).
- **Lessons:** Read the code before naming an ID; never rename or reuse a released ID, retire it and add a new one.

### PF-012: Vtable slots shifted by one

- **Status:** fixed
- **Kind:** layout
- **Reported:** 2026-10-29, while repairing the DLC update.
- **Builds:** 1.0.0.3392 (DLC); again on 1.0.0.3663 (2.05) and 1.0.0.3840 (2.06)
- **IDs:** 65, 87, 88, 89, 93, 108, 114
- **What broke:** Classes gained or lost virtual functions, so slot-based addresses moved by one (the title screen's slots 35 and 113 became 36 and 115 on the DLC build). A site pack had 8 of 438 such sites wrong. On 2.05 every info-table manager's vtable lost a slot (0xF to 0xE), and on 2.06 another (0xE to 0xD: the last slot, 13, went; slots 0 to 12 kept their places, [PF-074](#pf-074-game-build-1003840-changed-the-definition-table-and-row-layout)).
- **Root cause:** A game change; slot numbers are not stable across builds.
- **Fix or workaround:** Slot-based IDs are re-checked per build; packs mark slot sites they can't check as unresolved.
- **Check that catches it now:** the value audit flags a vtable whose slot count or class changed (`slots: 0xF -> 0xE`). The 2.05 sign-off of these was completed under PF-002. Since Patch Day v2 part 2, repair suggestions and the function matcher align a grown or shrunk vtable slot by slot (`match.align_vtable_slots`), and `cdal patch-analyze --apply-safe` moves a slot signature to the aligned slot: on 1.0.0.3840 against 1.0.0.3732 (checked 2026-11-27, starting from what main's signatures resolve), it took about 20 minutes: 869 broken and 581 blocking IDs got 1,223 suggestions with a signature, 201 safe; 83 were kept and 118 reverted by the second audit (88 for a layout to re-read). Every kept value is the one the manual repair found, or, for 1077 `ResourceLoader::FindMatchingChildIndex`, the near copy the manual repair left without a value; none of the 286 suggestions the manual repair rejected was applied, and 5168 (slot 245 -> 249) and 1015 (slot 14 -> 15) were repaired with their slot signatures moved. The run also showed what keeps auto-repair safe: a high-confidence match placed five functions the manual repair had rejected, so a match now also needs the old and new code at least 90% alike; and a lone signature through a caller or a slot needs an `expect` of the target's bytes, or the audit rightly calls it unchecked.
- **Lessons:** When a vtable's size changes, every slot ID of that class needs a look. A matcher's confidence says where a function went, not that it still does the same thing: compare the code before taking a repair without a person.

### PF-013: BSX held its checked contracts after an item row grew

- **Status:** fixed
- **Kind:** layout
- **Reported:** 2026-11-07, while looking for BSX gaps.
- **Builds:** 1.0.0.3527, 1.0.0.3576
- **IDs:** 34, 41, 381, 387
- **What broke:** The build files for 3527 and 3576 lacked these IDs in `checked_ids`, so BSX's after-call and combat events, and Lua's hit, death and revive, refused on the live game. An offline audit could also carry an approval forward despite a high-confidence mismatch or a changed layout.
- **Root cause:** `ItemInfo` rows grew 8 bytes on 3527 (ID 34 reads +8 inside a row); the other three changed only by protector noise the audit couldn't tell apart yet. The approval filter skipped two kinds of blocking evidence.
- **Fix or workaround:** Checked offline from 3479 to 3576 and added to `checked_ids`; the audit's protector filter learned the noise patterns ([Per-build evidence](../research/BUILD_EVIDENCE.md)). Exclude each affected contract from `checked_ids` and grant nothing after an incomplete comparison.
- **Check that catches it now:** `audit --write-bsx-checks` carries forward only contracts it can prove unchanged; the rest are listed for review. `test_build_gates.py` checks the saved build and audit JSON on strict failure.
- **Lessons:** A contract BSX depends on has to be re-proved on each build; missing proof turns features off rather than on.

### PF-014: BSX stays off on 2.05

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-11-13, on patch day for 2.05.
- **Builds:** 1.0.0.3663 (2.05), 1.0.0.3732
- **IDs:** 180, 246, 247, 248, 450, 451, 765, 767, 768, 770, 775, 776, 777, 5689, 5690
- **What broke:** BSX's contracts on 2.05 are not checked yet (Lua definition tables also changed shape), so 13 BSX-required IDs are held without a value and BSX's game features stay off. CDAL itself works.
- **Root cause:** A game change, and the rule that BSX only runs on contracts checked for that build.
- **Fix or workaround:** CDAL's data first shipped with these IDs held off. On 2026-11-20 every value was stored on 1.0.0.3663 (from the two runs of 2026-11-18 below) and on 1.0.0.3732 (two more agreeing runs, with new signatures for 180, 246, 247, 767, 768 and 770 that also give the 3576 values), and the hold was replaced by a per-build gate: BSX turns on no game event on a build whose file lacks `bsx_checked` ([BSX on a new build](../maintainers/MAINTAINING.md#bsx-on-a-new-build), [PF-036](#pf-036-a-bsx-hold-did-not-carry-over-to-the-next-game-build)). 451 is `changed-meaning` on both 2.05 builds; the new IDs 5689 `DefinitionTable::RowEntries` (+0x20) and 5690 `DefinitionEntry::Row` (+0x08) describe the 2.05 tables, and BSX Lua's reader uses them when 451 has no value, so scripts that list 451 keep working. On 2026-12-11 (#654), both `db/builds/1.0.0.3663.json` and `db/builds/1.0.0.3732.json` (alongside `1.0.0.3840`) recorded `bsx_checked` from the automated and hand-played sessions logged in `bsx/STATUS.md`, with zero held or quarantined BSX IDs remaining. Earlier record: on 2026-11-18 two independent offline runs compared all 13 on 1.0.0.3663 with 1.0.0.3576 and gave the same result for each: 180 is at 0x8825B0, 246 at 0x71C37F0 and 247 at 0x8830BB; the offsets moved (248 to +0x24C, 776 to +0x1A8, 777 to +0x370, 450 to +0x28); the constants were renumbered (775 is 0x19, 765 is 0xB40, 767 is 0xB80, 768 is 0x8EC); 770 is at 0x6F3E1C0 with kind 0x838. A second pair of runs on the tables' readers gave the 2.05 reader the same shape twice: the u32 count at manager +0x28 bounds the ordinal, the directory pointer is at manager +0x20, an entry is 0x18 bytes, the row pointer is at entry +0x08, and the ordinal still indexes the directory directly. The row offsets 452 to 457 keep their values. On 1.0.0.3732 (2026-11-20) 180 is at 0x882CD0, 246 at 0x71C9930, 247 at 0x8837DB and 770 at 0x6F441C0 (proved by the `TrocTrUseItemReserveSlotReq` vtable its static initializer stores there); the offsets and constants are as on 3663.
- **Check that catches it now:** the BSX gate (`bsx_checked`, flags bit 3 in the compiled data), `test_build_gates.py`, and the `### BSX` section of the patch-day report, which runs `lua-bytes` on every Lua example.
- **Lessons:** Ship the data, hold the feature: never let one part's unchecked contract hold back everyone's addresses.

### PF-015: The game hung at start after a Windows update

- **Status:** fixed
- **Kind:** hook
- **Reported:** 2026-11-12, by beta testers using Crimson FastLoad with CDAL 0.7.3.
- **Builds:** every game build; Windows 11 26100.9974 (KB5132061)
- **IDs:** none
- **What broke:** The game hung before its window. The Windows update put `Sleep` on the same memory page as `VirtualProtect`'s code; FastLoad hooks `Sleep` through CDAL, and SafetyHook made that page non-executable while the hooking thread was still running on it.
- **Root cause:** SafetyHook's thread trapping on system DLL pages.
- **Fix or workaround:** CDAL 0.7.4 patches SafetyHook to keep system DLL pages executable while it hooks. Players: install CDAL 0.7.4 or later.
- **Check that catches it now:** `test_system_function_hooks` in `tests/cpp/test_hooks.cpp`; the build stops if SafetyHook's code moves, so a SafetyHook update has to re-check the patch ([maintainer notes](../agents/MAINTAINER_NOTES.md)).
- **Lessons:** Windows updates can break hooks on system functions without any game change; test a hook library update against a hook on `Sleep`.

### PF-016: Two mods hook the frame timer without CDAL

- **Status:** workaround
- **Kind:** other mod
- **Reported:** 2026-11-07, by a mod author whose time-slow feature stopped working with FastLoad installed.
- **Builds:** 1.0.0.3576
- **IDs:** 140, 326
- **What broke:** The author's pause hooks `FrameTimer::Update` (140) with its own hook library and refuses to run if anything else owns the function. Instant Menu Pause hooks the same function, so the two clash. FastLoad, which was blamed, touches neither.
- **Root cause:** Two mods detour one function outside a shared hook chain.
- **Fix or workaround:** Run only one of the two. The real fix is both mods hooking through CDAL, so they share one ordered chain.
- **Check that catches it now:** none automatic; `CDAL/hooks.log` names a foreign hook when a CDAL hook goes onto an already-hooked function.
- **Lessons:** Find which mods share a hook site before blaming one; check `CDAL/hooks.log` and the historical records in `db/compat/` to see which mods touch the same sites.

### PF-017: A hang blamed on FastLoad came from another mod

- **Status:** workaround
- **Kind:** other mod
- **Reported:** 2026-11-07, as a FastLoad clash with Ambient Sounds Control.
- **Builds:** 1.0.0.3576
- **IDs:** none
- **What broke:** The game hung at the splash with Ambient Sounds Control 1.0.38 or later and FastLoad. It hangs the same way with a FastLoad that does nothing, and without FastLoad: the newer versions' D3D12 panel spins in a start-up present loop.
- **Root cause:** In the other mod, not in CDAL or FastLoad.
- **Fix or workaround:** Use version 1.0.34 or a later fixed build of that mod (newer builds reached the world in 1.0.0.3663 and 1.0.0.3732 lab runs). CDAL can't fix bugs inside another mod.
- **Check that catches it now:** the lesson is a test order. A hang note (`CDAL\hang-*.txt`, from the hang watchdog) should name the mod on the stuck thread's stack and say whether it spins; not yet checked in game for this case, which is one of the in-game steps in [Testing hang notes in game](../maintainers/MAINTAINING.md#testing-hang-notes-in-game).
- **Lessons:** Before blaming a mod, test with a build of it that does nothing, then without it, and read the splash window as a splash, not a title screen.

### PF-018: CDAL hooks on a function another mod already detours

- **Status:** workaround
- **Kind:** hook
- **Reported:** 2026-11-16, by a mod author whose mod wraps functions that Combat Evolved and another mod detour themselves.
- **Builds:** every build
- **IDs:** none
- **What broke:** Nothing yet; the question was which detour runs first. When a CDAL hook goes in after the other mod's detour, CDAL chains on top of it; when the other mod hooks later, it usually stacks on top of CDAL. So the order depends on load order and timing.
- **Root cause:** Mods that hook outside CDAL aren't in CDAL's ordered chain.
- **Fix or workaround:** Make each detour correct whether it runs first or second, call `original()` once, and don't unhook at run time. `CDAL/hooks.log` says "was already hooked outside CDAL by <module>; chaining on top of it". The real fix is the other mods moving to CDAL hooks.
- **Check that catches it now:** the `hooks.log` line above.
- **Lessons:** CDAL's priority only orders hooks placed through CDAL.

### PF-019: The SDK's Studio command line closed at once when double-clicked

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-14, by a beta author who said Studio wouldn't open.
- **Builds:** CDAL 0.7.4
- **IDs:** none
- **What broke:** The author double-clicked the SDK's `tools\cdal-studio.exe`, which is Studio's command line: with no arguments it printed its help and closed. The app is the separate `CDAL-Studio-<version>-setup.exe`.
- **Root cause:** Two programs with one name, and a command line that didn't explain itself.
- **Fix or workaround:** From CDAL 0.7.5, the command line opens the installed app when double-clicked, or explains and waits; the SDK's `tools\README.txt` says which is which ([STUDIO.md](../guides/STUDIO.md)).
- **Check that catches it now:** Studio's own tests.
- **Lessons:** When an author says a tool "won't open", ask which file they started.

### PF-020: Patch day didn't run, or ran twice

- **Status:** fixed
- **Kind:** process
- **Reported:** 2026-11-01 (1.0.0.3462) and 2026-11-13 (2.05).
- **Builds:** 1.0.0.3462, 1.0.0.3663
- **IDs:** none
- **What broke:** On 1.0.0.3462 the patch watch asked before running, the question was closed, and patch day never ran. On 2.05 two patch-day runs overlapped, the second recreated the first one's work folder, and both failed; the report was also longer than a pull request description allows.
- **Root cause:** A prompt that could be dismissed, and no lock between runs.
- **Fix or workaround:** The patch watch runs patch day after every patch without asking and only tells the maintainer; patch day holds a lock (a second run exits with code 4) and cuts a long report with a note ([After a game patch](../maintainers/MAINTAINING.md#after-a-game-patch-one-command)).
- **Check that catches it now:** the lock, and the patch-day tests.
- **Lessons:** Patch day must never wait on a person to start.

### PF-021: Turning CDAL off in DMM deletes it

- **Status:** workaround
- **Kind:** other mod
- **Reported:** before the closed beta, while testing installs.
- **Builds:** every build
- **IDs:** none
- **What broke:** Disabling CDAL in DMM deletes `bin64\CDAL`, with the data and the logs.
- **Root cause:** How DMM removes a mod it installed.
- **Fix or workaround:** Install CDAL by hand, as [the quickstart](../guides/QUICKSTART.md#players) says, not through DMM.
- **Check that catches it now:** none.
- **Lessons:** Keep CDAL's install steps manual until loaders treat shared libraries differently.

### PF-022: The report tool counted the updater's backup as mods

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-17, in the review of the diagnostics plan.
- **Builds:** CDAL 0.7.5 and 0.7.6 (report tool 1.0; fixed in report tool 1.1)
- **IDs:** none
- **What broke:** After `Update CDAL.cmd` installed a new release, the report listed `CDAL\backup\<version>\BSX.asi` among the player's mods, and could list the backup's `cdal.dll` as an extra copy of CDAL.
- **Root cause:** `update-data.ps1` keeps the release before in `CDAL\backup\<version>\`, and the report tool treated every `.asi` under `bin64` as a mod.
- **Fix or workaround:** The report tool lists `CDAL\backup` as the updater's backup and leaves it out of the mods, the ASI loaders, the extra `cdal.dll` copies and the copied text files ([REPORTING.md](../guides/REPORTING.md#what-the-zip-contains)).
- **Check that catches it now:** the report-tool step in `.github/workflows/scripts.yml` puts a backup with `BSX.asi` and `cdal.dll` in its fake game folder.
- **Lessons:** Any folder a CDAL tool writes into `bin64` needs a rule in the report tool.

### PF-023: A crashed run was gone after two restarts

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-17, in the review of the diagnostics plan.
- **Builds:** CDAL with the session record (C API 6, before a release)
- **IDs:** none
- **What broke:** A player whose game crashed and who then started it twice more before reporting had only the two clean runs in `session.json` and `session-prev.json`. The crash run's session was gone, `hooks.log` could have rotated, `bsx.log` had been started again, and the report tool built its summary from whatever was newest. Separate offline session checks found missing reports from older clients and stale enabled rows after a failed retry.
- **Root cause:** The session record kept one run back, and the report tool had no way to choose a run. API 9 read an error code from API 6-8 tail padding. The feature table also ignored a second failure after recovery.
- **Fix or workaround:** `cdal.dll` keeps each run in `CDAL\runs\<start>-<pid>\` at the next start, with its notes, its part of `hooks.log`, its `bsx.log` and the hashes of the code it ran: the 5 newest and the 3 newest that went wrong ([FORMAT.md](../reference/FORMAT.md#run-history-cdalruns)). The report tool builds the report from one run, by default the newest that went wrong ([REPORTING.md](../guides/REPORTING.md)). Accept unknown codes as unspecified in 56-byte x64 reports and update unnamed rows on each transition until a named feature takes over.
- **Check that catches it now:** `test_run_history` in `tests/cpp/test_hooks.cpp` (a crash, then two normal starts), and the report-tool step in `.github/workflows/scripts.yml`. `test_c_api.c` uses nonzero padding and retries a requirement across three initializations.
- **Lessons:** Diagnostics that only exist for the last run are lost by the restart that usually comes before a report.

### PF-024: The game's own Exit skips DLL shutdown, so a normal quit counts as failed

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-17, by the Laptop lab testing the diagnostics build (#398, #399, #400).
- **Builds:** 1.0.0.3663; CDAL with the session record and run history (C API 6, before a release)
- **IDs:** none
- **What broke:** After a quit from the game's menu (Esc, Others, Exit, Exit), `CDAL\session.json` stays at `"state": "running"`, `hooks.log` has no line after the quit, and no exit note is written. The next start logs "the previous session ... ended without a clean exit and without a note: it was closed from outside" and run history files the run as `unclean exit (still running at the next start)`, `failed: true`. Every normal quit counts as failed, and the report tool picks the newest such run over a real crash. A close request at the title menu ends the same way. Two lab runs where the game closed by itself about 20 s after the start (intermittent, CrimsonDesertTelemetry + Crimson Desert Trade Route Planner + Camp Happens + Horseback Weapon Placement) left no note either, and Windows logged no crash.
- **Root cause:** The game ends its own process without the normal shutdown that calls `DllMain` with `DLL_PROCESS_DETACH`, where `cdal.dll` wrote `exited` and the exit note: `TerminateProcess` on itself (seen in game on 1.0.0.3663 on 2026-11-18: "session end: the game closed itself through TerminateProcess, exit code 0"). A mod that calls `ExitProcess` was caught (CrashTest `Mode=exit` wrote "Closed by: CDAL.CrashTest.asi").
- **Fix or workaround:** `cdal.dll` hooks `kernelbase!TerminateProcess` and `ntdll!NtTerminateProcess` at session start, through its own hook manager and first in the chain, and records the end when the process ends itself: `exited` and `session end: the game closed itself through ...` in `hooks.log`, or an exit note when a mod is the nearest caller. It never overwrites `crashed` or `hung`, leaves an exit code from `0xC0000000` up (a crash handler's) as `running`, and a kill from another process stays unclean ([MAINTAINER_NOTES.md](../agents/MAINTAINER_NOTES.md#exit-notes-and-the-end-of-a-session)). The report tool also prefers a run with a crash, hang or note over a newer unclean one. Still to confirm in game: that the menu quit and the title close now end with `exited` and which function the `session end:` line names; then this entry becomes `fixed`.
- **Check that catches it now:** `test_exit_notes` in `tests/cpp/test_hooks.cpp`: a child ending itself with `TerminateProcess` (pseudo-handle and real handle), `NtTerminateProcess`, and with another mod hooking `TerminateProcess` through CDAL, must leave `exited` and no note; one killed from outside must stay `running`; one ending with `0xC0000005` must stay `running`; `cdal_exit_helper.dll` calling `TerminateProcess` must get an exit note naming it. In game: [Testing silent exits in game](../maintainers/MAINTAINING.md#testing-silent-exits-in-game), step 4, and the lab's play harness, which quits from the menu and reads `session.json`.
- **Lessons:** Test the normal way out in game before building on it; a clean exit can't be assumed from Windows' documented shutdown.

### PF-025: A second game start filed the running session as ended

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-17, by the Laptop lab.
- **Builds:** 1.0.0.3663; CDAL with the session record and run history (C API 6, before a release)
- **IDs:** none
- **What broke:** A second `CrimsonDesert.exe` started while one was in the world. Its `cdal.dll` rotated `session.json`, logged "the previous session (pid 23868, ...) ended without a clean exit", and filed the live session in `CDAL\runs\` as `unclean exit (still running at the next start)`. The live game then crashed, and its crash note was not in that folder until the next start refiled it.
- **Root cause:** The start-up check did not test whether the previous session's process was still alive.
- **Fix or workaround:** Before it moves anything, the session start checks the pid in a `session.json` that still says `running` or `hung`: alive, the same exe, and created no later than that session's `started` (a reused pid belongs to a newer process). Then the second copy logs `session start skipped: the game is already running as pid ...`, keeps no session record and leaves `session.json`, the notes and `runs\` as they are.
- **Check that catches it now:** `test_exit_notes` in `tests/cpp/test_hooks.cpp` starts a second child while the first one's session runs, and checks the skipped line, that `session.json` still has the first child's pid and `running`, and that no `session-prev.json` or `runs\` folder was made.
- **Lessons:** A launcher, a double-click or a Steam relaunch can start the game twice; session files are shared by every copy.

### PF-026: Hang notes on every start of a slow PC

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-17, by the Laptop lab testing hang notes (#398).
- **Builds:** 1.0.0.3663; hang notes from the diagnostics build (not released)
- **IDs:** none
- **What broke:** On the lab laptop, a slow PC, every game start wrote a hang note about 30 s in: the game's own main thread busy at `exe+0x422F723` with no mod on its stack, then "hang: the game answers again after 28 s". `longest_window_stall_s` on clean runs was 28 to 33 s. Of 41 such stalls in the lab's runs that night, 38 lasted 26 to 39 s, two 44 and 46 s (30 mods at once) and one 82 s (a set that never reached the world). It is the laptop being slow, not a mod: the stuck thread is the game's, and the same start is to be measured on a faster PC.
- **Root cause:** The 25 s trip time (`kTripMsDefault` 20 s after Windows' 5 s) was below a normal start's stall on a slow PC. It was a guess, made before any measurement.
- **Fix or workaround:** The trip time is now 60 s (`kTripMsDefault` 55 s): almost twice the usual stall, above the 44 and 46 s ones, for PCs slower than the laptop. The real hangs the lab saw lasted minutes, and a note that comes late is better than one on every start. `CDAL\hang-notes.off` still switches the notes off. The mod lab waits up to 75 s for a note (`tools/lab-world.ps1`).
- **Check that catches it now:** the measurement in [Testing hang notes in game](../maintainers/MAINTAINING.md#testing-hang-notes-in-game), repeated on a new game build or lab PC, and the lab's count of `(recovered after N s)` notes; the reasoning is in the comment on `kTripMsDefault` in `src/cdal_watchdog.cpp`. The offline frame-stall test waits for the completion message in `hooks.log` before releasing its worker. Releasing it when the note first appeared could erase the callback from the sample on a busy machine.
- **Lessons:** Set a watchdog threshold from measured normal runs on a slow PC with the mods players actually use, not from a guess.

### PF-027: Outside-hook notes name win32u.dll

- **Status:** fixed
- **Kind:** hook
- **Reported:** 2026-11-18, by the Laptop lab (report tool 1.1).
- **Builds:** 1.0.0.3663
- **IDs:** none
- **What broke:** When Crimson FastLoad hooks three `user32.dll` exports through CDAL (`USER32.dll+0x74040`, `+0x74100`, `+0x74110` in the lab's hang notes), `hooks.log` says "note: 0x7FF939664100 was already hooked outside CDAL by win32u.dll; chaining on top of it" (also ...110 and ...040). The report tool turns that into "Outside hooks: another mod hooked or patched game code without CDAL (win32u.dll)" on every run, and with `-Run` adds "Since that run, win32u.dll is not in bin64 any more".
- **Root cause:** Those `user32.dll` exports are one instruction, `jmp [__imp_NtUser...]` into `win32u.dll`: Windows forwarding its own export. The outside-hook check counted a jump into any other module as another mod's hook; it only let a jump inside the same module pass.
- **Fix or workaround:** A jump from a Windows DLL straight into another Windows DLL is not an outside hook any more (`foreign_hook_at` in `src/cdal_hooks.cpp`), and the `rex.w jmp [...]` stubs kernel32.dll uses are read too. `binaries.json` leaves Windows' DLLs out. The report tool 1.2 never counts a Windows DLL as a mod, an outside hook or a file that left `bin64`, also for runs an older `cdal.dll` recorded.
- **Check that catches it now:** `test_windows_forwarding_not_foreign` in `tests/cpp/test_hooks.cpp` hooks `user32!GetDoubleClickTime` (a jump into `win32u.dll`) and `kernel32!IsDebuggerPresent` through CDAL and fails on an outside-hook report; the `report-tool` job in `.github/workflows/scripts.yml` has a `win32u.dll` outside-hook line and `binaries.json` row and fails if the summary names it.
- **Lessons:** An outside-hook check needs a test on Windows' own stubs.

### PF-028: A mod crashes the game's crash reporter because it runs there too

- **Status:** workaround
- **Kind:** other mod
- **Reported:** 2026-11-17, by the Laptop lab (Windows Error Reporting).
- **Builds:** 1.0.0.3663
- **IDs:** none
- **What broke:** `crashpad_handler.exe` crashed with an access violation in `SuperAxiomForce.asi` (0xc0000005 at offset 0x2253) while a 30-mod lab batch ran. The game kept running.
- **Root cause:** In the other mod: the ASI loader also loads every `.asi` into `crashpad_handler.exe`, and this mod doesn't check which process it is in.
- **Fix or workaround:** The game is not affected, but its crash reports may be lost while it happens. The mod's author needs a process check ([PORTING.md](../agents/PORTING.md) step 3). `tools/mod-lab.ps1` now checks Windows Application Error events for `crashpad_handler.exe` after each run (recording `crashpad_crashes` and a note in `run.json`), and `tools/cdal-diagnostics.ps1` records `crashpad_crash_events` and flags faulting mod DLLs/ASIs in `summary.md` (`Things to look at`).
- **Check that catches it now:** `cdal-studio check` and `port-scan` flag missing `in_game_process()` checks on CDAL ports; `tools/mod-lab.ps1` and `tools/cdal-diagnostics.ps1` detect `crashpad_handler.exe` crashes in the Windows Application log (covered by `tests/powershell/lab-cleanup.Tests.ps1` and `tests/powershell/diagnostics.Tests.ps1`).
- **Lessons:** AGENTS.md rule 2 matters for third-party mods too; check Windows' error log for crashpad in lab runs.

### PF-029: A mod makes its own folder in bin64, and the lab left it behind

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-18, by the Laptop lab (report tool 1.1).
- **Builds:** 1.0.0.3663
- **IDs:** none
- **What broke:** KC- Gilded Compass 1.2.2 creates `bin64\KC - Gilded Compass\` at run time and loads its `Gilded Compass Core.asi` from there itself (its log: "Gilded Compass core loaded from the KC - Gilded Compass folder"). After the lab run the folder stayed in bin64, and the report tool listed the core as a mod.
- **Root cause:** `request-ids.ps1` undoes only the files it placed (its journal), not folders a mod creates during the run.
- **Fix or workaround:** `tools/request-ids.ps1` now snapshots top-level directories in `bin64` before the run and moves any newly created directories (excluding `CDAL`, `_cdal_request_aside`, and `_cdal_lab_aside`, with cross-volume copy+remove fallback) into `<Out>\bin64-created\` in its `finally` cleanup. `tools/mod-lab.ps1` harvests `.log` and `.txt` files from `bin64-created` into `modlogs\`, notes the folder names in `run.json`, and removes the temporary copy so batch runs do not duplicate mod binaries across lab folders.
- **Check that catches it now:** `tests/powershell/lab-cleanup.Tests.ps1` verifies that folders created inside `bin64` during a run are moved out of `bin64` and that logs written inside them are still captured into `modlogs\`.
- **Lessons:** A lab run must leave bin64 as it found it, including what the mod itself wrote.

### PF-030: Four 2.05 values were a neighbouring function, and one repair left a mod's site

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-11-18, by an offline audit of the 2.05 values against 1.0.0.3576, run twice independently.
- **Builds:** 1.0.0.3663 (2.05)
- **IDs:** 1955, 1974, 1975, 2306, 2451
- **What broke:** Four IDs had a 2.05 value that resolved, looked plausible and was wrong. `QuestInfoManager::SweepCachedRows` (1955) was vtable slot 11, but 2.05 moved the sweep to slot 10 and put another function in slot 11. `SkillPointDataList::Send` (1974) and `RefreshSkillPoint::Send` (1975) were two other packet senders (messages 0x959 and 0x906 instead of 0xBD3 and 0xA0A). The same review also "repaired" `InventoryTransfer::ApplyType2Branch_Read2` (2451), and that repair was the mistake: 2451 is an address-only ID for the place Bulk Sell And Donate patches, the mod's own 2.05 byte pattern lands on the stored value 0x2E59E62, and the review moved it 7 bytes on to the instruction that fits the ID's name better. The next Nexus rescan showed the mod's address without an ID, a few hours after the merge. `ReserveSlot::FindItem` (2306) was a sibling function with the same start that first tests a byte at [R9+0xD]. A mod hooking any of them on 2.05 would have hooked the wrong place.
- **Root cause:** Signatures that still matched exactly once after the game changed around them: an RTTI slot with no check on the code it leads to (1955), a call followed by a stack store that another call site also had on 2.05 (1974, 1975), and a pattern written for 2.05 from a look-alike function, which then matched that look-alike on every build (2306). A unique match was taken as proof of the same place.
- **Fix or workaround:** The four have the right 2.05 value and new signatures (2026-11-18). 1955 reads slot 10 on 2.05 and slot 11 before it, each guarded with `expect` on the sweep's first instructions. 1974 and 1975 go through the call sites in `KnowledgeChange::ApplyValidatedChange` (1971); the new signatures give every stored value from 1.0.0.3392 to 1.0.0.3576 and the right sender on 2.05. 2451 is back at 0x2E59E62 with its earlier signature, and its description says what the instruction is on each build. 2306 is found from the code after its read lock, which the sibling doesn't have, and the new signatures give every stored value from 2976 on, including the address where the lab saw Boss Ammo hook it. Both runs gave the same addresses, and 1955 and 2306 were also checked by hand in the disassembly.
- **Check that catches it now:** the `expect` guards on the signatures: if the code at the place changes again, the ID fails instead of pointing somewhere else. For other IDs there is no general check yet; the audit flags a changed instruction, but only a second reading of the code told these apart.
- **Lessons:** An address-only ID that exists for a mod means "where that mod patches", not what its name suggests: before moving one, look at where the mod's current byte pattern lands (the Nexus scan record), and re-run the offline scan (`cdal nexus sync --offline`) before merging a change to IDs that mods use. "Matched exactly once" is not "the same place". A slot signature needs an `expect` on the function it reaches, and a call-site signature needs something that names the callee (the message number it sends, the caller it sits in). After a large patch, re-read address-only IDs against the previous build even when they resolve.

### PF-031: Game build 1.0.0.3732 broke 29 signatures, one landed on a shared stub, and one function changed meaning

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-11-19, by patch day on the automation host.
- **Builds:** 1.0.0.3732 (Steam build 26776744, PE timestamp 0x6AFDC0CF)
- **IDs:** 43, 111, 128, 170, 171, 1202, 1206, 1264, 1278, 1291, 1327, 1629, 2001, 2446, 2447, 2456, 2890, 3055, 3674, 3712, 4240, 4883, 4884, 4968, 5109, 5265, 5307, 5449, 5516, 5517, 5518, 5559, 2287, 5629, 5630, 2185, 2367, 2404, 2419, 2434, 2442, 2453, 2454, 2527, 2586, 2692, 2702, 2709, 3081, 3087, 3102, 3114, 3140, 3147, 3402, 5665, 5666, 5667, 5668, 5669, 5670, 5671, 5672, 5673, 5674, 5675, 5676, 5677, 5678, 5679, 5680, 5681, 5682, 5683, 5684, 5685, 5686, 5687, 5688, 5691, 5692, 5693, 5694, 5695, 5696, 5697, 5698, 5699, 5700, 5701, 5702, 5703, 5704, 5705, 5706, 5707, 5708, 5709, 5710, 5711
- **What broke:** Patch day resolved 4389 of 4479 IDs. 29 IDs that had a 1.0.0.3663 value found none, among them `SaveGame::LoadSlot_QueueCall` (43), a required address for Crimson FastLoad, which then refuses the build. Validate then stopped patch day: `Unclassified::PlaystationButtonsIconsFunctionA` (5559) resolved to 0x3AD930, the same value as `icu_78::CollationKeys::LevelCallback::Slot1` (5282), although the two differed on 1.0.0.3663. 0x3AD930 is a shared `mov al,1; ret` stub. 5282 is right (every ID around it moved by the same 0x410), and 5559 is really at 0x31439B0, which is 0x4530 on, like its neighbours.
- **Root cause:** Code changes around the matched bytes. In the protected code 1.0.0.3732 computes the stack offset before ID 43's call with `xor ecx` instead of `sub ecx`. Elsewhere the frames, registers and branches changed. 5559's signature went through vtable slot +0x1C8 of a class whose slot now points to the shared stub, and it had no `expect` on the function it reached. `ItemDetailModalMessage::Prepare` (1291) still exists (0x101BC80), but it no longer destroys the item it is given, and the message keeps its item copy at +0x210 instead of +0x1C0, so a hook written for 1.0.0.3663 would misbehave there.
- **Fix or workaround:** 28 IDs have new signatures, written from the game's code. Two independent research runs gave the same 1.0.0.3732 address for each, and each new signature was checked to be unique on 1.0.0.3663 and 1.0.0.3732 (exe and dump) and to land on both builds' values. The new signature goes ahead of the older ones. 5559 has a signature on its own code instead of the vtable slot. 1291 gets no 1.0.0.3732 value; its build file marks it `changed-meaning`. `Unclassified::SpouseOverhaulFunctionF` (3055) lost the signature taken from Spouse Overhaul's byte pattern: on 1.0.0.3732 that pattern matches another function (0x741FC0), so the mod itself will patch the wrong place until it is updated, while the function the ID names is at 0xEC29A0. One proposed signature for `InventoryUi::PrepareItemDialog` (1206) was unique on 1.0.0.3663 and 1.0.0.3732 but landed one byte off on 1.0.0.3576; the one used gives the stored value on all three. Follow-up on 2026-11-19: every ID still without a 1.0.0.3732 value was looked at again, with two independent research runs per list, and only results both runs gave were kept. `ItemDetailModalMessage::PrepareBorrowed` (5629) is the new ID for 1291's function on 1.0.0.3732, with the contract above (the item is borrowed, the copy is at +0x210). The place Horseback Weapon Placement hooked through `FrameLoop::Update_AfterCall` (2287) is a single join again from 1.0.0.3663 on, after the vtable restore, and has the new ID `FrameLoop::Update_ScopeReleaseJoin` (5630). `Friendly::SetNpcRecord` and `SetPetRecord` (170, 171), which Trinity still asks for, are marked `changed-meaning` on 1.0.0.3663 and 1.0.0.3732: they describe the 0x68-byte trust record the game dropped in 1.0.0.3392, and 752 and 753 cover the 0x78-byte records. 23 older changed-meaning IDs now name the existing ID that does their job (for example the `*Info::GetByRowValue` family points to the pointer-taking `GetByRow` IDs), four got new successor IDs (5631 to 5634), and 30 game addresses mods use on 1.0.0.3732 got address-only IDs (5635 to 5664). Left without an ID: addresses in padding between functions (Broomy, Speeder Bike, Enhanced Pets), places that no longer exist (Random Boss Encounters, Wyvern and Blackstar Boost), and two addresses the runs did not agree on (Press Play, Spouse Overhaul 0x741FC0). Follow-up on 2026-11-20: Ghidra's analysis of 1.0.0.3732 was added to the research ([GHIDRA.md](../maintainers/GHIDRA.md)), again with two independent runs per list. The 19 code IDs 2185, 2367, 2404, 2419, 2434, 2442, 2453, 2454, 2527, 2586, 2692, 2702, 2709, 3081, 3087, 3102, 3114, 3140 and 3147 changed meaning on 1.0.0.3663, mostly because a key the game passed by value is now passed by pointer in RCX; each has a successor (5665 to 5683), with the same address from both runs on 1.0.0.3663 and 1.0.0.3732. For 3081, 3087, 3102 and 3114 the new instruction reads a neighbouring global, which their descriptions say. `StringInfo::GetByRow_Body` (5684) is the function behind 112's jump and the successor of 3402. Four functions are new IDs: 5685 to 5688. Results only one run gave, or that the runs disagreed on, were left out. Later that day the leads only one run had given were run again by two blind runs with REA, Ghidra through its MCP server; six agreed and are new IDs (5691 to 5696), among them the `_isWild` read in `RegionInfo::ReadBinary` that Wyvern's pattern used. The runs disagreed on 5638's description, so it stays as it is. On 2026-11-21 the status page still showed the mods whose IDs changed meaning (170, 171, 1291, 2287) as "waiting for a CDAL update", though their successors (752, 753, 5629, 5630) have values; it now counts those addresses as "moved to a new CDAL ID". The same night two REA runs gave the 13 addresses Outfit Manager, Clear the Road and Loot Aura used without an ID (5697 to 5708, and 5711 at 3045 + 0x1D4). Still open: Wyvern's 1.0.0.2976 site (the runs disagreed), and three old addresses that are not instruction starts (Press Play and Random Boss inside an instruction, Enhanced Pets in padding).
- **Check that catches it now:** validate's same-address check, which stopped patch day before anything was committed. A slot signature that can reach a shared stub needs an `expect` on the function it reaches (see [PF-030](#pf-030-four-205-values-were-a-neighbouring-function-and-one-repair-left-a-mods-site)).
- **Lessons:** Check a new signature on every build with stored values (here 1.0.0.3576 too), not only the two it was written for. When two IDs share a value, compare each with its neighbours' moves: the one whose move matches theirs is right. A patch-day failure at validate leaves the build file in the worktree and needs a signature fix on main before a rerun, because patch day starts from origin/main.

### PF-032: Three authors asked to be left out of CDAL

- **Status:** fixed
- **Kind:** process
- **Reported:** 2026-11-19, at the authors' request.
- **Builds:** 1.0.0.3663, 1.0.0.3732
- **IDs:** 140, 147, 222, 592, 635, 722, 723, 724, 813, 815, 816, 818, 819, 820, 1003, 1004, 1005, 1018, 1019, 1021, 1022, 1023, 1025, 1028, 1070, 1071, 1072, 1074, 1075, 1078, 1088, 1100, 1121, 1122, 1123, 1132, 1157, 1213, 1217, 1236, 1238, 1239, 1249, 1250, 1253, 1262, 1263, 1292, 1541, 1542, 1543, 1544, 1545, 1546, 1547, 1548, 1549, 1550, 1551, 1552, 1603, 1604, 1620, 1621, 1622, 1623, 1624, 1629, 1630, 1631, 1632, 1633, 1634, 1635, 1664, 1892, 1893, 1894, 1895, 1901, 1919, 2234, 2245, 3156, 3373, 3415, 3416, 3417, 3418, 3449
- **What broke:** Three authors asked for their mods to be left out. CDAL had kept their downloaded files, scans and lab runs, a record and status row for each of their mods, their names in other mods' records, BSX recipes and examples built on their mods, and ID descriptions, signatures and address choices that came from their mods. Some IDs had no other evidence.
- **Root cause:** The opt-out only removed a mod's pages. Nothing removed what CDAL had learned from the mod, and the scan, lab and review kept using its files.
- **Fix or workaround:** `db/compat-opt-out.json` authors can carry `"scrub": true` (internal procedure in `docs/maintainers/NEXUS.md`). The sync then deletes their files and never downloads, scans or reviews their mods, the export leaves them out of every record, and no public page names them (the status page's **Excluded Authors by Request** box was removed on 2026-11-27). IDs that only their mods used were retired and searched for again from the game's code alone (English and Korean strings, two to four independent runs per ID): 47 are back on 1.0.0.3663 and 1.0.0.3732 (2222 and 2223 as the server-side twin of two look-alike functions), 31 stay retired (2161 repeats 1005). The IDs listed here were re-checked the same way: 86 agree with their stored values (1074 has a look-alike twin, now named in its description), 2234 keeps the value another mod uses, 1549 is retired, and 1631 and 1634 moved 0xA bytes to the site the runs found (their earlier-build values withdrawn).
- **Check that catches it now:** `validate` fails while any file in `db/compat` or `db/symbols` names an author with `scrub` set; `python/tests/test_tools.py` checks the prune and the record scrub; `python/tests/test_site.py` checks that no site page or `status.json` names them.
- **Lessons:** Keep what CDAL learns from a mod traceable to that mod, so it can be removed on request. Prefer evidence from the game's own code ([ID_FINDING.md](../agents/ID_FINDING.md)).

### PF-033: A mod hidden on Nexus stayed on the status page

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-19, by a user: Kaehotic Creations - Chromatic Character (Nexus 3810), an old version its author hid on 1 November 2026, was still on the status page. The same day the status site build failed on Camp Happens Enhanced (Nexus 4093), which is under moderation.
- **Builds:** every build
- **IDs:** none
- **What broke:** A mod hidden on Nexus, removed by Nexus or under moderation kept its status row. Separately, the site's date refresh stopped the whole build when Nexus answered 403 "File currently not available" for a mod under moderation.
- **Root cause:** Nexus's mod list leaves such mods out without saying so, and the mod watch only read the mods the list had, so their library entries and records never changed. The date refresh only knew Nexus's "Mod not available" answer.
- **Fix or workaround:** After a complete list, the mod watch asks Nexus for the status of each library mod the list didn't have and stores it; the export marks the `db/compat` record with `nexus_status`, and the status page leaves those mods out while keeping the record ([Mods Nexus no longer shows](../maintainers/STATUS_SITE.md#mods-nexus-no-longer-shows)). 3810 is marked by hand. The date refresh treats both 403 "not available" answers as an unavailable mod.
- **Check that catches it now:** `python/tests/test_tools.py` (`test_nexus_mods_hidden_or_removed_on_nexus_get_their_status`, `test_compat_export_marks_mods_nexus_no_longer_shows`) and `python/tests/test_site.py` (`test_mods_nexus_no_longer_shows_leave_the_status_page`, the moderated case in the date refresh test); `validate` rejects a malformed `nexus_status`.
- **Lessons:** A list from Nexus says what is published, not what was removed: check what went missing before trusting a record.

### PF-034: A port called done left the program the mod carries unported

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-19, from a mod author's port of a UI mod that ships a prebuilt core `.asi` from another project and loads it at start.
- **Builds:** every build
- **IDs:** none
- **What broke:** The agent ported the UI part and reported the mod as done. The core it carries still found its game addresses by its own patterns and pinned the game exe by hash, so it broke on the next game patch; the UI part fed it addresses, and its `DllMain` still loaded the core and did file work. Studio's Check passed, because it only read the UI part's source and only looked for the process check in `DllMain`.
- **Root cause:** The port scan and Check had no idea a mod can be two programs. Nothing listed a carried or loaded `.asi`/DLL, exe hash or version checks, or what `DllMain` actually calls, and nothing compared the agent's own "done" with what was left.
- **Fix or workaround:** The port scan (Python and Studio) lists carried and loaded programs, embedded binaries, exe hash and version pins and writes into another mod, under "Other programs and game-version checks". Studio's Map asks for each program's source and copies it into the work copy under `parts/`, so both are ported in one job ([PORTING.md, recipe 12](../agents/PORTING.md#recipe-12-a-mod-that-carries-or-loads-another-program)). Check reads `DllMain` and the functions it calls and names each forbidden call, fails on a loaded unported program or an exe pin, and shows **Fully ported** or **Partly ported** with what's left, including what the agent wrote in `cdal-port-handover.md`. Ship needs a tick before a partly ported mod is sent.
- **Check that catches it now:** `python/tests/test_tools.py` (`test_port_scan_finds_other_programs_and_exe_pins`), `python/tests/test_studio_parity.py` (the two-part fixture), and `cargo test -p cdal-studio-core` (`startup` tests, `the_verdict_and_whats_left`, `a_part_with_source_is_ported_in_the_same_job`, `a_parts_source_goes_into_parts`).
- **Lessons:** A port is only done when every program the mod runs is on CDAL. Read what `DllMain` calls, not only whether it checks the process, and don't take an agent's "done" without checking it.

### PF-035: Two item fields were a neighbouring field for several builds

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-11-20, by the game-code proof run: a blind run and an Opus review both found another offset than the stored one, and the game's own failure strings settled it.
- **Builds:** 1.0.0.3527, 1.0.0.3576, 1.0.0.3663, 1.0.0.3732
- **IDs:** 271, 272
- **What broke:** `ItemInfo::PriceList` (271) was stored as 0x190 on 1.0.0.3527 to 1.0.0.3732, but the game reads `_priceList` at 0x198 there; 0x190 is the field before it. `ItemInfo::ItemType` (272) was stored as 0x37 on 1.0.0.3732, but `_itemType` moved to 0x38 there; 0x37 is `_useDropSetTarget`. A mod or BSX script reading these fields got the wrong data on those builds.
- **Root cause:** Both signatures matched the shape of a field read (`lea rdx,[rsi+imm]` followed by the reader call), not the field itself. ItemInfo::ReadDefinition reads dozens of fields with the same instructions, so after a field was added, the pattern matched the neighbour.
- **Fix or workaround:** The stored values are fixed. Each ID now has a string signature ([String signatures](../reference/FORMAT.md#string-signatures)) that starts from the `lea` of its own failure message ("ItemInfo의 _priceList를 읽어들이는데 실패했다.", "ItemInfo의 _itemType를 읽어들이는데 실패했다."), steps back to the read just before it and checks its opcode with `expect`. It gives the right offset on every build from 1.0.0.3392 to 1.0.0.3732, the 3732 shift included, and replaces the signatures that only matched the shape of the read. Both IDs have a `game_code` record pointing at it.
- **Check that catches it now:** the game-code proof ([Proving an ID from game code](../agents/ID_FINDING.md#proving-an-id-from-game-code)): a blind run that finds another address than the stored one is reviewed instead of recorded.
- **Lessons:** A signature for a field in a long run of identical reads must tie to something unique to that field, such as its failure string. A pattern that only matches the shape of the read finds the neighbour after the layout grows.

### PF-036: A BSX hold did not carry over to the next game build

- **Status:** fixed
- **Kind:** process
- **Reported:** 2026-11-20, while checking BSX on 1.0.0.3732.
- **Builds:** 1.0.0.3663 (2.05), 1.0.0.3732
- **IDs:** 248, 765, 775, 776, 777
- **What broke:** 1.0.0.3663 held 13 BSX IDs without a value (`bsx_held`) because BSX was not checked on 2.05. Patch day for 1.0.0.3732 started a new build file, so the hold did not apply there: these five got values from their signatures and only eight stayed held. BSX turns a feature on when its IDs have values, so a feature that needed only these five could have run on contracts nobody had checked. The other held IDs happened to keep every BSX feature off.
- **Root cause:** The hold lived in one build file and depended on IDs staying without a value. Nothing made "BSX is checked here" a property of the build.
- **Fix or workaround:** The hold was replaced by a gate. A build file says `bsx_checked` once a game session or comparison checked BSX there; it is compiled as flags bit 3, `cdal_build_flags()` (C API 7) returns it, and BSX turns on no game event without it, unless `[BSX] UncheckedBuild=1` is set for a test. Every value is stored as for any other mod. See [BSX on a new build](../maintainers/MAINTAINING.md#bsx-on-a-new-build).
- **Check that catches it now:** a build without `bsx_checked` compiles without the flag (`test_bsx_checked_flag_follows_the_build_file` in `python/tests/test_build_gates.py`), `validate` refuses an empty `bsx_checked`, and the patch-day report's `### BSX` section says BSX stays off on the new build.
- **Lessons:** A safety switch must belong to the build, and default to off on a new one. Don't make it depend on data staying absent.

### PF-037: A sublevel lookup took its ordinal by pointer again on 2.05

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-11-20, while fixing the Lua definition-table reader for 2.05.
- **Builds:** 1.0.0.3663 (2.05), 1.0.0.3732
- **IDs:** 1625, 1628
- **What broke:** `SubLevelDefinition::GetByOrdinal` (1625) took a u32 in EDX from 1.0.0.3392 to 1.0.0.3576. On 2.05 it takes a pointer to a u16 in RCX again (as on 2976) and reads the 2.05 table layout. Its description still said EDX and listed only builds up to 3479, and 1628's description did not say what its caller passes on 2.05. A Lua `cdal.call` with the old contract would pass a number where the game reads a pointer.
- **Root cause:** The same change as [PF-006](#pf-006-table-lookups-changed-their-calling-convention), on a lookup PF-006 did not list. The signatures kept matching, so nothing flagged the description.
- **Fix or workaround:** Both descriptions give each build's contract, checked offline on 1.0.0.3576 and 1.0.0.3732 on 2026-11-20. The example `skill_cap_rule` reads the ordinal from EBX, which still holds it on 3732, and got a 3732 form ([PF-038](#pf-038-the-lua-byte-check-failed-scripts-that-had-a-working-alternative)).
- **Check that catches it now:** none automatic yet. The layout check (PF-001) compares offsets in prose, not calling registers; a check that compares the registers a description names with the code is still to do.
- **Lessons:** When one table lookup changes how it takes its key, check every lookup on that table manager, and every description that names a register.

### PF-038: The Lua byte check failed scripts that had a working alternative

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-20, running `lua-bytes` on 1.0.0.3732.
- **Builds:** 1.0.0.3732
- **IDs:** none
- **What broke:** `horse_display_limit` and `skill_cap_rule` failed `lua-bytes` on 1.0.0.3732, because the bytes at their IDs changed. After each got a 3732 form, the check still failed them: it treats a pattern that matched the previous build and misses now as broken, even when the script's new form matches at the same ID.
- **Root cause:** The check judged each pattern alone, not each ID a script patches.
- **Fix or workaround:** Both scripts try their forms in turn, and `lua-bytes` counts a missing pattern as broken only when no other pattern of the script matches at that ID. All 61 examples pass on 1.0.0.3732. Patch day now runs `lua-bytes` and lists failing scripts in its report.
- **Check that catches it now:** `lua-bytes` in the patch-day report's `### BSX` section.
- **Lessons:** Check a script the way it runs: by what it ends up installing, not by every alternative it carries.

### PF-039: Equip writes to the stack slot after its fifth argument

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-11-20, by the two-run prototype comparison of 1.0.0.3576 and 1.0.0.3732.
- **Builds:** 1.0.0.2976, 1.0.0.3392, 1.0.0.3460, 1.0.0.3479, 1.0.0.3504, 1.0.0.3551, 1.0.0.3576, 1.0.0.3663, 1.0.0.3732, 1.0.0.3840, 1.0.0.3850
- **IDs:** 34
- **What broke:** Nothing seen yet. `ClientEquipment::Equip` (34) was declared with five arguments, the fifth on the stack at entry `+0x28`. The game code also passes the address of entry `+0x30` (`[rbp+0x7F]` on post-2.06 builds) to a callee as a local scratch `int32_t*` out-value and reads it back across every tracked build (`0xA8E1EC` on 3576; `0xAC43CD` on 3732; `0xB0AE7B` on 3850). A hook that calls the original with five arguments may reserve only `0x28` bytes of outgoing stack, so the game can overwrite one of the hook's own locals. BSX's `EQUIP_AFTER` hook did exactly that kind of call; it ran in game on 3460 and 3576 without a visible fault.
- **Root cause:** The compiler reuses the caller's incoming 6th stack slot (`entry RSP+0x30`) for an uninitialized scratch `int32_t` local passed to a helper; neither game caller (`35`, `280`) populates `+0x30` before the call, though both allocate `0x30` bytes of outgoing stack space.
- **Fix or workaround:** Fixed on 2026-12-04: checked ID 34 across all 13 builds in `db/builds/` and updated `db/symbols/items.json` so ID 34 declares 6 arguments (`stack_argument_count: 2`, with sixth argument `reserved_scratch: u64` reserving entry `RSP+0x30`), all 13 `checked_builds`, and an explicit warning in its description. BSX calls the original with 6 arguments (`dummy_reserved = 0`), and hooks in C/C++ mods must do the same.
- **Check that catches it now:** `audit.overrun_stack_slots` and `audit.stack_slot_findings` inspect every `prototype.stack_argument_count` function whose body changed and flag entry-RSP stack slot accesses past `0x28 + 8 * stack_argument_count` (covered by `python/tests/test_prototypes.py`).
- **Lessons:** Compare every entry-RSP stack slot a function touches in its body with `prototype.stack_argument_count`, not only entry register reads and writes.
### PF-040: Code IDs that point inside an instruction

- **Status:** workaround
- **Kind:** value
- **Reported:** 2026-11-20, by the game-code proof run (anchor workers and an Opus review), then by the value audit's new check.
- **Builds:** 1.0.0.3663, 1.0.0.3732, 1.0.0.3840, 1.0.0.3850 (and earlier mod-sourced builds)
- **IDs:** 2135, 2196, 2259, 2297, 2411, 2412, 2433, 2562, 2563, 2578, 2720, 2726, 2751, 2759, 2777, 2778, 2782, 5098, 5612
- **What broke:** These `code` IDs land one or more bytes inside an instruction (for example the opcode byte after a REX prefix or an immediate/rel32 operand byte). Most came from a mod's byte pattern that patches an operand byte, so the mod works, but a CDAL mid hook at such an address cuts the instruction in two.
- **Root cause:** Address-only IDs taken from a mod's pattern kept the exact byte offset the mod patches. The value audit originally compared each code ID's instruction only when its masked body changed, so stable mid-instruction IDs never showed up until the `Inside an instruction` check was added.
- **Fix or workaround:** Workaround finalized on 2026-12-04: these 19 legacy IDs keep their exact operand addresses for existing byte-patch mods and cannot be safely used with CDAL `MidHook`. Re-audited all `code` IDs on `1.0.0.3850.exe` via `audit._View`: found all 18 original IDs plus `2777` (`pa::TrocTrMoveFieldAck::Slot2_Callee_Read` at `0xB802A6`, 1 byte inside `mov r9d, dword ptr [rip+disp32]`). Added the `"inside an instruction on purpose"` notice to `2777` so all 19 carry it verbatim.
- **Check that catches it now:** the value audit's **Inside an instruction** list (`inside_instruction`, covered by `python/tests/test_tools.py`), plus `test_mid_instruction_code_ids_document_purpose` in `python/tests/test_signature_guards.py` locking all 19 intentional mid-instruction IDs. On 2026-12-12 the audit listed ten marked IDs again on 1.0.0.3999 and 1.0.0.4014 because their notices began with a capital I. The audit now matches the test's case-insensitive check. `test_audit_compares_moved_values_with_the_previous_build` also verifies that newly misaligned IDs still raise findings.
- **Lessons:** A code ID names an instruction start unless a legacy patch requires an internal operand byte, in which case the description must explicitly mark `"inside an instruction on purpose"` and warn against `MidHook`.

### PF-041: Descriptions that name another instruction than the address

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-11-20, by the game-code proof run: blind runs found another address for 83 IDs, an Opus review read both, and anchor workers flagged descriptions the code contradicts.
- **Builds:** 1.0.0.3663, 1.0.0.3732, 1.0.0.3840, 1.0.0.3850
- **IDs:** 33, 112, 125, 1040, 1049, 1080, 1330, 1331, 1994, 2122, 2124, 2226, 2227, 2258, 2267, 2269, 2279, 2280, 2475, 2538, 2539, 2560, 2566, 2699, 2781, 2919
- **What broke:** The value is the place mods use, but the description named another instruction or offset, so a reader (or an agent re-finding the ID) picked another address.
- **Root cause:** Address-only IDs from mods' patterns originally got generated descriptions from surrounding code, and build updates shifted frame offsets or thunk structures (for example `112` becoming a 41-byte wrapper on 2.06 and `2566` shifting from `[rbp+0x68]` to `[rbp+0x58]`).
- **Fix or workaround:** Fixed on 2026-12-04: after the 2026-11-21 rewrite (55 descriptions anchored) and 2026-11-24 resolution of `1994` and `2699` ([PF-048](#pf-048-a-blind-run-disagreed-with-29-stored-values)), disassembled all 26 listed IDs on `1.0.0.3850.exe` and updated the remaining drifted descriptions (`112` wrapper vs pre-2.06 thunk, `2566` `lea rcx, [rbp+0x58]` vs `[rbp+0x68]`, and `2699` `1.0.0.3850` compare context) so every description matches its stored instruction and function.
- **Check that catches it now:** the game-code proof ([Proving an ID from game code](../agents/ID_FINDING.md#proving-an-id-from-game-code)): a blind run that lands elsewhere stops the record, and the case is reviewed.
- **Lessons:** A description must name the exact instruction or wrapper at the stored address and be updated when a patch changes a local stack displacement or inlines/wraps a thunk.

### PF-042: Credits written in a form the credit parser can't read

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-21, by an outside read-only review of the `game_code` coverage (a report the maintainer shared).
- **Builds:** all
- **IDs:** 137, 138, 1338
- **What broke:** The references page listed three IDs as "not recorded yet" although their sources name the work they were checked with. 137 and 138 named `tkhquang/CrimsonDesertTools (MIT)` without a commit, and the parser only reads GitHub references that carry one. 1338 said "Offline Trinity pattern review", which no credit form matches.
- **Root cause:** The credit forms in [Who found an ID](../agents/ID_FINDING.md) are read by regular expressions in `sourcedb.helped_by()`. A source written in another form is read as no credit, silently.
- **Fix or workaround:** 137 and 138 now cite the commit 9964525 of tkhquang/CrimsonDesertTools with the file and line of the pattern (checked against that commit on 2026-11-21: `VisualEquipChange_P1_FullPrologue` at `CrimsonDesertCore/include/cdcore/anchors.hpp:336`, `DyeCopier_P1_FullPrologue` at `CrimsonDesertLiveTransmog/src/aob_resolver.hpp:1482`). 1338 says "Trinity (XeTrinityz) pattern on Nexus and its source, reviewed offline".
- **Check that catches it now:** `validate` refuses a signature source that names `owner/repo (licence)` without a commit (`test_a_github_source_with_a_licence_but_no_commit_is_refused`).
- **Lessons:** Write a credit in one of the forms ID_FINDING.md lists, and check the ID's credit on ids.md after adding it. A source that names a project without a form the parser reads shows as "not recorded yet".

### PF-043: A hook site moved inside a block whose instructions were reordered

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-11-21, by the status-page gap research: two runs disagreed on Wyvern and Blackstar Boost's 1.0.0.2976 hook 0x1517039.
- **Builds:** 1.0.0.2976 against 1.0.0.3576, 1.0.0.3663 and 1.0.0.3732
- **IDs:** 5696
- **What broke:** The mod hooked `mov rax,[rbx]` at the start of RegionInfo's one-byte `_isWild` read on 2976. On later builds the same read block starts with `lea rdx,[rdi+0x0D]`, and `mov rax,[rbx]` comes 4 bytes later. One run matched the same instruction (block start + 4), the other the same place in the block (its start, ID 5696), so the 2976 address stayed without an ID.
- **Root cause:** A site can be defined by its instruction or by its role. When the compiler reorders a block, the two give different addresses, and a hook placed at the old instruction would now run after the `lea`, with RDX already set.
- **Fix or workaround:** A third run on 2026-11-21 read all three builds. 0x1517039 is the jne target that starts the block on 2976, so 5696 now has 2976 value 0x1517039, and its description says what moved. A hook there runs before the whole read block on every build. No new ID was added.
- **Check that catches it now:** none automatic. Two runs that disagree record nothing, so the case comes back for review, as it did here.
- **Lessons:** Map an old hook site by its role (the block's start, the read, the call), not by the bytes of the instruction there. When the order of instructions changed, say in the description which one the ID is on each build.

### PF-044: Function IDs that are one function under two names

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-11-21, by the game-code backfill: an address list showed four pairs of IDs with the same stored address, two more turned up when the new check ran.
- **Builds:** 1.0.0.2976 to 1.0.0.3732
- **IDs:** 129, 459, 668, 720, 3123, 3127, 3168, 3362, 3782, 3786, 3798, 3799
- **What broke:** Nothing resolved wrongly, but six pairs of IDs pointed at one function each, and neither description said so: `UsableItem::ItemBank` (129) and `Inventory::GetBucketForItemRow` (459), `InteractionOwnership::CheckTakeOrSteal` (668) and `Wanted::CheckCrimeTarget` (720), `UIClassList::Remove` (3362) and the Outfit Manager site 3127, `Actor::IsInBattle` (3168) and the Outfit Manager site 3123, `ClientSelfQuestDialogActorComponent::HasSpeakingActor` (3782) and `IsSpeakingForActor` (3798), `QuestDialog::GetActorCategory` (3786) and `CommonQuestDialogActorComponent::GetEffectiveCategory` (3799). A mod author reading one name can't tell that a hook on the other hooks the same function, and two research areas named one function twice.
- **Root cause:** Research areas named functions on their own, and nothing compared the values of different IDs on the same build unless they had just moved together on patch day ("When two IDs got the same address" in MAINTAINING.md).
- **Fix or workaround:** A blind REA run on 1.0.0.3732 read all four reported pairs on 2026-11-21: each is one function, its start, and every stored value is right; 3123 and 3127 are `code` IDs on the first instruction. Each of the 12 descriptions now ends with "Same function as <name> (<id>)". No value changed. For mods: hook one of the two, never both.
- **Check that catches it now:** the tests (`sourcedb.unnamed_twins`, run on `db/` by `python/tests/test_found_by.py`, in CI) refuse a `function` ID whose address another active `function` or `code` ID has on any build, unless each description names the other's ID in parentheses ([FORMAT.md](../reference/FORMAT.md)).
- **Lessons:** Before naming a function, look for an ID that already has its address. When two names fit one function, keep both, say so in each, and prefer the description that gives the fuller contract (3798 over 3782, 3799 over 3786).

### PF-045: Blind runs that land next to the stored address

- **Status:** fixed
- **Kind:** process
- **Reported:** 2026-11-21, by the game-code backfill: 13 of 670 blind REA runs gave another address than the stored one.
- **Builds:** 1.0.0.3663 and 1.0.0.3732
- **IDs:** 1338, 3510, 3513, 3517, 3555, 3592, 3593, 3594, 3595, 3602, 3628, 3867, 4368
- **What broke:** Nothing in the database: each stored value is right. The blind runs, which get only an ID's name, kind and contract, answered with a neighbouring place, in three ways.
  - **An entry that is one jump into protected code.** The stored values of 1338 (`ClientEquipSlotActorComponent::RefreshEquippedItems`, vtable slot 22), 3517, 3555, 3592, 3593, 3594, 3595, 3602 and 3867 are each a single `jmp` into the game's protected code (on 1.0.0.3732, for example, 1338's 0xAB8FF0 jumps to 0x96949A0). The blind runs followed the jump and gave its target. Hooks and calls go through the entry, so CDAL stores the entry.
  - **The other way round.** For `SaveCatalogue::ChooseAutoSlot` (3510) and `AutoSave::QueueEligibleActors` (3513) CDAL stores the body in protected code, and the blind runs gave the stub that jumps to it (0x1A1AE60 to 0xB6B0EA0, 0x2F4B300 to 0xE5A06D0 on 1.0.0.3732).
  - **A caller instead of the function.** For `StatChangeRangeDataList::ReadBinary` (4368) the blind run gave 0x17A72F0 on 1.0.0.3732, an outer keyed container that reads a u32 key per entry and then calls the stored 0x17A74E0. The stored function reads the dword count and then each 0x30-byte record (`_rangeName`, `_maxStatRate` and the two passive-skill lists), as its description says. For `Actor::AcquireRiderBySeat` (3628) the blind run gave 0x19A4F40, a stub whose body calls the stored 0x19951A0. The stored function reads the rider key at component+0x48+4×seat after testing +0xEB, as its description says.
- **Root cause:** A blind run reads the decompiled body, and a protected function's body sits behind its entry jump. A name such as `...List::ReadBinary` doesn't say whether it is the container or the list inside it.
- **Fix or workaround:** The jump cases get their record from the stored address, with a `how` that names the jump and its other end. 3628 and 4368 get no record from these runs.
- **Check that catches it now:** the blind-run comparison asks `cdal_tools.disasm.entry_jump` whether one address is a single `jmp` to the other, in either direction, and reports such a run as "same function (entry jump)" instead of a disagreement. The caller case still shows as a disagreement and needs a disassembler, as rule 3 of [Proving an ID from game code](../agents/ID_FINDING.md#proving-an-id-from-game-code) says.
- **Lessons:** Tell blind runs that CDAL's address for a protected function is the one its callers reach, and say which side of the jump it is. For a `...List::ReadBinary` or a helper with a wrapper, check whether the function found is the one that does the work or one that calls it.

### PF-046: Hook records that are no place in the game

- **Status:** fixed
- **Kind:** other mod
- **Reported:** 2026-11-21, by the status-page gap research: the last addresses without an ID in three mods.
- **Builds:** 1.0.0.2976, 1.0.0.3576 and 1.0.0.3663 (the lab runs), checked against 1.0.0.3663 and 1.0.0.3732
- **IDs:** 1173
- **What broke:** Three in-game hook records count as "addresses without a CDAL ID" on the status page, but none of them is a place a mod needs. Two runs per mod read each mod's own file and the game code; one of them had only the mod's files.
  - **Press Play** (Nexus 834) hooks a fixed module offset, 0xBB07C0, with no pattern. On 1.0.0.2976 that is the imm32 inside `test dword ptr [rbx+0xC], 0x40000000`, so the 5-byte jump cut that instruction and the next one. The offset belongs to another game build.
  - **Random Boss Encounters - Endless Battles** (Nexus 2968) tries a fixed offset, 0x30E620, before it scans for its function. On 1.0.0.3576 it wrote its jump there, in the middle of `sub byte ptr [rcx], al`. The function it means is `ReferencedLockScope::AcquireMode0` (1173), which both runs found from the mod's prologue check and which has an ID on every build.
  - **Enhanced Pets - Hunting and Looting** (Nexus 3735) puts a 14-byte `jmp [rip]` relay at 0x24620, in the int3 padding after a function: a code cave, where any free bytes would do.
- **Root cause:** The lab records every jump a mod writes into the game. A fixed offset from another build, or a relay in free padding, is recorded like a real hook site, and the coverage count can't tell them apart.
- **Fix or workaround:** No ID was added. `db/compat-site-reviews.json` records the three: Press Play's offset and Enhanced Pets' relay are marked as no place in the game and left out of their address counts, and Random Boss Encounters' record counts as 1173. Mods: find places by pattern or through CDAL, never by a fixed offset, and keep relays in your own memory.
- **Check that catches it now:** none finds such a record by itself; the gap research reads each remaining address in the mod's own code. Once reviewed, the Nexus export applies `db/compat-site-reviews.json`, and `validate` refuses an entry that names an ID that isn't active or gives no reason ([FORMAT.md](../reference/FORMAT.md)).
- **Lessons:** Before an address without an ID becomes a request, check what the mod meant to hook there. A jump in the middle of an instruction, or in padding, is not a site.

### PF-047: Credit history that the records don't say in a readable form

- **Status:** fixed
- **Kind:** process
- **Reported:** 2026-11-21, by the history check of the 742 IDs whose credit showed as "not recorded yet" on the references page.
- **Builds:** none (the records in `db/symbols` and their git history)
- **IDs:** 139, 225, 1888, 3387, 5630, 5684
- **What broke:** An outside run read the git history and research docs of the 742 IDs and gave a verdict for each; CDAL then checked every verdict against the commit that added the ID. Three kinds of record kept the credit from being read:
  - **A mod named in free text.** `blizz3010/CrimsonDesertCoop STATS_ACCESS_PRIMARY` (139, no commit after the project name), `Trinity/Longer Days field-time pattern` (225), `Used by Shiryu Tatoo.` (no `(byte pattern ...)`): the mod is there, but the credit parser only reads the forms in [ID_FINDING.md](../agents/ID_FINDING.md#recording-who-found-an-id), so 146 such IDs showed as not recorded.
  - **A mod named in passing.** The run called some IDs "found from game code only" because their sources say so, while the description names a mod: "the place Horseback Weapon Placement hooked moved here" (5630), "the inspected Flight Freedom ASI" (1888), "the by-value worker KC - Live Character Editor calls" (3387). Marking those `found_by: cdal` would have hidden the mod.
  - **A repair under a new ID.** 19 IDs found with Ghidra on 1.0.0.3663 (5665-5684) are successors of IDs a mod helped find (5684 succeeds 3402). A repair keeps the credit, so they are not CDAL's alone either.
- **Root cause:** `found_by: cdal` is set by hand, and `validate` only refused it when the credit parser itself found a mod. Free-text names and predecessors were not looked at.
- **Fix or workaround:** 433 IDs whose history shows game code only got `found_by: cdal`. 145 got their mods in the `Used by <mod> (byte pattern ...)` form, with the commit that shows it. 64 were held back (the cases above, and IDs added for mods in #191, #198, #211, #356 and #436), and 100 stay not recorded: their sites came from the excluded authors' mods (PF-032), whose names stay out. `validate` now refuses `found_by: cdal` when the record names a mod from `db/compat` or a credited GitHub project (except "ID N (a site X uses)"), or when the ID is the successor of a mod-credited ID.
- **Check that catches it now:** `validate` (`names_known_mod` and the successor check in `python/cdal_tools/sourcedb.py`); tests in `python/tests/test_found_by.py`.
- **Lessons:** Write every credit in one of the readable forms when the ID is added. Before marking an older ID `found_by: cdal`, read the commit that added it, not only its sources: an ID added for a mod's port or recipe usually had its site named by that mod.

### PF-048: A blind run disagreed with 29 stored values

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-11-21, by the game-code backfill: an outside blind run (Gemini, with only each ID's name, kind and contract) gave another address than the stored one for 29 of 512 IDs on 1.0.0.3663 and 1.0.0.3732.
- **Builds:** 1.0.0.3663 and 1.0.0.3732, with 1.0.0.3527 and 1.0.0.3576 for comparison
- **IDs:** 1907, 1913, 1914, 1963, 1971, 1990, 1994, 2100, 2125, 2130, 2131, 2177, 2178, 2239, 2240, 2456, 2686, 2687, 2699, 2705, 2722, 2870, 2906, 2949, 3386, 3712, 4073, 4076, 5636, 5660
- **What broke:** Both addresses of each were read in a disassembler on 1.0.0.3732. Every stored address is an instruction start.
  - **Same function across a single jump** ([PF-045](#pf-045-blind-runs-that-land-next-to-the-stored-address)), 4: 3712 (the run gave the stub that jumps to the stored body), 4073, 4076 and 5636 (the run gave the body the stored entry jumps to).
  - **The stored value is right**, 10: 1913 is exactly `NormalMovementMethod` 1276 + 14 inside 1125, as its description says, and 1914 is that call's target; 2131, 2177, 2178, 2239 and 2240 sit at the same offset in their parent ID's function as on 1.0.0.3576; 2100 and 2130 are the mod's patch site in their parent function, where the run picked the next instruction; 1971 has the same size (0xEFE) on every build.
  - **The stored value is the mod's site, and the contract is too thin to pick one place**, 12: 1907, 2125, 2456, 2686, 2687, 2705, 2722, 2870, 2906, 2949, 3386 and 5660. The run found another place that fits the words (for 2906 and 2949, another callee of the same vtable slot; for 3386, a second copy of the same routine outside the protected code).
  - **The stored value looked wrong**, 2 (answered below): `DonationRecord::SendToCampList` (1963) writes message 0xB36 on 1.0.0.3527 and 1.0.0.3576, but its stored function on 1.0.0.3663 and 1.0.0.3732 never does; the run's function (0x2CE7B20 on 1.0.0.3732) writes it twice. `CurrentTargetChangedAck::SerializeAndSubmit` (1994, already in [PF-041](#pf-041-descriptions-that-name-another-instruction-than-the-address)) likewise never writes 0xA31, and the run's 0x2CF57C0 does.
  - **Found later**, 1: two blind REA runs on 2026-11-23 both gave another address than the stored one for 1990 (`ServerNormalInGameActor::DetachDependentReferences`). Read in the code on 1.0.0.3663 and 1.0.0.3732: theirs is the wrapper in vtable slot 9, whose first call is the stored function, the helper the description names. The stored value is right.
  - **Still open**, 1: 2699, the PF-041 case whose twin function the description names.
  - **Answered 2026-11-24**: message numbers change between game builds. A packet class's descriptor (the object its static initialiser stores the vtable in) holds its number at +0xC. On 1.0.0.3576 they are 0xB36 (1963) and 0xA31 (1994); on 1.0.0.3663 and 1.0.0.3732 they are 0xA4F and 0xB2B, and 0xB36 and 0xA31 belong to other messages there. The runs that searched for the old numbers found those. So 1963's stored value is right (it is the one function that writes 0xA4F), and 1994's was wrong: the one function that writes 0xB2B is another, at the offset the description gives. 1994 is repaired on both builds, and its old signature, which found the wrong function, is gone. The 12 thin contracts now name their exact instruction, from runs that agreed on it, and have anchor records. 2699 has no twin: the stored address is inside the function at 0xE99FC0 on 1.0.0.3576, at +0x13C, and the code before it grew by 12 bytes on 1.0.0.3663, so it is at +0x148 there and on 1.0.0.3732.
- **Root cause:** For most, a contract that names a role ("the threshold compare", "a function with three callers") instead of the exact instruction or a code anchor, so a blind run can't tell the place from its neighbours. For 1963, the 1.0.0.3663 value was taken without checking the message number it serializes.
- **Fix or workaround:** At first none of the 29 got a game-code record and no value changed. On 2026-11-24 1994 was repaired on 1.0.0.3663 and 1.0.0.3732, and the descriptions of the thin code IDs name their exact instruction. 2699 is settled too: its stored values were right.
- **Check that catches it now:** rule 3 of [Proving an ID from game code](../agents/ID_FINDING.md#proving-an-id-from-game-code): a blind run that finds another address records nothing, so these come back for review; `cdal_tools.disasm.entry_jump` sorts out the jump cases.
- **Lessons:** For a packet or message function, the contract should name its message number, and a repair should check it. A code ID's contract should name its exact instruction. A message number belongs to one build: read it from the class's descriptor on the build at hand, never carry it over from another.

### PF-049: Status page texts that didn't follow the data

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-22, by the maintainer, from the "Unknown: no byte patterns" hover on the status page.
- **Builds:** 1.0.0.3663 and 1.0.0.3732 (the page's lab and scan data)
- **IDs:** none
- **What broke:** Some page texts said the same thing for every mod, or carried numbers typed into the text, so they were wrong for part of the rows:
  - "the mod does not look for places in the game's code" on all 228 mods without byte patterns, while the mod lab saw 69 of them hook or patch the game's code, and 28 had never run in the lab.
  - "Not updated" gave both possible reasons for every such mod instead of the one recorded.
  - The legend said every mod not built on CDAL finds the game's code with byte patterns; CDAL reads byte patterns for 112 of 347 on 1.0.0.3732.
  - "often with up to 30 other mods ... 30 seconds": the lab's largest start on 1.0.0.3663 had 29 other mods.
  - The Game builds search example named ID 1009 next to WorldSystem's address, which is ID 1.
- **Root cause:** Texts were written from what was true when they were written, not filled from the records the page is built from.
- **Fix or workaround:** The hovers pick their variant from each mod's own records (lab runs, coverage, the recorded "not updated" reason). Every number in a page text is a placeholder filled at site build: lab numbers from the lab's runs on the newest build it ran on, the date colours from one constant the page script also uses, the search example from the newest build's data.
- **Check that catches it now:** `test_status_page_texts_follow_the_data` in `python/tests/test_site.py` refuses a digit typed into an English page text (only filter names and "1" singular forms are allowed), and checks each variant against the data.
- **Lessons:** A status page text says only what the data shows for that row. When a sentence would need a number or a claim that can change, fill it from the records, or split it into variants the records choose between.
### PF-050: An ID run used plain Ghidra instead of the REA MCP

- **Status:** fixed
- **Kind:** process
- **Reported:** 2026-11-21, while porting KC - UI EDITION: the behaviour spec of its compass core, which gave the first 1.0.0.3732 value of the minimap icon list, was written with Ghidra's headless scripts only.
- **Builds:** 1.0.0.3663, 1.0.0.3732
- **IDs:** 5712
- **What broke:** Nothing in the data. The project's rule is that ID research uses the REA MCP (its decompiler, reference and value-flow tools on the analysed build), with Ghidra scripts and `cdal_tools disasm` as helpers. The first run for `MiniMap::IconScratchList` (5712) used plain Ghidra, and an earlier batch had done the same (`tools\ghidra\query.ps1` only). The second run used REA, but it had read the first run's notes, so it was not blind to the values.
- **Root cause:** Nothing checked which tools a run used: a `game_code` record said how many runs agreed, not with what. The spec was written as a description of a mod's compiled file, and the address it found on the side was then treated as an ID run.
- **Fix or workaround:** The second run for 5712 was made with REA 6.9.0 (decompile, incoming references on all three fields, procedure references of the push helper) and found the same address on 1.0.0.3576, 1.0.0.3663 and 1.0.0.3732, with a signature that resolves to it alone on each. A third run, made blind with REA (given only the name, kind and contract, before any result was shared), found the same data, count and capacity on 1.0.0.3663 and 1.0.0.3732 from other instructions in the same helper; it is the second independent run in the record. `game_code` records now list `tools`, and `validate` requires a non-empty `game_code.tools` list from `TOOLS_REQUIRED_FROM` (5712) on so every ID names the tools used (maintainer AI research batches still use REA and list `rea`, while external contributors can list their own tools such as IDA, Ghidra, or x64dbg) ([Proving an ID from game code](../agents/ID_FINDING.md#proving-an-id-from-game-code)).
- **Check that catches it now:** `validate` (`_validate_game_code` in `python/cdal_tools/sourcedb.py`; `python/tests/test_game_code.py`, `test_new_ids_list_their_tools`).
- **Lessons:** Say which tools a run used, in the record, not only in the pull request. A run that has read another run's notes or values is a check of that run, not an independent one: give the second run only the name, kind and contract, as ID_FINDING.md rule 3 says, and start it before anyone shares the first run's results with it.

### PF-051: A function named as a SetText callee reads text

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-11-21, while porting KC - UI EDITION: its compass core calls ID 2510 to read a control's text.
- **Builds:** 1.0.0.3479, 1.0.0.3504, 1.0.0.3551, 1.0.0.3576, 1.0.0.3663, 1.0.0.3732, 1.0.0.3840, 1.0.0.3850
- **IDs:** 2510, 177, 6170
- **What broke:** `UiControl::SetText_Callee` (2510) got its name from its caller, `UiControl::SetText` (177). KC - UI EDITION's compass core, compiled for 1.0.0.3576, calls it as `fn(control, char* buf, int size)` and reads the text back from `buf` (its quest log diagnostics), so it behaves as a text getter/formatter. An author who trusts the name would call it to set text.
- **Root cause:** Address-only IDs from mods' patterns got generated names from the code around them ([PF-011](#pf-011-ids-that-named-the-wrong-thing), [PF-041](#pf-041-descriptions-that-name-another-instruction-than-the-address)), and 2510 had no prototype or disassembly check.
- **Fix or workaround:** Fixed on 2026-12-04: disassembled and inspected ID 2510 in Ghidra (`1.0.0.3850`, matching identically back through `1.0.0.3479`). Confirmed it is a `0x15B`-byte UI control helper `void __fastcall(void* control, char* out_buffer, uint32_t max_chars)` that appends UTF-8 control text via `api-ms-win-crt-string-l1-1-0.dll!strncat` into `out_buffer` and returns `void`. Added the full Win64 `prototype` and accurate description to ID 2510, and added accurately named sibling `UiControl::AppendTextUtf8` (`6170`, same address, RTTI + prologue signatures verified on `1.0.0.3479` through `1.0.0.3850`). Kept 2510's identifier unchanged for mod compatibility and cross-linked both IDs.
- **Check that catches it now:** Both 2510 and 6170 carry validated Win64 `prototype` metadata (`out-pointer out_buffer, u32 max_chars -> void`), which `cdal-tools` port scan checks against call sites.
- **Lessons:** Disassemble callee IDs imported from mod patterns before naming or typing them, and record `prototype` metadata when adding an accurately named replacement ID.

### PF-052: Lab runs on the newest build that the Works on column ignored

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-22, by the maintainer: after the mod lab ran 325 mods on 1.0.0.3732 overnight, the status page still showed "Unknown" for most of them, and "No game addresses" for mods the lab had never run.
- **Builds:** 1.0.0.3732 (the page's lab and scan data, checked 2026-11-22)
- **IDs:** none
- **What broke:** Two columns said less, or more, than the page's records knew:
  - **Works on** came only from byte patterns and CDAL IDs. 235 mods had nothing in their files to predict from (no byte patterns, or none matching a CDAL ID), so they stayed "Unknown", although the lab had started 212 of them on that build and each reached the world and kept running.
  - **CDAL ID coverage** said "No game addresses" and **Can use CDAL for** said "Hook manager, crash notes" for 11 mods the lab had never run, as if someone had looked.
- **Root cause:** The page treated "no address found" as "no address used" without asking whether anyone had looked, and kept the lab's result out of **Works on** on purpose, even for mods where it was the only evidence.
- **Fix or workaround:** First (#486) a mod with nothing to predict from (`site.NO_FORECAST`) showed **Ran in game** (status `ran`) on a build where the lab's deciding run reached the world. The maintainer then asked (2026-11-22) that **Works on** come from CDAL's data alone, so mods don't have to be run in game after every update: `ran` and the lab mark after the name are gone, and such a mod shows **Likely works** when every game place it was seen using on the build has a CDAL ID with an address there (`site.same_places`, check `same_places`), or a review says it uses no game code (check `no_code`). How a start went never changes the column. A mod whose every place has a CDAL ID with an address on the build but that wasn't seen using them there stays **Unknown**: on 1.0.0.3732 every place of those 30 mods had moved since they were seen, 19 of them two game versions back, so a mod with fixed addresses would now point at the wrong code. It turns **Likely works** (check `searches`) only when a review of its code says it finds its places itself, and the mod watch reviews such mods too. A mod with no address found and no lab result on any build shows **Not run yet** / **Not known yet** (coverage `unrun`, use `unknown`). Still open: the laptop's audit of why the lab saw no address for the other mods (the collector wrote nothing in 49 runs on 1.0.0.3732, byte patches the collector may not see, pattern forms the reader can't read, fixed addresses).
- **Check that catches it now:** `python/tests/test_site.py::test_no_byte_patterns_is_its_own_mark_and_filter` (places that all match CDAL's data make "Likely works"; a place without an ID, an ID without an address or a run with no places doesn't; no run makes "unrun") and `test_coverage_use_and_lab_columns_tooltips_status_json_and_counts` (how a start went moves no status).
- **Lessons:** "Nothing found" and "not looked yet" are different results; give each its own state, and let every source of evidence the page has reach the column a reader looks at.



### PF-053: "No game addresses" for mods that use the game's code

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-22, by the maintainer: the status page said "No game addresses / Hook manager, crash notes" for 132 mods, and he didn't believe it.
- **Builds:** 1.0.0.3732 (the page's data and the mod library, checked 2026-11-22)
- **IDs:** none
- **What broke:** An audit of the 132 mods (their files and every lab run, read-only) found 28 that work through DirectX, input, Windows or game files only, 6 that edit game data they find in memory, 7 with no code file to judge, and 91 that do use the game's code, which the page couldn't see:
  - Most mods had no forecast because the mod scan read byte patterns only in spaced text (`48 8B 05 ?? ??`). Patterns kept as hex with no spaces, as backslash-x escapes or as a byte array with a mask string (`xxx????xx`) were not read at all. 16 of the 132 keep their patterns in such a form; the new reader reads and matches 4 of them against the game's code, and the rest keep raw arrays with a mask of x only, or patterns the reader can't tell from other bytes.
  - 10 mods have byte patterns, none of which finds its place on 1.0.0.3732. Coverage counted only addresses found, so they showed "No game addresses", and the lab left them out of its batches as not updated.
  - 17 mods got a new file after the lab batch picked its mods. The library pruned the old file and the export read only the current file's runs, so the addresses their earlier runs recorded (Easy Parry and Evade, Gilded Compass, Focused Shot Auto Marking, Fast Smooth Flight) went to 0.
  - 4 mods whose code is a DLL with a loader's name (an ESP's `dxgi.dll`, a console enabler's `xinput1_4.dll`, `winmm.dll`, `version.dll`) were never run: the library marked them as the mod's own code, but the lab left out every loader-named DLL.
  - 25 mods check the exe's hash or version and refuse other builds, at fixed addresses; 8 find functions through class tables, 6 patch bytes (in a batch the collector can't tell whose a changed byte is), 3 build their patterns while running, and 10 act only after a key press or another way.
- **Root cause:** "No game address found" was shown as "uses no game address". The reader knew one pattern form, coverage ignored patterns that missed, and lab results were tied to one file id and one file kind.
- **Fix or workaround:** The mod scan and Studio's `inspect` read hex with no spaces (10+ tokens of which a quarter are common x64 opcode bytes, or with a `??`; no run of 7 equal bytes, not a hash), backslash-x escapes and byte arrays with a mask string, all with at least 6 tokens and 4 fixed bytes of 4 values. On the whole library the no-space form went from 81% of its patterns matching no game build to unmatched ones left almost only in tables that hold patterns for several builds. A mod whose patterns all miss shows **Places not found** / **Not known yet** (coverage `unfound`). A new file keeps the places the newest run of an older file saw (`older_file`) until it has run in the world. The lab runs a mod's own loader-named DLL (alone, as it replaces a file). A mod with no byte patterns is **Not updated** for fixed addresses only when the lab saw it hook at least 2 places on an older build whose addresses its file holds, the CDAL IDs there moved since, and a run of its current file on the new build reached the world and hooked nothing. Numbers in a file that equal some CDAL address are not used on their own: that test matched 77 of 123 ordinary Windows and DirectX DLLs. `cdal request` dropped a mod's byte patch made before the collector's first scan as the game's own ("early"), so the export now reads the collector's own file for runs of a mod alone: an unowned patch that solo runs of other mods on the build never held, outside the protector's section, counts as the mod's (`compat.raw_patches`, `compat.common_patches`). Run alone on 1.0.0.3732, Sailing Tweaks patches 1 byte and I Ain't No Blacksmith 4; Always Blinding Flash Vision, Healthbar always on, InstantInteract and Super Axiom Force changed nothing in 30 seconds in the world. Byte patches in group runs stay unattributed: such a mod needs a run alone. What the audit found by reading each mod's code is recorded in `db/compat-code-reviews.json`, one entry per mod with the file it was read on, whether it uses the game's code and how: the page then shows **Uses game code** (hover: how, for example fixed addresses for one game version) or **No game code** (hover: what it does instead) instead of **No game addresses**. A new upload drops the entry until the new file is read ([FORMAT.md](../reference/FORMAT.md)). For a mod the review says holds fixed addresses (22 on 1.0.0.3732, checked 2026-11-22), the export now matches those numbers to CDAL IDs only when they are version-specific and cluster on one build (`compat.pinned_sites`: at least 5, 3 times as many as on any other build, and one per 100 KB of code), so chance matches in big files, which made the plain number test useless, don't count. Measured against 126 Windows, DirectX and bundled game DLLs on the laptop: at 3 places 7 of them passed (ntdll with 15 in 2.4 MB), at these thresholds none does, and 5 of the 25 mods reviewed as fixed are pinned. Later the same day the maintainer asked that the list show only mods CDAL can help with: a mod with no address found and no review now says **Not checked yet** / **Not known yet**, not **No game addresses** / **Hook manager, crash notes**; a mod that reads or changes game values in memory shows **Uses game data** with **Works on** unknown (those values can move in an update), not **Likely works**; and only **No game code** mods are hidden behind **Show mods without game code**, while mods without CDAL IDs that CDAL can help (site pack, IDs to request, not judged yet) show by default.
- **Check that catches it now:** `validate` refuses a code review with an unknown `how`, a `how` that doesn't match `uses_game_code`, two entries for one mod, or an address or byte pattern in its evidence, and `python/tests/test_site.py::test_code_review_splits_no_game_addresses` checks that a review shows on the page and drops after a new upload. `python/tests/test_pattern_forms.py` (the shared fixture `studio/tests/pattern_forms.json`, which `studio/core/src/inspect.rs::binary_patterns_match_the_python_reader` reads too; patterns that all miss make `unfound`; a new file keeps an older file's places; fixed addresses need the mod's own hook sites and a clean run on the build; a solo run owns the byte patches other solo runs don't have).
- **Lessons:** Say what was found and how, never more. Before a heuristic gives a verdict, run it on files that can't match (ordinary DLLs) and measure how often it fires.

### PF-054: Other game versions' patterns made working mods look broken

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-22, by the laptop's re-export after PF-053: the library rescanned with the new pattern reader would have published "Likely broken" or "Not updated" for mods the mod lab had just run on 1.0.0.3732, which reached the world.
- **Builds:** 1.0.0.3732 (the mod library, rescanned 2026-11-22)
- **IDs:** none
- **What broke:** The reader from PF-053 also reads hex with no spaces, backslash-x escapes and byte arrays with a mask. Mods keep tables of those for several game versions, and every other version's entry found nothing on 1.0.0.3732 and counted as a pattern not found. CD Friendly HUD went from Likely works to Likely broken (150 of 184 not found), and Horseback Weapon Placement, InstantInteract and Locked Items Only in the Radial Menu went to Not updated, while the lab ran each on that build to the world.
- **Root cause:** A pattern that finds nothing was taken as a broken pattern in every form. For spaced text, the form mods keep for the version they run on, that holds; for the other forms it doesn't.
- **Fix or workaround:** `request.pattern_sites` counts a pattern in the other forms only when it finds its place on the scanned build (`request.spaced_patterns` names the spaced ones, which count either way). The export that caught it was not published.
- **Check that catches it now:** `python/tests/test_pattern_forms.py::test_other_forms_count_only_when_they_find_their_place`. The mod watch also no longer merges a Nexus mod list update by itself when, with no new game build, it turns more than 3 mods broken, not updated or places not found, or any mod the lab ran to the world on that build (`cdal site-flips`, `python/tests/test_status_flips.py`): run on the export that published this (#489), it holds it, naming 18 mods.
- **Lessons:** Rescan and compare the page's counts against the last export before publishing a reader change: a mod the lab just ran that turns broken is a reader bug until shown otherwise.

### PF-055: What the mods' own logs said was thrown away

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-22, by the maintainer: "so many mods has nothing still" (100 of 349 mods not built on CDAL showed No game addresses on 1.0.0.3732 after PF-053 and PF-054).
- **Builds:** 1.0.0.3732 (lab runs and the logs the mods left in the game folder, checked 2026-11-22)
- **IDs:** none
- **What broke:** Many of those mods do use the game, and say so in their own logs, which the lab left in `bin64` and never read. Classic HUD Continued logs the six game addresses it writes zoom values to (`PLAN[0] RVA0x7187998 ...`): game data, which the collector doesn't compare. CrimsonSHARP logs the import it redirects. Mods pinned to one game build log why they did nothing ("Unsupported game build", "executable hash differs", "fingerprint mismatch"), so the lab saw no hook and the page said No game addresses, not Not updated.
- **Root cause:** The lab kept only the collector's file, `cdal.dll`'s `hooks.log` and message boxes; a mod's own log was nobody's evidence.
- **Fix or workaround:** `mod-lab.ps1` copies the `.log` and `.txt` files changed under `bin64` during a run (not `CDAL\`) into the run's `modlogs\`. The export reads those named after the mod's own files: a line refusing the build makes the mod Not updated when the run saw it place nothing (`compat.mod_log_said`, reported as "it said so"), and otherwise the addresses the log names with an `RVA`, `rva=` or `exe+` label count as its addresses (`compat.mod_log_sites`, `how` `log`). Runs from before this need a lab rerun to have logs.
- **Check that catches it now:** `python/tests/test_pattern_forms.py::test_the_addresses_a_mods_own_log_names_count` and `test_a_mod_whose_own_log_refuses_the_build_is_not_updated`.
- **Lessons:** Before a page says a mod does nothing, read everything the mod itself wrote during the run.

### PF-056: An old build's addresses were matched against the new build's IDs

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-23, found while adding the places read from mods' code.
- **Builds:** 1.0.0.3732 (checked 2026-11-23)
- **IDs:** none
- **What broke:** Quick Catch keeps fixed addresses for 1.0.0.3663. The export matched them to IDs on 1.0.0.3663, but its refresh then looked the same numbers up among the 1.0.0.3732 addresses, where they can name an unrelated ID. The same tool checks had a second trap: a byte check whose reader returned no bytes passed on every mod, because comparing nothing with anything succeeds.
- **Root cause:** `compat.refresh_ids` used the scan's build for every address in a mod's record. An address read from a mod's code belongs to the build the mod was written for.
- **Fix or workaround:** Such a site carries its `build`, and `refresh_ids` matches it there.
- **Check that catches it now:** `python/tests/test_site.py::test_reviewed_places_decide_works_on`.
- **Lessons:** Keep the build with every address. A check must fail on an empty read and pass on a known match: run it once on a place you know before you trust it.

### PF-057: Two rescans in one clock tick counted as one

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-23, by a full local test run: `test_nexus_library` failed once (`assert 0 == 1`), then passed alone and in CI.
- **Builds:** none (the mod scan)
- **IDs:** none
- **What broke:** A forced rescan sometimes scanned nothing. Under load the test failed once in 60 runs.
- **Root cause:** A rescan marks each file it scanned with the time it started, taken as unique. The Windows clock steps by up to 16 ms, so a rescan started within one step of the previous one had the same marker and skipped every file as already scanned.
- **Fix or workaround:** The marker has a random part after the time.
- **Check that catches it now:** `python/tests/test_tools.py::test_nexus_library` runs two rescans with a stopped clock.
- **Lessons:** A time is not a unique ID. When a test fails once, run it many times under load before calling it a fluke.

### PF-058: Addresses from older lab runs counted as the new build's

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-23, while applying an ID round: two blind runs said 12 places were existing IDs, but the address matched the ID's 1.0.0.3663 value instead of its 1.0.0.3732 value.
- **Builds:** 1.0.0.3732 (checked 2026-11-23)
- **IDs:** 5864, 5887
- **What broke:** A mod whose new file the lab hasn't run keeps the places an older file was seen using. Those came from runs on 1.0.0.3663 (73 of 125) and 1.0.0.2976 (12), but the export and the open-place lists took them as 1.0.0.3732 addresses. They showed as places without an ID (71 of 222 open places; only 151 are real), and an ID round searched for them: 5864 and 5887 exist because of it. Both are real places in the game with signatures that resolve alone on both builds, but no mod is known to use them, and their descriptions said otherwise. 3 site reviews rejected such addresses on 1.0.0.3732.
- **Root cause:** The same as [PF-056](#pf-056-an-old-builds-addresses-were-matched-against-the-new-builds-ids): an address was stored without its build. That fix covered fixed and reviewed addresses, not the ones kept from an older file's run.
- **Fix or workaround:** Those addresses carry the run's build, and are matched against that build's IDs. The two descriptions say what happened; the 3 reviews are gone.
- **Check that catches it now:** `python/tests/test_pattern_forms.py::test_a_new_file_keeps_the_places_an_older_file_was_seen_using`.
- **Lessons:** When a fix says "keep the build with every address", look for every place that stores one. Before a research round, compare its addresses with the stored values of other builds: an exact match is an old address.

### PF-059: Finished work waited for hours with nothing to wake it

- **Status:** workaround
- **Kind:** process
- **Reported:** 2026-11-23, by the maintainer asking "status?": two research rounds had been done for hours.
- **Builds:** none
- **IDs:** none
- **What broke:** Research jobs run detached and survive a restart of the agent session that started them; the background watcher that would have woken the session does not. Two rounds were finished at 16:21 and 17:56 and nobody processed them until 20:36. The second was also almost worthless: its search tool pointed at a folder that no longer existed, and it was chained without one test. On the same day the Nexus mod list pull request conflicted with main and the mod watch tried to merge it every half hour without rebuilding it.
- **Root cause:** Work that needs another step afterwards had only a process tied to one session to start that step, and a state that can't clear by itself (a conflict) was only retried.
- **Fix or workaround:** A round's scheduler writes `ALL_DONE.txt` in its folder, and every session checks the round folders when it starts or is woken. A search tool is run on one known ID before a round starts. The mod watch rebuilds its pull request on a conflict, and closes it when main already has its pages.
- **Check that catches it now:** none automatic for the rounds; the mod watch logs "conflicts with main; rebuilding it".
- **Lessons:** Don't rely on a watcher that dies with the session. Retry only what can change by itself.

### PF-060: A mod was credited with another mod's places

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-24, when four readings of Super Axiom Force's code contradicted the lab record the page showed.
- **Builds:** 1.0.0.3732 (checked 2026-11-24)
- **IDs:** none
- **What broke:** The page said Super Axiom Force likely works because it uses 8 places with CDAL IDs. Its own runs on 1.0.0.3732 recorded none. The 8 came from a run of another mod whose `with` named it, and the places of a run belong to that run's mod. Of 350 mods this changed one mark.
- **Root cause:** `site.lab_runs` adds the runs that name a mod in `with`, which is right for whether a start went well; `same_places` then read the places in them as the mod's own.
- **Fix or workaround:** `same_places` gets the mod's own runs only.
- **Check that catches it now:** `python/tests/test_site.py::test_a_companion_run_gives_no_places`.
- **Lessons:** A record gathered for one question (did the start go well) can't answer another (which places does the mod use) without checking whose it is. When two kinds of evidence disagree, find out why before picking one.

### PF-061: A pattern that matches several times read as missing

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-24, by the maintainer asking whether the mods with no known places can be solved.
- **Builds:** 1.0.0.3732 (checked 2026-11-24)
- **IDs:** 1
- **What broke:** The scan takes a pattern as found only when it matches once. Mods keep patterns that match many times because every match loads the same global: one of Boss Reinforcements and Greymanes Assemble matches 15 times, and all 15 load `WorldSystem::sInstance` (1). Both were uploaded on 2026-11-23 for the newest game, and the page said Not updated, because "none of its byte patterns finds its place". Over the library 48 such patterns in 17 mods read as not found; 33 of them lead to a CDAL ID.
- **Root cause:** "Not unique" was counted like "not there".
- **Fix or workaround:** A pattern with one RIP-relative load whose matches all load the same address has found that address (`request.same_target`). A mod is Not updated for its patterns only when none of them matches anything; one that matches several times, at different addresses, says nothing (`several` in the scan).
- **Check that catches it now:** `python/tests/test_pattern_forms.py::test_matches_that_all_load_one_address_found_it`.
- **Lessons:** Zero matches and many matches are different facts; count them apart.

### PF-062: A pattern scan that found nothing outranked a reading of the mod's code

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-24, by the maintainer asking whether the mods with no known places can be solved.
- **Builds:** 1.0.0.3732 (checked 2026-11-24)
- **IDs:** none
- **What broke:** The page said Not updated for a mod whose stored patterns the scan could not find, even where two readings of its code had followed the places it really uses on that build. The scan sees some of a mod's patterns (Pywel Wardrobe keeps most of its signatures in a form the scan does not read), so a stale fallback among them spoke for the whole mod.
- **Root cause:** `site.py` asked the review only when the scan gave no forecast, and "none found" counts as a forecast.
- **Fix or workaround:** On a build where the scan found none or less than half of the patterns and a review of the same file followed the places, the review decides.
- **Check that catches it now:** `python/tests/test_site.py::test_reviewed_places_decide_works_on`.
- **Lessons:** Failing to see something is weaker evidence than having followed it.

### PF-063: A mod file gone from the PC wiped its scan

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-24, by the export after a rescan of the library.
- **Builds:** 1.0.0.3732 (checked 2026-11-24)
- **IDs:** none
- **What broke:** Two current mod files were listed as downloaded but no longer on the PC. The rescan replaced their scans with an error, and the export then dropped one mod's IDs and addresses. It was seen before the export was published.
- **Root cause:** `scan_library` stored every failed read over the scan it had, although the file had not changed.
- **Fix or workaround:** A missing file keeps the scan of the same files; the problem is still reported.
- **Check that catches it now:** the missing-file step in `python/tests/test_tools.py::test_nexus_library`.
- **Lessons:** Not being able to look is not a result. After a rescan, compare each record with the one before: nothing a record knew may disappear without a reason.

### PF-064: A busy PC turned a test script off

- **Status:** fixed
- **Kind:** process
- **Reported:** 2026-11-24, by CI on a pull request that changed only data (`bsx_lua_integration` failed, then passed on a rerun); recurred 2026-12-13 in `bsx_lua_api9` (tests 12B and 12D) on two consecutive loaded runner attempts.
- **Builds:** none
- **IDs:** none
- **What broke:** In `bsx_lua_integration`, a script that should log three key events went off. On an idle PC it passed; with 3 busy processes per core it failed in 13 and 33 of 40 runs in two tries, and every failed run's log says `callback time limit exceeded`. On 2026-12-13, `bsx_lua_api9` also failed twice in a row on a slow loaded Windows runner during initial multi-module script load (once in `havok_physics_ragdoll_blood` and once in `crimson_frame`), even after `Watchdog` added `GetThreadTimes` CPU accounting.
- **Root cause:** `bsx_lua_integration` gave all its scripts `TimeBudgetMs=20` so its endless script stopped soon, tripping on wall time while waiting for the processor. Later, `bsx/lua/tests/api8_tests.inc` and `bsx/lua/tests/api9_tests.inc` used `TimeBudgetMs=15` and `TimeBudgetMs=20` to test `Watchdog::HostPause`; on Windows, `GetThreadTimes` has 15.625 ms tick granularity, so loading large multi-module API 9 scripts (`havok_physics_ragdoll_blood` and `crimson_frame`) across two clock ticks on a busy runner exceeded both the 20 ms script budget and CPU threshold before `WORLD_READY`.
- **Fix or workaround:** `bsx_lua_integration` uses the largest limit (2000 ms), which its endless script still hits (40 of 40 runs with the same load pass), and prints the log on failure. `api8_tests.inc` and `api9_tests.inc` host-pause tests now use `TimeBudgetMs=50` for inline scripts and `TimeBudgetMs=100` for full example/cookbook scripts (`havok_physics_ragdoll_blood` and `crimson_frame`), with mocked slow host calls raised proportionally to `60`-`120` ms (`> TimeBudgetMs`), and print `last_error` before asserting `error_count == 0`.
- **Check that catches it now:** `bsx_lua_integration` (first key callback stalls for 100 ms), plus `bsx_lua_api8` and `bsx_lua_api9` (`TimeBudgetMs=50`/`100` host-pause subtests).
- **Lessons:** A test that isn't about a tight timeout limit must not run near Windows' 15.625 ms `GetThreadTimes` tick granularity or under tight startup wall margins; keep mocked host stalls above `TimeBudgetMs` so host-pause coverage stays strict without flaking under load.

### PF-065: Studio said "sign in to GitHub" for every sign-in problem

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-24, by a beta tester whose **Settings > Update from GitHub** kept saying to install the GitHub CLI and run `gh auth login`, after they had done both (in an MSYS2 shell first, then the Windows CLI in PowerShell).
- **Builds:** none
- **IDs:** none
- **What broke:** Studio showed the same message whenever it had no token, whatever the reason, so the tester couldn't tell what was still wrong. They sorted it out themselves.
- **Root cause:** `ids_update::token()` ran `gh` from the PATH Studio started with and dropped why it failed. A CLI installed while Studio is open isn't on that PATH until Studio restarts, a `gh` that runs only inside MSYS2, WSL or Git Bash never is, and a CLI that isn't signed in gave the same answer as no CLI.
- **Fix or workaround:** Studio looks for `gh.exe` on its own PATH, on the PATH Windows has now (from the registry) and in the CLI's install folders, and the error names the cause: no CLI found, the CLI at a given path not signed in (with gh's own words), a sign-in GitHub didn't accept, or the account by name that wasn't invited, with the invitations link. The **GitHub CLI** check on **Set up** uses the same search. From CDAL 0.8.0 (Public Preview), catalog updates work anonymously without an invite and only suggest `gh auth login` when GitHub rate-limits requests.
- **Check that catches it now:** `ids_update::tests::a_refusal_names_its_real_cause` and the two tests beside it in `studio/core/src/ids_update.rs`.
- **Lessons:** An error that tells the reader what to do must come from the cause, not from the step that noticed it. A program that finds tools on the PATH should know the PATH it has may be older than the PC's.

### PF-066: The port scan missed new patterns and counted code the CDAL build leaves out

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-24, by a beta author whose CDAL build of KC - UI EDITION showed addresses "not in CDAL yet" and twice the hook calls in CDAL Studio.
- **Builds:** 1.0.0.3732 (checked 2026-11-24)
- **IDs:** 381, 5845, 6068
- **What broke:** One source tree builds the mod with and without CDAL (`/DKC_CDAL`). Studio's Port page and `port-scan` counted the patterns and MinHook calls of the `#ifndef KC_CDAL` code as still to port, while missing the three game places added after the port: the patterns were in `.inc` files (`tracker.inc`, `dmgdir.inc`), written as hex without spaces (`"48895C2410...????????"`), and the hit handler (381) was hooked with MinHook. The author had scanned a folder that held the source twice, so every hook call counted twice (254 instead of 127).
- **Root cause:** The scan read a fixed list of file types without `.inc`, took a pattern only with spaces between the bytes, read every line whatever `#if` block it was in, and read each copy of a file as more of the mod.
- **Fix or workaround:** The scan reads `.inc` (and `.ixx`, `.cppm`, `.tpp`) files, and hex without spaces when it has a `??` wildcard or CDAL has its bytes (so hashes and keys stay out). In C, C++ and C# files it leaves out `#if 0` blocks and the blocks a CDAL build switch (`KC_CDAL`, `USE_CDAL`, `WITH_CDAL`, `CDAL`: a name ending in `_CDAL`) leaves out, and reads a file that is an exact copy of another once. The report's **Code the scan left out** lists both, and Studio's Port page says how many. CDAL's own macros (`CDAL_SHARED`, `CDAL_HAS_HOOKS`) are not switches, and an `#ifndef` followed by its `#define` is an include guard.
- **Check that catches it now:** `python/tests/test_tools.py::test_port_scan_reads_the_cdal_build` and `test_port_scan_condition`, Studio's `scan::tests` with the same table, and `python/tests/test_studio_parity.py`, which scans the same mod with both tools.
- **Lessons:** A mod that builds both ways is ported when its CDAL build is: read the code that build compiles. A count that doubles when the folder does is counting files, not the mod. ID 5845's description ("distance-key helper") differs from what the mod uses it for (a world-to-screen projection): check the description before the author moves to it.

### PF-067: Two readings agreed on an address the mod doesn't use

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-25, by checking readings of 27 mods against the lab's records.
- **Builds:** 1.0.0.3479, 1.0.0.3663, 1.0.0.3732 (checked 2026-11-25)
- **IDs:** 6048, 6049
- **What broke:** Two blind readings of Summon Your Horse agreed on an RVA; the lab had seen its hook at exactly four times that. Earlier readings of Companion Abyss Gear Unlock had the same: four places were recorded, two of them a quarter of the real ones. Both landed in the middle of an instruction, and two IDs (6048, 6049) were made for what stood there.
- **Root cause:** The decompiler showed the module base as an `int` pointer, so `base + n` means `4 * n` bytes. Both readers used the same decompiler and copied `n`: they were blind to each other, but not independent of the tool.
- **Fix or workaround:** The two IDs were retired. A 2026-12-12 check found the compiler still emitted both fallback signatures and stored values on 1.0.0.3663 and 1.0.0.3732. Removed those signatures and values and kept the names and numbers reserved. The export drops a place of a fixed-address mod when the mod's files don't hold its number but hold two, four or eight times it (`compat.scaled_rvas`).
- **Check that catches it now:** `python/tests/test_site.py::test_a_number_the_decompiler_scaled_is_no_place_of_the_mod` and `python/tests/test_tools.py::test_misidentified_ids_cannot_resolve_from_compiled_database`.
- **Lessons:** Agreement says two readers saw the same thing, not that it is right. Check each number a reading gives against the file's bytes and, where there is one, the lab's record. A fixed address in the middle of an instruction is a sign of a misreading first.

### PF-068: Co-save load slot wiped when RootTitle::Tick ran after SaveGame::LoadSlot

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-11-24, while testing BSX CoSave live on 1.0.0.3732 after `1.0.0.3576` logs showed loads queueing cleanly and then vanishing before `SAVE_LOADED`.
- **Builds:** 1.0.0.3576, 1.0.0.3732 (checked 2026-11-24)
- **IDs:** 37, 41
- **What broke:** During auto-load / initial load, `CoSave` witnessed `SaveGame::LoadSlot` (41) and logged `CoSave: queued local load slot100`, then received `BSX_EVENT_TITLE_SCREEN` from `RootTitle::Tick` (37) about 8 ms later. CoSave's title handler unconditionally cleared `queued_`, discarding the load token before `ReadFiles` and `SAVE_LOADED` arrived.
- **Root cause:** `RootTitle::Tick` (37) continues ticking for at least one frame after `SaveGame::LoadSlot` (41) begins tearing down the title menu to start the load, so `BSX_EVENT_TITLE_SCREEN` overlaps an in-flight initial load rather than only firing when returning to the title screen from a loaded world.
- **Fix or workaround:** `CoSave` now treats `BSX_EVENT_TITLE_SCREEN` as a reset only when a session or slot is already established (`active_`, `world_`, or `saved_generation_`); a queued cold load is preserved (`bsx/src/cosave.cpp`). Live runs on 1.0.0.3732 now complete `queued local load slot100` -> `read slot100` and restore Fight Tally's per-save counts.
- **Check that catches it now:** `bsx_cosave_tests` (`bsx/tests/test_cosave.cpp`: `BSX_EVENT_TITLE_SCREEN` while a load is queued) and live `tools/bsx-lab.ps1 -LogDriven` runs on 1.0.0.3732.
- **Lessons:** Title-screen ticks can trail the load call they triggered. Distinguish returning from an established world from cold-boot title ticks overlapping a freshly queued load.

Offline follow-up on 2026-12-12 found a second reset during plugin startup. A shared PENDING retry cleared one owner's restored data while a second owner was still loading. CoSave now records each registration's reset token. `bsx_cosave` checks both owners across several frames.

The same startup review found two dispatch timing errors. `defer` skipped a loading plugin, and worker calls to `unsubscribe` or hotkey removal could return while a callback was inside `unsubscribe`. The loader now holds the queue from the first blocked call and counts all callbacks for an external removal. `bsx_dispatch` covers successful and failed plugin loads and both removal paths.

### PF-069: After-call thunks clobbered LTCG caller-reused volatile registers

- **Status:** fixed
- **Kind:** hook
- **Reported:** 2026-11-24, during the first in-game test of `wind_result` (`after = true` `cdal.rule`) on 1.0.0.3732: the game crashed within 0.2 s at `exe+0x41471B0` (`Weather::GetRainIntensity`) reading `0xFFFFFFFFFFFFFFFF`.
- **Builds:** 1.0.0.3732 (checked 2026-11-24; applies to all builds)
- **IDs:** 141, 142, 143
- **What broke:** Installing `wind_result` on `Weather::GetDustIntensity` (143), even paused (`enabled = false`), crashed immediately on the `FRAME` thread at the entry of `Weather::GetRainIntensity` (141, `mov rdx, [rcx+0x60]`).
- **Root cause:** `CrimsonDesert.exe` is built with MSVC LTCG: at caller `exe+0x004E5800..0x004E5822`, the compiler kept `WeatherState*` in `r11` and `rcx`, called `Weather::GetDustIntensity` (143) (a small leaf getter that never writes `rcx` or `r11`) and then immediately called `Weather::GetRainIntensity` (141) without reloading `rcx` and `Weather::GetSnowIntensity` (142) after `mov rcx, r11`. `build_after_thunk` (`bsx/lua/rules.cpp`) saved `rax`/`xmm0` across `bsx_rules_after_return` and `rcx..r9`/`xmm0..3` for `after_entry`, but left `bsx_rules_copy_stack`, `bsx_rules_after_entry`, and `bsx_rules_after_return` free to clobber caller-reused volatile registers (`rax`, `rcx`, `rdx`, `r8`–`r11`, `xmm1`–`xmm5`, `rflags`).
- **Fix or workaround:** `build_after_thunk` now preserves `rax`, `r10`, `r11`, `xmm4`, `xmm5` across `bsx_rules_copy_stack`/`bsx_rules_after_entry`, invokes `*next_slot` indirectly via `[rsp+ex_target]`, and preserves post-call `rcx`, `rdx`, `r8`–`r11`, `xmm1`–`xmm5`, and `rflags` around `bsx_rules_after_return` (`after_thunk_size = 768`, `after_marker_ready = 165`). Verified live on 1.0.0.3732 both paused and active (`matching returns > 0`).
- **Check that catches it now:** `bsx_lua_tests` (`bsx/lua/tests/rules_tests.inc` LTCG volatile-register and flag preservation probe) and live `cdal.rule` `after = true` runs on 1.0.0.3732.
- **Lessons:** Never assume a Windows x64 callee obeys standard caller-clobber ABI under whole-program LTCG; any wrapper/after-thunk that calls C++ helpers after a game callee returns must preserve every volatile register and flag the callee itself may have left intact.

### PF-070: Co-save opened the native save pair after Partition 1 on a brand-new empty slot

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-11-25, during manual playtesting on 1.0.0.3732 when saving to a previously empty slot (`CoSave: native observation refused: native save pair unavailable or busy`).
- **Builds:** 1.0.0.3732 (applies to all multi-partition builds)
- **IDs:** 365, 368, 379
- **What broke:** While writing Partition 1 of a save (`SaveDataFileHandler::WriteSlot`, 368) inside `SaveCatalogue::WriteSlot` (365), `SaveDataFileHandler::WriteSlot_AfterPublishMove` (379) called `CoSave::publish()`, which immediately tried to open both native files (`lobby.save` and `save.save`) via `cosave::Pair::open()`. On a brand-new empty slot Partition 2 had not written the second file yet, so `Pair::open` threw and marked `transaction->failed = true` for the whole save.
- **Root cause:** Opening and fingerprinting the `lobby.save` / `save.save` pair inside `publish()` assumes both files already exist after Partition 1, which only holds when overwriting an existing slot, and also holds read handles open while Partition 2 publishes.
- **Fix or workaround:** `CoSave::publish()` now only captures/reuses the plugin snapshot blobs and defers `cosave::Pair::open()` until `CoSave::finish()`, once `SaveCatalogue::WriteSlot` has finished both partitions cleanly (`bsx/src/cosave.cpp`).
- **Check that catches it now:** `bsx_cosave_tests` (`bsx/tests/test_cosave.cpp` two-partition brand-new empty-slot regression test).
- **Lessons:** Multi-partition transactions do not have a complete file pair until the outer catalogue write finishes; capture state at publish time and verify the file pair only on transaction commit.

Offline follow-up on 2026-12-12 showed that late registration could restore `.prev` after a resave. The loader still used the original fingerprint. Committing a co-save now advances the active slot's fingerprint under the same load token, and late reads select that fingerprint in worker order. `bsx_cosave` changes the native bytes, saves to another account, and checks the first save of a new game and a write finishing after reset.

### PF-071: Manual inventory equip and unequip did not emit equip events on 1.0.0.3732

- **Status:** investigating
- **Kind:** hook
- **Reported:** 2026-11-25, during a manual playtest on 1.0.0.3732 with `BSX` + `BSX.Lua` active.
- **Builds:** 1.0.0.3732, 1.0.0.3840, 1.0.0.3850, 1.0.0.3999 (worked on 1.0.0.3460)
- **IDs:** 34, 35, 187, 188, 5760, 6139
- **What broke:** Manually unequipping and re-equipping gear from the in-game inventory screen succeeded in-game, and `game.equipment_snapshot()` + `game.equipment.unequip` / `equip` worked on 1.0.0.3732, yet all four event streams (`EQUIP`, `UNEQUIP`, `EQUIP_APPLIED`, `UNEQUIP_APPLIED`) stayed at 0 events in Lua callbacks.
- **Root cause:** Offline disassembly on 1.0.0.3840 confirmed that `TrocTrEquipItemAck::Receive` (`5760`) calls `ClientEquipSlotActorComponent::EquipAck` (`6139`), which reconciles `[component+0xA0]` slot storage directly via the slot-copy helper (`AckSlotCopy`) instead of calling `CommonEquipSlotActorComponent::InsertSlot` (`187`), whose sole direct caller is slot 13's helper (`0x23C3750`).
- **Fix or workaround:** `bsx/src/completion.cpp` now also hooks `ClientEquipSlotActorComponent::EquipAck` (`6139`) and runs `CompletionState::apply_slot_diff` across `[storage]` before/after the ack (skipping tags already handled by `187`/`188` inside the same call). Automated lab testing on `1.0.0.3840` (`2026-11-28`) verified clean hook installation (`exe+0xB0D000`), and hand-played verification on `1.0.0.3999` (`2026-12-10`, `bsx/STATUS.md`) confirmed live `UNEQUIP_APPLIED` (`tag=22`) and `EQUIP_APPLIED` (`tag=0`) delivery (`smoke` passed 12/12 checks). Request-side `EQUIP` / `UNEQUIP` (`34` / `35`) still recorded `0` on manual UI equip/unequip on `1.0.0.3850` (`2026-11-30`) and remain under investigation for manual inventory UI callers; use `EQUIP_APPLIED` / `UNEQUIP_APPLIED` (or poll `game.equipment_snapshot()` on older builds without `6139`).
- **Check that catches it now:** `bsx_completion_tests` (`bsx/tests/test_completion.cpp` `apply_slot_diff` batch reconciliation test) and the live `1.0.0.3999` `smoke` pass for `EQUIP_APPLIED` / `UNEQUIP_APPLIED`; manual UI request-path trace for `EQUIP` / `UNEQUIP` (`34` / `35`) remains pending.
- **Lessons:** Confirming that programmatic `game.equipment` calls work does not prove manual UI interactions still hit the same hooked request/slot paths across 2.05 patches.

### PF-072: Game build 1.0.0.3840 broke 869 signatures and grew vtables under slot signatures

- **Status:** fixed
- **Kind:** layout
- **Reported:** 2026-11-26, by patch day for game 2.06.00 (Steam build 26949954).
- **Builds:** 1.0.0.3840, 1.0.0.3850 (worked on 1.0.0.3732)
- **IDs:** 1015, 1077, 3358, 3365, 4981, 4982, 5039, 5168, 5259, 5260, 5282
- **What broke:** 869 of the 4,899 values 1.0.0.3732 had found nothing on 1.0.0.3840, and 630 more resolved only because a second signature still matched. Many classes gained virtual functions, so their vtables grew (pa::CommonGimmickActorComponent from 282 to 330 slots, pa::ClientGimmickActorComponent from 278 to 287), and every later slot moved. Slot signatures (`rtti ... ptr 0x..`) kept the old slot number: 5168's led onto the `mov al, 1; ret` stub at 0x3B8F80 that 5282 also uses, and 1015's, with an `expect` on its prologue, led onto a new near copy in slot 14 that returns an index instead of a bool. 3365, 4981, 4982, 5259 and 5260 each moved one or two slots, and 5039's virtual call went from +0x3C0 to +0x3C8. Struct fields moved too (5168's function reads +0x295 instead of +0x28D).
- **Root cause:** A slot signature names a position in the vtable, not the function, so it follows whatever the patch put there. An `expect` on a prologue that sibling functions share doesn't tell them apart.
- **Fix or workaround:** On the 1.0.0.3840 pull request and follow-up sweeps (`patch-analyze`, Auto-Repair AI, diff-query), 1.0.0.3840 reached 4,763 of 4,763 found (`0` under review), leaving the 6 shifted slot signatures (`3365, 4981, 4982, 5168, 5259, 5260`) multi-matching on 1.0.0.3732 and hundreds of active `rtti ... ptr` signatures unguarded or weakly guarded. Fixed on 2026-12-04: added distinctive masked `expect` guards to all 6 multi-match IDs plus `1077` and `3358` so every one resolves uniquely across `1.0.0.3663`, `1.0.0.3732`, `1.0.0.3840`, and `1.0.0.3850`; ran `cdal migrate-signatures` across all dumps (`11` moved, `1` fallback written); hardened every active `rtti ... ptr` signature (`469` unguarded, `122` weak/short expects, `40` shared stubs, `140` `E9` thunks, and `9` dual-prologue splits leaving `0` unguarded non-retired `rtti ... ptr` signatures in the database); and appended `392` unique slot-independent prologue/body fallback signatures verified across `1.0.0.3732`, `1.0.0.3840`, and `1.0.0.3850` using both Python `validate --image` and native `cdal-resolve`.
- **Check that catches it now:** validate's same-address check ([PF-009](#pf-009-two-ids-resolved-to-the-same-address)), the value audit's stub and corroboration checks ([The value audit](../maintainers/MAINTAINING.md#the-value-audit)), and `test_no_unguarded_rtti_slot_signatures` in `python/tests/test_signature_guards.py` refusing any unguarded `rtti ... ptr` signature.
- **Lessons:** When a class's vtable changes size, check every slot ID of that class: line the old and new slot lists up by their code, as [PF-012](#pf-012-vtable-slots-shifted-by-one) did for one slot. Always pair `rtti ... ptr` with a distinctive masked `expect` (or `find_in_func`) that rejects sibling slots in the same vtable, and carry a unique slot-independent fallback signature when one exists.

### PF-073: Patch day took hours, showed nothing, and lost a stopped run's files

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-26, by the maintainer watching patch day for 1.0.0.3840.
- **Builds:** 1.0.0.3840
- **IDs:** none
- **What broke:** The resolve was on course for about 85 minutes and the repair suggestions ran for more than 45 minutes without a line of output, so patch day looked stuck. The game showed "not responding" for minutes on its first start after the patch. When validate stopped the run, the patch watch's hourly `-Check` an hour later reused patch day's worktree and removed the build file and report the run had kept.
- **Root cause:** Every byte pattern that no longer matched, every `str` signature and every `rtti` signature scanned the whole 327 MB exe again; on a patch that breaks hundreds of signatures that adds up. Python buffers its output when it goes to a pipe or a file. `-Check` and a full run shared one worktree. The game rebuilds its shaders on the first start after a patch.
- **Fix or workaround:** `cdal resolve` and `cdal suggest` index the code, the RTTI data and the strings once (1:40 and 6 minutes on 1.0.0.3840, with the same results); patch day (now `cdal patch-day`) runs Python unbuffered, opens a progress window with the whole patch's checklist and live output, watches the game window while it waits, gives `-Check` its own worktree, and keeps a failed run's worktree under its own name instead of leaving it where the next run removes it ([After a game patch](../maintainers/MAINTAINING.md#after-a-game-patch-one-command)).
- **Check that catches it now:** `python/tests/test_scan.py` compares the indexed, worker and plain resolves; `python/tests/test_patch_day.py` checks the hang watch, the lock and the progress files.
- **Lessons:** Time patch day on a big patch, not only on a quiet one. A long step must show progress where the maintainer looks, or it will be stopped as stuck.

### PF-074: Game build 1.0.0.3840 changed the definition table and row layout

- **Status:** fixed
- **Kind:** layout
- **Reported:** 2026-11-27, while repairing the Tier-0 IDs of game 2.06.00 by hand.
- **Builds:** 1.0.0.3840 (worked on 1.0.0.3732)
- **IDs:** 52, 65, 92, 94, 95, 96, 450, 452, 457, 3397, 3398, 3871, 3877, 5689, 5690, 6137
- **What broke:** Every definition table changed shape at once. The manager vtables shrank from 14 to 13 slots (the last slot, a row-to-string helper, went; slots 0 to 12 kept their places). The table's u32 row count moved from +0x28 to +0x20 and its entry array from +0x20 to +0x18, and each entry grew from 0x18 to 0x30 bytes, with the row pointer at entry +0x20 (was +0x08), an expiry at +0x28 and the internal name pointer at entry +0x08. Rows lost their 8-byte `_stringKey`: the u32 `_key` is now at row +0, a new u32 `_staticInfoIndex` at +4, and the fields after them moved down by 2 to 8 bytes (ItemInfo `_maxEndurance` +0xE to +0xA, StoreInfo by 2 to 8, SubLevelInfo `_maxLevel` +0x28 to +0x24, CraftToolGroupInfo `_ignoreReduceMaterialCountBuff` +0xB to +0x9; `MultiChangeInfo`, `DyeColorGroupInfo` and `PartPrefabDyeTexturePalleteInfo` shifted similarly). The u16* row lookups (ItemInfo, StoreInfo and BuffInfo `GetByRow`) are gone: callers pass the manager in RCX and the ordinal by value in EDX to a per-table lookup that returns null, and fall back to the empty row themselves. 870-odd signatures broke with it, and the repair queue's guesses were wrong for several offsets (3871 0xB0, 1627 0x48, 3826 0x48, 3834 0x37). Stack Limits and Pet Body Toggle also requested the old flat cache directly.
- **Root cause:** A game change to the shared definition-table template, so every table and every row type moved together. Manifest compatibility does not change a script’s direct offset lookup.
- **Fix or workaround:** Added ID `6137` (`DefinitionEntry::InternalName` = `0x8` on `1.0.0.3840`), updated `5689`/`5690`/`452` (`0x18`/`0x20`/`0x0`) on `1.0.0.3840` with `0x30`-scaling `expect` guards, and updated BSX Lua (`RowShape` / `DefTableShape` across `read_helpers.inc`, `modules.cpp`, `host.cpp`, `cdal_adapter.cpp`, plus `bsx_events.missing_required` and `bsx_lua_tools.missing_ids`) to handle all three definition-table shapes and the shifted `2.06` row layouts. `cdal_adapter.cpp` also resolves loaded `ItemInfo` rows directly through `ItemInfoManager` (optional `95` fallback) and uses `1078` + `816` when `260` is absent. Automated live verification passed on `1.0.0.3840` (`2026-11-28`); hand-played checks remain tracked in `bsx/STATUS.md`. Keep these examples off when the flat cache is unavailable and explain the required layout.
- **Check that catches it now:** A 2026-12-12 review corrected the nonexistent replacement name in 457. `test_catalog_replacement_names_match_their_numbers` checks the link to `DefinitionEntry::InternalName` (6137) and the other qualified replacement names. DefinitionTable::RowEntries (5689) and DefinitionEntry::Row (5690) pin the 0x18-byte entry size in their signature, so they stopped resolving instead of giving a value BSX would misuse; the audit's vtable slot count and layout checks flagged the managers and readers. Since Patch Day v2.2, `cdal suggest` places a function whose `str` signature's `_stringKey` string is gone through another string only that function used (`str-sibling`), and a code site whose struct offsets moved through its instructions with the displacements masked (`masked`), both only when exactly one place fits. On 1.0.0.3840 that placed 38 readers whose rows lost `_stringKey` (they read `_staticInfoIndex` in its place); their descriptions say which field offsets the new code no longer reads, and `BankInfo::ReadBinary` (4166), which a Nexus mod uses, stays quarantined until its new offsets are checked. The example fixtures cover legacy layout refusal.
- **Lessons:** When one row type's offsets move by the same amount, read every reader: the field failure messages (`<Class>의 _<field>를 읽어들이는데 실패했다.`) give each offset directly on both builds. A value that is right can still be wrong for a consumer that hardcodes a size next to it: hold it until the consumer reads that size too.

### PF-075: Offset signatures that read without checking the instruction

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-11-27, while repairing the Tier-0 IDs of game 2.06.00.
- **Builds:** 1.0.0.3840; 1046 also on 1.0.0.3392 to 1.0.0.3576
- **IDs:** 740, 1046, 1627, 3871
- **What broke:** Signatures that walk a fixed byte distance and then read or call with no check in between kept matching after the code moved, and gave garbage: 3871's string signature read 0xB0 and 1627's byte signature read 0x48 on 1.0.0.3840, and 740's and 1046's function signatures landed off the function. Each disagreed with the ID's other signatures, so the ID failed instead of resolving; 1046's would also have failed a fresh resolve of 1.0.0.3392 to 1.0.0.3576.
- **Root cause:** `add N; read` and `add N; call` trust that the code at that distance is still the instruction it was; nothing in the signature says so.
- **Fix or workaround:** The four signatures now `expect` the instruction (or the entry) they read from, checked on every dump that has a build file. `python/tests/test_signature_guards.py` refuses a new signature whose `read` follows an `add`, `call` or `func_start` without an `expect` or `find_in_func`; the 55 older ones it lists can only leave that list.
- **Check that catches it now:** `python/tests/test_signature_guards.py`.
- **Lessons:** Every `read` after a byte distance needs an `expect` of the instruction it reads ([ID_FINDING.md](../agents/ID_FINDING.md#from-a-candidate-to-an-id)). A repair suggestion's offset is only as good as the instruction it read: check it against the reader's own failure message.

### PF-076: A call through a tail-jump helper was marked changed meaning

- **Status:** fixed
- **Kind:** process
- **Reported:** 2026-11-27, by the maintainer: the status page showed Crimson FastLoad as broken on 1.0.0.3840 while FastLoad 1.1.9 ran fine there.
- **Builds:** 1.0.0.3840 (worked on 1.0.0.3732)
- **IDs:** 74, 461, 1255
- **What broke:** On 1.0.0.3840 the stage transfer at 74 (`Travel::QueueCall6`) calls a helper (0xC28BA0) that restores its frame and tail-jumps to `LoadingManager::QueueRequest` (39), instead of calling QueueRequest directly. The repair marked 74 "changed meaning", so FastLoad's core feature, which lists 74, counted as broken. QueueRequest still sees 74 + 5 as its return address, which is all the ID promises; FastLoad 1.1.9 carried its own signature for it (and for 461 and 1255, whose register or neighbouring code changed) and worked in game.
- **Root cause:** The check for "changed meaning" asked whether the call's own target is still QueueRequest. A tail jump keeps the caller's return address, so the target the code ends up in, and the return address it sees, are what matter for a return-address ID.
- **Fix or workaround:** 74, 461 and 1255 have values on 1.0.0.3840 again (0xC2EC37, 0x735B8C8, 0x730A144), each from new CDAL signatures written from the game's code, checked to match once on 1.0.0.3840 and to match nothing else (or the stored value) on 1.0.0.3663 and 1.0.0.3732. 74's description says the call goes through the helper.
- **Check that catches it now:** A rule in [ID_FINDING.md](../agents/ID_FINDING.md#repairing-an-id-a-patch-broke): follow a helper's tail jump before calling a call site changed. The repair tools don't follow a call target's tail jump, but since Patch Day v2.2 the Auto-Repair AI's gate and `cdal validate --image` refuse a changed-meaning or removed label while one of the ID's signatures still resolves ([PF-077](#pf-077-an-id-labelled-changed-meaning-while-its-signature-still-worked)).
- **Lessons:** When an enrolled mod turns broken on a new build, compare with the mod's own update before classifying its IDs: the author may already have found the new site. A helper the game added between a caller and a function can have other callers too (0x713AAF here), which no existing ID covers.

### PF-077: An ID labelled changed meaning while its signature still worked

- **Status:** fixed
- **Kind:** process
- **Reported:** 2026-11-27, by the maintainer, while FastLoad showed as broken on game 2.06.00.
- **Builds:** 1.0.0.3840
- **IDs:** 74
- **What broke:** 74 `Travel::QueueCall6` was labelled "changed meaning on 1.0.0.3840" (the call now goes through a tail-calling helper), so it counted as gone, while FastLoad's own signature still found 0xC2EC37 and worked through the tail jump. A label is a judgement nothing checked, and an unattended Auto-Repair AI worker could write one too.
- **Root cause:** A "changed meaning" or "removed" reason in `quarantined` was taken as it was written, by a person or by Claude, without checking that the ID's signatures really stopped working on that build.
- **Fix or workaround:** The Auto-Repair AI's gate refuses a changed-meaning or removed label on a batch ID while one of its signatures still resolves on the new image, and `cdal validate --image <exe> [--build <build>]` does the same for a whole build. Claude is told to check every signature with `test-sig` and follow tail jumps before it labels an ID, and to propose the label instead when it isn't sure (`propose-classify`: changed-meaning, removed, held or needs-in-game-check, with a candidate and the disassembly evidence): the ID then stays quarantined and the run's summary lists it in a **Proposed classifications** table.
- **Check that catches it now:** `cdal validate --image`, the Auto-Repair AI gate (`labelled_but_resolving`), `python/tests/test_auto_repair_ai.py` and `python/tests/test_patch_day_v22.py`.
- **Lessons:** Before labelling an ID changed meaning or removed, run every signature it has on the new build, including tail jumps and helpers it now goes through; a label nothing checked can hide a working ID.

### PF-078: SceneObject and StringInfoManager offsets shifted on 1.0.0.3840

- **Status:** fixed
- **Kind:** layout
- **Reported:** 2026-11-28, while validating Native VFX (`bsx/lua/vfx_runtime.cpp`) against game build 1.0.0.3840 after patch-day ID resolution.
- **Builds:** 1.0.0.3840 (worked on 1.0.0.3732)
- **IDs:** 111, 112, 450, 3386, 5689, 5690
- **What broke:** Every Native VFX, 3D raycast, and `weapon_draw` CDAL ID resolved on 1.0.0.3840, yet two hardcoded struct layouts inside `vfx_runtime.cpp` silently shifted: (1) `SceneObject` fields after `+0x110` moved down by `-0x10` bytes (`inherit_pos/rot/scale` `+0x1A4..+0x1A6` -> `+0x194..+0x196`, `world_pos` `+0x1C4..+0x1CC` -> `+0x1B4..+0x1BC`, `_childSceneObjects` ptr/count `+0x230/+0x238` -> `+0x220/+0x228`), causing inheritance writes to corrupt `quat[0]` at `+0x1A4`, world-pos readback to read local transform fields, and socket traversal to miss child nodes; (2) `StringInfoManager` (`ID 111`) adopted the 0x30-byte entry layout (`entries` `+0x20` -> `+0x18`, `count` `+0x28` -> `+0x20`, entry stride `0x18` -> `0x30`, `row_ptr` `entry + 0x08` -> `entry + 0x20`), breaking `game.vfx.catalog()`.
- **Root cause:** `vfx_runtime.cpp` hardcoded 1.0.0.3732 `SceneObject` and `StringInfoManager` member offsets instead of deriving them from verified function IDs or CDAL offset IDs.
- **Fix or workaround:** Added `SceneObjectLayoutPod` (`parse_scene_local_xf_body` / `parse_scene_inherit_helper` from `ID 3386` and its parent-transform helper, plus `_childSceneObjects` owner self-pointer check) and `StringTableLayoutPod` (`parse_string_get_by_row_wrapper` / `parse_string_table_body` from `ID 112`, falling back to `450`/`5689`/`5690` or failing closed) in `bsx/lua/vfx_runtime.{hpp,cpp}`.
- **Check that catches it now:** `bsx_lua_tests` (`m2_vfx_runtime_native_unit` in `bsx/lua/tests/api4_tests.inc`, testing exact 1.0.0.3840 and 1.0.0.3732 byte sequences plus fail-closed rejection).
- **Lessons:** Never hardcode post-header struct member offsets across game patches when a resolved function ID (`ID 3386`, `ID 112`) exposes them directly in machine code; validate derived container pointers with invariant checks such as the owner self-pointer before traversing child arrays.

### PF-079: cdal gen rewrote unchanged generated files with LF on CRLF Windows checkouts

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-29, after patch-day runs on Windows reported noisy whole-file rewrites in `include/cdal/ids.h`, `include/cdal/ids.hpp`, and `docs/reference/` when nothing changed.
- **Builds:** all builds (Windows checkouts with `core.autocrlf=true`)
- **IDs:** none
- **What broke:** Running `cdal gen` rewrote every generated file unconditionally using `\n` line endings even when its logical content matched what was already on disk (checked out with CRLF under `core.autocrlf=true`), creating spurious diffs while `validate --check-generated` passed due to universal-newline text reads.
- **Root cause:** `cmd_gen` in `python/cdal_tools/cli.py` always called `write_text(..., newline="\n")` without checking existing bytes, and `.gitattributes` had no `text eol=lf` rule for generated headers or catalogs.
- **Fix or workaround:** Updated `cmd_gen` to compare exact UTF-8 LF bytes before writing and skip unchanged files, and added `text eol=lf` attributes in `.gitattributes` for all generated headers, Lua ID tables, Studio API catalogs, and markdown/JSON reference files.
- **Check that catches it now:** `python/tests/test_tools.py` (`test_cmd_gen_is_idempotent`) running `cdal gen` twice and verifying unchanged files keep their modification timestamp and skip rewrites.
- **Lessons:** Generated artifacts checked into git need both byte-identical write guards in the generator and explicit `.gitattributes` line-ending rules so Windows and Linux checkouts stay identical byte for byte.

### PF-080: BufferedLog dual-handle writes dropped lines after SEH flushes and bsx-lab missed dated lines

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-30, during the live BSX Lua audit on game build 1.0.0.3840 (`bsx-lua-audit`).
- **Builds:** 1.0.0.3840 (and any Windows build under `BufferedLog`)
- **IDs:** none
- **What broke:** In `b3_mutators` on 1.0.0.3840, `bsx.log(...)` returned `true` for all 84 logged probe lines, yet 4 lines vanished from `bsx.log` whenever a handled SEH exception fired `try_flush()`. Separately, `bsx_lab.py` reported `bsx.log has no startup summary` and `plugin BSX.Lua.dll is not in the startup summary` on valid runs because `LINE` did not match `YYYY-MM-DD ` timestamps. The BSX self-test log reader also rejected the snapshot startup line and delayed save readiness.
- **Root cause:** On Windows, `BufferedLog` opened both a non-append `std::ofstream file_` (`std::ios::trunc`) for normal flushes and a `FILE_APPEND_DATA` `raw_handle_` for `try_flush()`. When `flush_on_exception` triggered `try_flush()`, `raw_handle_` appended `pending_` at EOF and cleared `pending_` while `file_`'s internal write offset stayed behind, causing the next `flush_locked()` to overwrite earlier lines. In `python/cdal_tools/bsx_lab.py`, `LINE` required `HH:MM:SS.mmm` at column 0 and skipped `YYYY-MM-DD HH:MM:SS.mmm` lines. Its list of record types and one-frame deadline lagged the writer and the 120-frame readiness window.
- **Fix or workaround:** Updated `bsx/src/buffered_log.{hpp,cpp}` so all Windows writes (`flush_locked`, critical lines, and `try_flush`) share the single append-only `raw_handle_` (`FILE_APPEND_DATA` after `CREATE_ALWAYS` truncation), and updated `LINE` in `python/cdal_tools/bsx_lab.py` to accept the optional `YYYY-MM-DD ` prefix. Accept snapshot diagnostics, preserve actor and generation checks and allow save delays from 1 through 120 frames.
- **Check that catches it now:** `bsx_log` (`bsx/tests/test_log.cpp`, alternating `write` / `try_flush` / `flush` checks) and `python/tests/test_bsx_lab.py` (`test_dated_timestamps_from_buffered_log`). The Python self-test suite checks both snapshot settings and the readiness boundaries.
- **Lessons:** Never mix a buffered `std::ofstream` with an independent OS `FILE_APPEND_DATA` handle on the same log file; route every write through one append-only handle, and keep log-parser regexes aligned with `BufferedLog`'s timestamp format.

### PF-081: BSX Overlay clipped right-side labels on dropdowns and full-width controls

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-30, from an in-game BSX Overlay screenshot showing mod menus clipping the right-side labels on `Search` and `Category` dropdowns down to `S` and `C`.
- **Builds:** all builds (BSX Overlay DX12 and ReShade paths)
- **IDs:** none
- **What broke:** In `BSX.Overlay.dll`, every mod panel using a searchable or categorized `listbox` clipped the `Search` input label and `Category` dropdown label at the right panel border, and any `combo`, `slider`, `drag_float`, `input_text`, `color`, or `multiline` with a long label or `set_next_width(-1)` could also clip its right-side label past the border.
- **Root cause:** `bsx/overlay/ui.cpp` called `set_next_item_width(-1.0f)` before `Search##lbf_*` and `Category##lbc_*` (and `renderer.cpp`/`reshade.cpp` passed `ImVec2(-1.0f, height)` to `InputTextMultiline`), which in Dear ImGui stretches the widget frame to `GetContentRegionAvail().x - 1` without reserving space for the right-side label. Neither renderer backend clamped right-labeled widget widths against `GetContentRegionAvail().x`.
- **Fix or workaround:** Removed the forced `-1.0f` widths on `ListBox`'s `Search` and `Category` controls in `bsx/overlay/ui.cpp`, switched `multiline` to `ImVec2(0.0f, height)`, and added `fit_labeled_width` (`bsx/overlay/item_width.hpp`) across the DX12 (`bsx/overlay/renderer.cpp`) and ReShade (`bsx/overlay/reshade.cpp`) widget tables while inside the main resizable `"BSX status"` window so right-side labels stay inside the available content width.
- **Check that catches it now:** `bsx_overlay_model` (`bsx/overlay/tests.cpp`, asserting `ListBox` emits no `-1.0f` width before `Search`/`Category`) and `bsx_overlay_interaction` (`bsx/overlay/interaction_tests.cpp`, unit checks on `fit_labeled_width` and headless ImGui rect assertions inside a narrow window).
- **Lessons:** In Dear ImGui, negative item widths (such as `-1.0f`) size only the control frame and never account for right-side labels; reserve `CalcTextSize(label).x + ItemInnerSpacing.x` inside resizable panels whenever a widget has a visible label.

### PF-082: SceneObject untiled local transforms and child scene nodes broke attached VFX gizmos

- **Status:** fixed
- **Kind:** layout
- **Reported:** 2026-11-30, after live testing `spellcraft_enchants`'s 3D Transform Gizmo on `1.0.0.3840`.
- **Builds:** all builds (`1.0.0.2976` through `1.0.0.3840`)
- **IDs:** 3386
- **What broke:** Three related issues surfaced in the `spellcraft_enchants` 3D Gizmo: (1) enabling an attached weapon enchant caused `rt.handle:info()` to report `(0, 0, 0)` and the gizmo vanished; (2) before enabling the layer, the gizmo appeared at a guessed chest height with world axes rather than on the selected socket, so dragging placed the spawned effect somewhere else; (3) closing the BSX Overlay left the gizmo rendered on screen; (4) `vfx_runtime.cpp`'s child `SceneObject` walk (`execute_spawn_native` / socket discovery) passed the `model_comp + 0x130` wrapper instead of the underlying `SceneObject*` and read a guessed `off_local_xf + 0x60` child container instead of `_childSceneObjects` at `+0x118/+0x120`.
- **Root cause:** `SceneObject + 0x198` (`1.0.0.3840`, `+0x1A8` on `1.0.0.3732`, identified via `ID 3386`) is the **untiled local** transform (`Transform44` local to the parent socket, which is `(0, 0, 0)` for attached effects), not the composed world transform. Meanwhile `_childSceneObjects` at `+0x118` holds `WeakRef*` pointers whose referents sit at `*(weak + 8) - 0x28` with parent back-references at `child + 0x80`. Additionally, `gizmo.lua` only gated mouse input (not rendering) on `overlay_open` and dragged offsets in world space without consulting the parent socket's rotation/scale or camera `proj_x`/`proj_y`.
- **Fix or workaround:** Derived `SceneObject::GetWorldTransform`, `GetParentSocketWorldTransform`, and `GetSocketWorldTransform` directly from `ID 3386` (verified on `1.0.0.2976` and `1.0.0.3840`, checked `2026-11-30`), fixed actor root/child `SceneObject` resolution (`+0x118/+0x120` `WeakRef*` traversal with reciprocal `*(child + 0x80)` parent validation), exposed Safe-tier `game.vfx.socket_transform()`, `VfxActiveInfo` `world_valid`/`local_*`/`parent_*` fields, and `game.camera.pose()` `proj_x`/`proj_y`, and updated `bsx/lua/cookbook/spellcraft_enchants/gizmo.lua` to hide when `overlay_open` is false and draw/drag strictly in the resolved socket's world-composed local frame.
- **Check that catches it now:** `bsx_lua_tests` (`m2_vfx_runtime_native_unit` in `bsx/lua/tests/api4_tests.inc` checking `ID 3386` -> `GetWorldTransform` -> `GetParentSocketWorldTransform` -> `GetSocketWorldTransform` byte derivations, plus `bsx/lua/tests/api8_tests.inc` testing `game.vfx.socket_transform`, `handle:info()` world/parent fields, `camera.pose()` `proj_x`/`proj_y`, and `gizmo.lua` closed-overlay & rotated-socket parity). A follow-up found that ReShade never published mouse samples, leaving gizmos at the origin. Both renderers now publish the same pointer fields. The startup tests check button and hover reporting through the registered service with simulated input.
- **Lessons:** Attached `SceneObject` structs store untiled and tiled local transforms side by side (`+0x198` and `+0x1C0` on `1.0.0.3840`); always query world and parent poses through the derived `SceneObject` getters on the `FRAME` thread rather than reading struct transform fields directly, and keep `WeakRef*` elements distinct from raw `SceneObject*` pointers during hierarchy walks.

### PF-083: Player Toolkit truncated the item catalog at 1500 items and used a 25 ms-capped search

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-30, after searching `player_toolkit` in game for `"Small bag"` and `"Pouch"` returned nothing while the catalog stopped at `Catalog ready: 1500 item(s)`.
- **Builds:** all builds (`BSX.Lua.UI/5` with `player_toolkit`)
- **IDs:** 92, 93, 94, 267, 268, 269, 270, 272, 450, 452, 4699, 5689, 5690, 6137
- **What broke:** In `bsx/lua/examples/player_toolkit/main.lua`, the **Item Catalog** stopped indexing after 1,500 items (about 115 KiB), hiding every loaded item at higher row ordinals and hiding categories that only appear past row 1,500. In addition, the built-in `listbox` `Search` / `Category` controls only filtered those 1,500 items, while the separate `Search Item` box ran `game.items.search()` (whose C++ scan stops after 25 ms and matches only a single contiguous substring) across multiple frames without multi-token matching. The toolkit, Gameplay Tweaks and Auto-Eat could reuse a slot after its stack disappeared. Heal examples also mixed requests with results.
- **Root cause:** `player_toolkit` stored the catalog directly in the UI `listbox` payload and applied `BSX.Lua.UI/5`'s per-widget transport limits (`BSX_LUA_UI_V5_MAX_LIST_ITEMS = 2048` / `BSX_LUA_UI_V5_MAX_LIST_BYTES = 128 KiB`) as a cap on catalog indexing itself, instead of indexing the full table in Lua and paginating the displayed listbox slice. Slot coordinates and display selection outlived their inventory snapshot. A queued stat request was treated like a measured change.
- **Fix or workaround:** Updated `bsx/lua/examples/player_toolkit/main.lua` to index all loaded `ItemInfoManager` rows across frames into compact Lua parallel arrays with no 1,500-item cutoff, paginate the `Item Catalog` listbox in 200-item pages (`< Prev` / `Next >`), replace the duplicate built-in listbox search/category filter with one live multi-token `Search Item` filter (`Clear`) and a full-catalog `Browse Categories` picker (`< Cat` / `Cat >` / `All Cats` + `Categories` listbox), and raise `My Bag` reads from 512 to 4096 slots. Match the selected stack against a fresh snapshot and use that count. Cancel on uncertain identity. Keep the hotkey diagnostic read-only and report queued healing separately. Clear the stack choice on catalog entry, refresh or manual row input, even if the row number stays the same.
- **Check that catches it now:** `bsx_lua_examples` (`toolkit-large-catalog` in `bsx/lua/tests/examples_more_tests.inc`), indexing a 2,600-item catalog and verifying pagination, multi-token search (`"small bag"`, `"pouch"`) past row 2048, and full-catalog category filtering. The action example tests replace selected stacks, fail reads and check both healing paths. They also switch views and retype a row shared by two stacks.
- **Lessons:** Keep UI widget transport caps (2048 items / 128 KiB per `BSX.Lua.UI/5` listbox) separate from in-memory catalog indexing: store the complete definition catalog in compact Lua arrays, filter across the whole dataset, and paginate only the visible listbox slice.

### PF-084: Game build 1.0.0.3850 dropped held quarantines and hid a constant store

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-30, while checking the Wave 2 repairs of 1.0.0.3850 and the BSX Lua byte check on its build pull request.
- **Builds:** 1.0.0.3850 (the holds were made on 1.0.0.3840)
- **IDs:** 53, 1362, 3389, 3391, 3392, 3394, 5684
- **What broke:** Two things. (1) On 1.0.0.3840 a maintainer held six `GetByRow` IDs in `quarantined` ("held: ... a maintainer must pick which shape this ID keeps"; the `const u16*` lookups became by-value workers, [PF-006](#pf-006-table-lookups-changed-their-calling-convention), [PF-074](#pf-074-game-build-1003840-changed-the-definition-table-and-row-layout)). The 1.0.0.3850 build file had no value and no record for any of them, so they counted as "not found", `cdal.dll` would scan for them again, and neither the repair queue nor the Auto-Repair AI saw them. (2) The BSX Lua example `infinite_items_exact` stopped matching: `ItemValue::AdjustAmountStore` (1362) still lands on `mov [rbx+0x10],rdx` (0xDED9B00), but the `mov dword [r11],0` two instructions on is now the protector's `mov ebx,0xCEB2DBE4; add ebx,[rip+disp32]; mov [r11],ebx`, which still writes zero (the data word is 0x314D241C), and the example's `expect` covered those bytes. Patch day's own repair of 1362 stored a signature with that hidden constant unmasked (`... BB E4 DB B2 CE`).
- **Root cause:** `_write_build` carried forward only the quarantines labelled changed meaning or removed (`sourcedb.carried_unavailable`), not those labelled held. The example checked 7 bytes more than its hook displaces and its `jump = 7` skips.
- **Fix or workaround:** `sourcedb.carried_held` carries a quarantine labelled held into the next build's `quarantined`, word for word, while the ID has no value there; the six holds are back on 1.0.0.3850. `infinite_items_exact`'s `expect` is now the 7 displaced bytes (unique on 1.0.0.3732, 1.0.0.3840 and 1.0.0.3850), and 1362's 1.0.0.3850 signature masks the hidden constant and its data address. Follow-up (2026-12-04): all six held IDs were resolved or classified on 1.0.0.3840 and 1.0.0.3850 (53, 3389, 3391 and 3394 resolve to their `const u16*` adapter wrappers; 3392 and 5684 are `changed-meaning`).
- **Check that catches it now:** `cdal validate` (`sourcedb.dropped_decisions`) fails a build that has no value and no record for an ID the build before it records as changed meaning, removed or held (`test_validate_refuses_a_build_that_drops_a_maintainers_decision`, `test_a_new_build_carries_a_held_quarantine_forward`); `cdal lua-bytes` on patch day flagged the example; `bsx_lua_tests` runs the example on the 1.0.0.3850 byte form (`protected_tail`).
- **Lessons:** A maintainer's label on a quarantine is a decision: carry it forward the same way whatever it says. An `expect` should cover only the bytes the rule depends on (what the hook displaces, up to the `jump`), since the protector rewrites constants in neighbouring instructions between builds. A signature must mask the protector's hidden constants (`mov r32, imm32` followed by `add`/`sub`/`xor r32, [rip+disp32]`).

### PF-085: Weapon VFX presets used +Y, ignored equipped mesh parts, and shared Drawn/Sheathed sockets

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-30, after live testing `spellcraft_enchants` showed `Mid Blade` / `Tip` missing the sword, equipped weapon sub-models absent from the socket picker, and sheathed weapon VFX staying attached to the character's empty hand (`Bip_Weapon_R`).
- **Builds:** all builds (`BSX.Lua` `game.vfx` v2 with `spellcraft_enchants`)
- **IDs:** 3386, 5433
- **What broke:** Three issues combined on weapon enchant attachments: (1) `spellcraft_enchants` stored only one socket/transform per layer and defaulted to the hand socket `Bip_Weapon_R`, so enabling `When Sheathed` left the effect attached to the empty hand while the weapon moved to the back/hip; (2) `Blade Base` / `Mid Blade` / `Tip` hardcoded `(0, +0.35, 0)` / `(0, +0.70, 0)` along `+Y`, whereas native weapon attachment (`MainWeapon_Sword_R_Socket` on `1.0.0.2976` and `1.0.0.3576`) runs along `-Z` and weapon length varies by weapon; (3) `vfx_runtime.cpp` capped hierarchy traversal at 64 nodes / 512 socket IDs and did not expose `MeshSet` equipped part `SceneObject`s (`model_comp + 0x130 -> *0 -> +0x08 -> +0xB0`, `node + 0x38` when `node + 0x93 == 0`). Spellcraft could roll twice for one hit, trigger inactive layers and truncate selected paths. Projectile misses kept running after the visual effect ended.
- **Root cause:** `Bip_Weapon_R` is a character hand bone rather than the weapon mesh itself; additionally, `MeshSet` entries (`assembly + 0x58`) store a part slot key at `entry + 0` rather than an `IndexedStringA` ID (the real ASCII part name lives at `*(node + 0x40)` (`const char*` + length) alongside `requested_socket` (`+0x4C`), `bag_socket` (`+0x54`), and `primary` (`+0x88`)), so `seh_lookup_indexed_string_direct` / `IndexedStringA::Intern` on `entry.key` dropped `part:` entries in `vfx_runtime.cpp` and forced `spellcraft_enchants` to fall back to `Bip_Weapon_R`. Two event handlers rolled independently. Kill effects skipped activation checks. Pickers returned display labels and projectiles lacked an expiry check.
- **Fix or workaround:** Updated `bsx/lua/vfx_runtime.{hpp,cpp}` (`1.0.0.3840`, checked `2026-11-30`) to resolve `AppearanceComponent + 0xD8`/`0xA0` validated by `*(assembly + 0x50) == comp_weak`, read real part names from `*(node + 0x40)`, expose dynamic live weapon aliases (`MainWeapon`, `SubWeapon`, and `RangedWeapon` under the `part:` prefix, with primary melee names outscoring daggers on ties, plus concrete `part:<PartName>` and `/<SubSocket>` entries), attach via `part_weak_ref` (`bone_id == 0` in `ID 5433`), and auto-stop stale alias effects when equipped weapons swap; updated `bsx/lua/cookbook/spellcraft_enchants/` (`presets.lua`, `main.lua`, `gizmo.lua`, `ui_studio.lua`) to default `Separate Sheathed Slot` off (`false`, opt-in when different drawn/sheathed transforms are wanted) on the live `MainWeapon` mesh alias, scope `FX_Trail_*` auto-detection strictly to matching `part:` sub-sockets, add `Slow-Mo Edit` (`0.1x` while overlay open), and enlarge/filter/sort the Socket & Mesh Picker with hover tooltips trimmed above `54` chars in `bsx/overlay/ui.cpp`. Use a single hit event, check activation per layer, retain full paths and bound projectile lifetimes. Bind recipe controls explicitly and handle missing approval. After removing previous bindings, check Changes approval before binding any saved Spellcraft layer hotkey.
- **Check that catches it now:** `bsx_lua_tests` (`m2_vfx_runtime_native_unit` in `bsx/lua/tests/api4_tests.inc` testing `parse_part_socket_spec`, `parse_part_alias_name`, and `classify_weapon_part_alias`, plus `bsx/lua/tests/api8_tests.inc` verifying live `MainWeapon` mesh alias Drawn/Sheathed binding, isolated `FX_Trail_*` fallback, and `-Z` blade preset offsets). The effect example tests cover paired hit events, inactive kills, guard timing, picker paths, recipe controls and projectile expiry. They verify a saved chord cannot toggle a layer or mark its data for saving while approval is absent.
- **Lessons:** Character hand bones (`Bip_Weapon_R`) do not move with the sword when sheathed and do not share every weapon's blade axis; always resolve equipped weapon `SceneObject`s through `*(node + 0x40)` (the live `MainWeapon` mesh alias or concrete `part:<PartName>`) so VFX stay attached to the actual weapon mesh whether drawn or sheathed.

### PF-086: Pausing or disabling mods leaked gameplay overrides and weapon anim speed

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-11-30, after live testing `BSX Overlay` **All Off** (`:pause-all`) showed attack speed, action speed, movement speed, and damage overrides staying active even after every Lua script was paused.
- **Builds:** all builds (`BSX.Lua` with `BSX Overlay` / `combat_overhaul_kit`)
- **IDs:** 293, 1602, 5915
- **What broke:** Four bugs combined when turning mods off or unloading them: (1) `:pause` / `:pause-all` in `bsx/lua/console.cpp` only toggled `s->paused` and left all `gameplay_tweaks`, `game_hooks`, `stat_bonus_tweaks`, data-table tweaks, `policies`, `clock_owner`, `vfx_handles`, `ui_draws`, `audio`, weather/DoF/part-visibility overrides, and `input_capture` active; (2) ~30 Lua setters in `bsx/lua/modules.cpp` (`set_speed`, `set_damage_dealt`, `set_time_scale`, `set_fov`, etc.) called native `requirements` directly and bypassed `Runtime::gameplay_tweaks` tracking; (3) `cleanup_gameplay_tweaks()` reverts keys alphabetically (`action_speed_scale` before `attack_speed_scale`), so `set_action_speed_scale(1.0)` saw `attack_speed_scale > 1.0` and skipped resetting player animation ease speed while `set_attack_speed_scale(1.0)` never cleared `last_player_attack_ms` or called `seh_write_player_anim_speed(1.0f, 0.05f)`; (4) `combat_overhaul_kit/main.lua` slider callbacks did not set `stats.applied_changes = true`, skipping `restore_vanilla()` in `on_unload()`. Quick Freeze could also persist across the title screen, and waypoints, bookmarks and combat totals survived the state they described.
- **Root cause:** Pausing a script was treated as only muting Lua callbacks instead of suspending every active game override owned by that script, while untracked direct setters and non-commutative anim-ease resets left modified native state behind. The scripts cleared ownership before reset succeeded or reused cached selections, totals and records from earlier reads.
- **Fix or workaround:** Added `Runtime::set_script_paused()` in `bsx/lua/host.cpp` (invoked by `:pause`, `:resume`, `:pause-all`, and `:resume-all` in `bsx/lua/console.cpp`) plus `PolicySlot::suspend()`/`resume()` in `bsx/lua/policies.hpp` so pausing reverts every override owned by paused scripts to vanilla (or the remaining highest-priority active script) while preserving `*_originals` for resume; routed all stateful Lua setters in `bsx/lua/modules.cpp` through per-script tracked helpers; fixed `set_attack_speed_scale(1.0f)` in `bsx/lua/cdal_adapter.cpp` to clear `last_player_attack_ms` and reset `seh_write_player_anim_speed(1.0f, 0.05f)` when `action_speed_scale == 1.0f`; updated `bsx/lua/examples/combat_overhaul_kit/main.lua` to mark `stats.applied_changes = true` on slider edits and restore vanilla unconditionally on unload. Keep freeze ownership until release succeeds. Reset save and fight state before reuse. Check writes and selections and restore camera settings after self-tests. On load requests reset World Controller readiness and zoom. Keep temporary waypoints until the slot changes or the player returns to the title.
- **Check that catches it now:** `bsx_lua_tests` (`pause_reverts_all_game_state` inside `console` in `bsx/lua/tests/console_tests.inc`), verifying single-script and `:pause-all` / `:resume-all` reversion across combat, movement, camera FOV/DoF, weather, stats, `tweaks.json`, hooks, VFX, HUD draws, and policies. The state example tests simulate transitions, unavailable setters, empty saves and failed writes. They also check a rejected zoom edit after travel within one save.
- **Lessons:** Every stateful Lua setter must register per-script ownership in a pause-aware reconciler, and multi-control cleanup order must never matter (`set_attack_speed_scale(1.0)` and `set_action_speed_scale(1.0)` must both complete the shared animation speed reset regardless of which reverts first).

### PF-087: WeatherState override flag froze clouds, BSX CoSave INI mismatch re-prompted approval, and watchdog/filesystem stalls hit live mods

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-11-30, after live in-game testing on `1.0.0.3850` across Weather presets, CoSave approval, slider saves, `dps_meter`, `resume_anywhere`, and `spellcraft_enchants`.
- **Builds:** all builds (`1.0.0.3850` verified live; `1.0.0.2976` through `1.0.0.3850`)
- **IDs:** none
- **What broke:** Five live defects surfaced during playtesting: (1) forcing `[ws + 0x31] = 1` on rain/storm weather overrides kept clear sunny skies and skipped overcast cloud updates; (2) scripts using `bsx.save` re-triggered startup consent every launch because `BSX.Lua` checked `BSX.Lua.dll.ini` (`api.config_int`) instead of `BSX/bsx.ini` (`[BSX] CoSave=1`) or live `BSX_COSAVE_SERVICE`; (3) dragging HUD sliders rapidly crashed `auto_potion_lifesaver` in `MoveFileExW` sharing violations / watchdog budget exhaustion inside `config.save`, while `dps_meter` tripped the 250 ms Lua watchdog inside native aggro/buff/faction reads (`poll_candidates`) and displayed red plates on passive sea turtles and opened chests; (4) `resume_anywhere` ignored saved disk coordinates whenever CoSave was empty for the active slot; (5) `spellcraft_enchants` Wwise `PostEvent` failed with returned `0` / no emitter object on arbitrary UI events.
- **Root cause:** Disassembly on `1.0.0.3850` (`WeatherController::Tick`, `WeatherState::Update`, GPU weather packer) showed `[ws + 0x31] != 0` bypasses `WeatherState::Update` and `WeatherSimulator`, freezing sky/cloud state while only `RainBase` updated, and showed extended `Climate` fields sitting at fixed negative offsets from `RainBase` (`0x170`) across both `base_clim` (`ws + 0x68 -> +0x70`) and active `clim`. Meanwhile `BSX.Lua`'s CoSave gate read the plugin's own INI (`api.config_int`) rather than `BSX/bsx.ini`, synchronous `config.save()` + native actor queries charged the Lua watchdog and raced `MoveFileExW` without backoff, `dps_meter` treated untargeted/non-allied wildlife and gimmick chests with valid HP structs as targets, and `resume_anywhere` short-circuited on empty CoSave instead of comparing timestamps / falling back to disk.
- **Fix or workaround:** Stopped setting `ws + 0x31` in `bsx/lua/cdal_adapter.cpp` and wrote extended `Climate` fields (`_precipitation`, `_humidity`, `_cloudiness`, `_windSpeed`, `_puddleRate`, `_snowPuddleRate`, `_snowAmount`, `_snowRate`, `_windDegree`, `_rainDropletAmount`, `_rainDropletRate`, `_snow`, `_rain`) on both `base_clim` and `clim` while preserving `[ws + 0x31]` (0) so `WeatherSimulator` renders overcast clouds; updated `bsx/lua/host.cpp` to accept `BSX_COSAVE_SERVICE` or `BSX/bsx.ini [BSX] CoSave=1`; added `MoveFileExW` sharing-violation retries in `bsx/lua/filesystem.cpp` and `Watchdog::HostPause` around `config.save`, `has_aggro`, `buffs.active`, and `factions.agreement` in `bsx/lua/modules.cpp`; debounced `config.save()` across sliders and tightened `dps_meter` wildlife/prop/internal-buff filters; fixed `resume_anywhere` to fall back to `data/last_location.json` whenever CoSave is empty or older; and added built-in synthesized PCM `.wav` sound effects (`bsx.audio.play`) plus `obj_id` emitter ordering in `spellcraft_enchants` and `cdal_adapter.cpp`.
- **Check that catches it now:** `bsx_lua_tests` (`cosave` verifying `BSX/bsx.ini [BSX] CoSave=1` and `BSX_COSAVE_SERVICE` clear `BSX_LUA_CAP_COSAVE`, plus `api8` exercising `spellcraft_enchants`, `combat_overhaul_kit`, and `godmode_sandbox`). Follow-up approval tests cover a repeat prompt after mixed-case or duplicate keys and corruption from appending narrow text to UTF-16LE. The shared core writer updates the first match for both `CoSave` and `UncheckedBuild` and preserves UTF-8 and UTF-16LE byte order marks. Invalid UTF-16LE and oversize output leave the core file intact.
- **Lessons:** Never freeze `WeatherState::Update` via `ws + 0x31` when overriding climate parameters; keep `config.save()` debounced with sharing-violation retry semantics; pause the Lua watchdog around all native host C++ / I/O calls; and isolate CoSave ini lookup to `BSX/bsx.ini` rather than plugin-local INI files.

### PF-088: Clear skies under rain/snow weather overrides and rock/prop clipping in Resume Anywhere

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-11-30, after live follow-up testing on `1.0.0.3850` showed overcast/rain/storm presets keeping sunny clear skies and `resume_anywhere` teleporting inside large rocks before respawning at a normal save spot.
- **Builds:** all builds (`1.0.0.3850` verified live; `1.0.0.2976` through `1.0.0.3850`)
- **IDs:** 453, 454, 5588, 5599
- **What broke:** Two live regressions remained after the initial PF-087 pass: (1) setting `Climate` cloudiness (`[wr + 0x20] + 0x130`) still left the sky completely clear during Overcast, Rain, Storm, and Snow presets; (2) saving with `resume_anywhere` on top of a large boulder or static prop and reloading placed the player inside the boulder, after which the game's anti-stuck watchdog relocated the player back to a normal save point.
- **Root cause:** Disassembly of `WeatherCloudSimulatorScriptComponent::Slot7` (ID `5588`), `WeatherSimulatorScriptComponent::Slot7` (ID `5599`), and `WeatherResource::Blend` (`0x03CE5930` on `1.0.0.3850`, checked `2026-11-30`) proved that volumetric and cirrus cloud density (`_cloudBaseDensity` at `ptr + 0xAC`, `_cloudFadeRange` at `ptr + 0xC8`, `_cloudCirrusDensity` at `ptr + 0xD8`, `_cloudCirrusWeightR/G/B` at `+0xDC..+0xE4`, plus atmospheric haze/clarity/mist at `+0x88/+0x8C/+0x9C/+0xA0`) live in `AtmosphereConst2` at `[wr + 0x28]` (and base `p70 - 0x28 + 0x50`), NOT in `Climate`, and both simulator components continuously overwrite cloud fields on a 180-300 s lerp. Separately, `seh_query_ground_height` queries only the terrain heightmap (`GetHeight`), which lies meters below large rocks/props, so `snap_ground` teleports using `gy + 1.5f` dropped below `saved.y` before static colliders finished streaming.
- **Fix or workaround:** Extended `bsx/lua/cdal_adapter.cpp` to save, write, refresh, and restore `AtmosphereConst2` cloud/haze/mist fields alongside `Climate` on both base and active weather resources, hooked IDs `5588` and `5599` to pause native cloud/weather simulator overwrites while `weather_override_active` is true (keeping `[ws + 0x31] == 0`), and tuned `world_controller` preset cloudiness/humidity values; updated `seh_apply_tick_client_teleport` and `snap_active` landing in `cdal_adapter.cpp` to never drop below `snap_fallback_y` when a valid saved `wy` is provided (waiting `>= 900 ms` with 4 stable hits for props to stream), and added `game.world.raycast_segment` surface probing + a post-resume anti-clip watchdog in `bsx/lua/cookbook/resume_anywhere/main.lua`; removed spellbook/combo creation from `bsx/lua/cookbook/spellcraft_enchants` so only **Weapon Enchants** and **Assets & Diag** remain.
- **Check that catches it now:** `bsx_lua_tests` (`api8` verifying 2-panel Weapon Enchants UI and `resume_anywhere`, plus release build/lua-check across all 12 showcase mods).
- **Lessons:** `Climate._cloudiness` alone does not render volumetric or cirrus clouds without `AtmosphereConst2` (`[wr + 0x28]`) and pausing IDs `5588`/`5599`; and ground-heightmap snaps must always respect known rock/prop surface heights paired with 3D physics raycasts on the main frame thread.

### PF-089: Weather::Compose overwrote AtmosphereConst2 cloud overrides and DPS Meter hid hostile soldiers

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-11-30, after live testing on `1.0.0.3850` still showed blue clear skies during weather overrides and `dps_meter` showed `BuffLevel Av.. 2` / `BuffLevel Di..` plates on distant flying harpies while hiding nearby melee attackers.
- **Builds:** all builds (`1.0.0.3850` verified offline against disassembly)
- **IDs:** 144, 453, 454, 455, 456, 2245, 5588, 5599
- **What broke:** (1) Writing `AtmosphereConstant` fields (`[ws + 0x60]->+0x28`) in `FieldTime::Tick` and pausing IDs `5588`/`5599` still left sunny blue skies when applying Rain, Overcast, or Snow presets; (2) `dps_meter` hid attacking human soldiers while displaying plates on Shadow Harpies stacked with blue `BuffLevel Av.. 2` / `BuffLevel Di..` tags.
- **Root cause:** Disassembly on `1.0.0.3850` of `Weather::Update_AfterPrologue` (`0x42B64D2`), `Weather::Compose` (`ID 2245`), and `Weather::GetWindPack` (`ID 144`) proved `Weather::Compose` runs every frame when `[ws + 0x31] == 0` and overwrites `[ws + 0x60]`'s `Climate` (`+0x20`) and `AtmosphereConstant` (`+0x28`) tables right before `Weather::GetWindPack` packs `AtmosphereConstant` fields (`_cloudBaseDensity` `+0xAC` -> `out+0x06C`, `_cloudAlpha` `+0xB4` -> `out+0x078`, `_cloudThickness` `+0xC0` -> `out+0x090`, `_cloudFadeRange` `+0xC8` -> `out+0x09C`, `_cloudCirrusDensity` `+0xD8` -> `out+0x0B4`, `_heightFogDensity` `+0x9C` -> `out+0x05C`, `_directionalLightLuminanceScale` `+0x98` -> `out+0x054`) into the `0x120`-byte GPU parameter block. Separately, `dps_meter` used substring `lo:find(...)` checks for props (`"ore"` matched `"Armored"`), ran `Aggro` checks on unfiltered props/gimmicks before real enemies, omitted `e.attacker_key` on incoming hits, checked only `ag == 0` instead of `ag <= 1`, and did not include `"bufflevel"`, `"difficulty"`, or `"average"` in `INTERNAL_BUFF_TERMS`.
- **Fix or workaround:** Hooked `Weather::Compose` (`2245`) and `Weather::GetWindPack` (`144`) in `bsx/lua/cdal_adapter.cpp` to apply finalized climate, cloud, fog/haze, wetness, dust, and sun brightness overrides right after `Weather::Compose` blends and right after `GetWindPack` fills `out_pack`, added optional `fog`, `cloud_density`, `cloud_alpha`, `cloud_speed`, `cloud_thickness`, `sun_brightness`, `wetness`, and `dust` options to `game.world.set_weather` (`bsx/lua/host.hpp`, `bsx/lua/modules.cpp`, `world_controller`, `photo_studio`), switched `dps_meter` prop/wildlife filters to whole-word matching, tracked incoming `e.attacker_key` hits, pre-filtered friendlies/props before aggro checks, cached faction agreements, and filtered raw + tidied `BuffLevel` / `Difficulty` / `Average` tags; also set `bsx_checked` on `db/builds/1.0.0.3850.json`.
- **Check that catches it now:** `bsx_lua_tests` (`server_commands` verifying `queue_set_weather_ex` and expanded bounds), `cdal_tools lua-check`, and `bsx-lua-run --mock-world --fast` across `world_controller`, `photo_studio`, and `dps_meter`.
- **Lessons:** Overriding persistent weather structs in `FieldTime::Tick` alone loses every frame to `Weather::Compose`; finalize both `Weather::Compose` (`2245`) and the GPU `Weather::GetWindPack` (`144`) pack output, and use whole-word tokens rather than raw substrings when filtering actor names in Lua.

### PF-090: Port scanner false positives and empty Known limits blocked clean Studio ports

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-02, by a mod author porting an ASI start-menu mod with CDAL Studio on `1.0.0.3850`.
- **Builds:** all builds (`1.0.0.3850` observed in Studio)
- **IDs:** 157
- **What broke:** Four scanner and Studio UI bugs combined during a clean ASI port: (1) `SYSTEM_DLLS` omitted `mfreadwrite` (Media Foundation), flagging `LoadLibrary("mfreadwrite.dll")` as an unported third-party program; (2) `.rc` resource scanning matched `\bRCDATA\b` unconditionally, flagging every `.mp4`/image/shader/text asset resource as an unnamed embedded binary; (3) `overlap()` matched generic x64 function prologues (`48 89 5C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 20`) inside `StatEntry::GetValueAt` (`157`) and other unrelated signatures, mis-mapping UI functions in the to-do list; (4) `check.rs` routed `## I could not do` notes from `cdal-port-handover.md` into `left`, marking clean ports **Partly ported** and rendering an empty `Known limits in this version:` block on Ship/Enroll because none of those notes carried a `feature` name.
- **Root cause:** `SYSTEM_DLLS` missed several Windows multimedia/graphics DLLs, `EMBED_RES` and `FindResource` extraction checks did not exclude non-executable asset extensions or `RT_*` standard resource types, `overlap()` lacked a generic-prologue filter and `best_id()` picked `pool.first()` on multi-address partial overlaps, and `check.rs` mixed non-blocking agent notes with blocking feature-off items.
- **Fix or workaround:** Expanded `SYSTEM_DLLS` (and handled `TEXT()`/`_T()` `LoadLibrary` calls), ignored quoted non-executable asset `RCDATA` lines and `RT_*` / distant / multi-line asset-only `FindResource` + write pairs, and rejected generic x64 prologue-only partial overlaps identically in `studio/core/src/scan.rs` and `python/cdal_tools/port_scan.py`; stopped `best_id()` from auto-picking ambiguous multi-address partial overlaps in `studio/core/src/plan.rs`; routed `## I could not do` into non-blocking `Report::notes` and recognized MinGW `libcdal*.a` in `studio/core/src/check.rs`, gated the Ship/Enroll mod-page box on actual disabled-feature lines in `studio/app/src/lib/WhatsLeft.svelte`, handled NTFS reparse-point files/dirs and surfaced copy skips cleanly in `studio/core/src/workcopy.rs` and `PortNext.svelte`, cleaned folder-derived mod names in `studio/app/src/lib/store.svelte.ts`, and clarified `PORTING.md`, `API.md`, and `STUDIO.md`.
- **Check that catches it now:** Unit tests in `studio/core/src/scan.rs`, `studio/core/src/plan.rs`, `studio/core/src/check.rs`, `studio/core/src/workcopy.rs`, `python/tests/test_tools.py`, and `python/tests/test_studio_parity.py`.
- **Lessons:** Never treat generic compiler prologues or non-executable `.rc` `RCDATA` assets as unique code/binary identities, and keep informational handover notes separate from blocking disabled-feature items that gate enrollment.

### PF-091: Ghidra imports ignored the heap setting and were killed by a small WSL limit

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-02, when the maintainer laptop had no Ghidra project for `1.0.0.3840` or `1.0.0.3850` before an ID request batch.
- **Builds:** none (the Ghidra tools)
- **IDs:** none
- **What broke:** Both imports on 2026-11-27 ended after 82 seconds with exit code 137 (the Java process was killed), and `setup-ghidra.ps1 -Check` showed the projects as not finished. Earlier imports had run on 2 GB of Java heap although the script asked for 14 GB.
- **Root cause:** `tools/ghidra/cdal-ghidra.sh` passed the heap as `MAXMEM=`, which Ghidra 12.1.4's `analyzeHeadless` ignores (it reads `GHIDRA_HEADLESS_MAXMEM` or `GHIDRA_MAXMEM` and defaults to 2 GB). Separately, the laptop's `%USERPROFILE%\.wslconfig` limited WSL to `memory=2GB`, so the analysis ran out of memory, and `CDAL_GHIDRA_*` variables set in PowerShell never reached WSL.
- **Fix or workaround:** The script now passes `GHIDRA_HEADLESS_MAXMEM` for imports, queries and Version Tracking, and `ghidra-common.ps1` forwards the `CDAL_GHIDRA_*` tuning variables through `WSLENV`. On the laptop WSL was raised to `memory=16GB` and `1.0.0.3840` re-imported with `CDAL_GHIDRA_MAXMEM=12G`.
- **Check that catches it now:** `setup-ghidra.ps1 -Check` shows a project as not finished, and `~/rea-logs/import-<build>.time` records `rc=137`; `ps` inside WSL shows the `-Xmx` value Ghidra actually got.
- **Lessons:** Check that a memory setting reaches the program (the `-Xmx` on the running Java process), and size WSL's `memory=` for the heap plus about 4 GB for the native decompiler before a multi-hour import.

### PF-092: An offset string signature pinned the old byte, so a stale fallback kept the old offset

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-12-02, by a contributor on GitHub issue #6 cross-checking offset IDs against struct layouts on `1.0.0.3840` and `1.0.0.3850`.
- **Builds:** 1.0.0.3840, 1.0.0.3850 (worked on 1.0.0.3576 to 1.0.0.3732)
- **IDs:** 4036, 4037
- **What broke:** `CharacterAppearanceIndexInfo::CharacterScale` (4036) stored `0x18` (`resolved`) on `1.0.0.3840` and `1.0.0.3850`, while `CharacterAppearanceIndexInfo::ReadDefinition` (4037) reads the 4-byte `_characterScale` field into `rdi+0x14` just before loading the `_characterScale` failure string (`+0x18` is now the next field, `_characterInfo`). `BSX.Lua` (`read_character_scale` and `write_character_scale`) reads and writes using ID 4036.
- **Root cause:** When definition rows dropped `_stringKey` and added `_staticInfoIndex` in 2.06 ([PF-074](#pf-074-game-build-1003840-changed-the-definition-table-and-row-layout)), `CharacterAppearanceIndexInfo` fields after `_key` shifted down by 4 bytes (`_characterScale` moved from `+0x18` to `+0x14`). ID 4036's string signature (`sig[1]`) pinned the old offset inside its instruction check (`expect 48 8D 57 18` before `read u8 3`), so `sig[1]` failed on `1.0.0.3840` and `1.0.0.3850`. Resolution then fell back to `sig[0]` (a generic byte pattern ending at `_characterInfo`), which had stopped matching `CharacterAppearanceIndexInfo::ReadDefinition` and matched `MaterialMatchInfo::ReadDefinition` instead (`_physicsMaterialName` at `+0x1C`, reading `_soundArmorKeyHash` at `+0x18`). Because `sig[0]` resolved to `0x18`, it masked the failure of `sig[1]` and produced no value change for the audit to flag.
- **Fix or workaround:** Removed the stale `MaterialMatchInfo`-colliding byte pattern (`sig[0]`) from ID 4036, widened the string signature's `expect` to wildcard the displacement byte (`expect 48 8D 57 ?? 48 8B 03 41 B8 04 00 00 00` before `read u8 3`), updated `db/builds/1.0.0.3840.json` and `db/builds/1.0.0.3850.json` to `0x14`, and documented the `1.0.0.3840`/`1.0.0.3850` row layout on ID 4037. Audited all 240 offset IDs on `1.0.0.3840` and `1.0.0.3850`: none of the other string-anchored offsets showed the same silent fallback drift.
- **Check that catches it now:** `python/tests/test_signature_guards.py::test_no_new_pinned_reads` forbids new signatures whose `expect` fixes every byte extracted by `read`.
- **Lessons:** Never hardcode the displacement byte inside an offset signature's `expect` (`48 8D 57 ??`, not `48 8D 57 18`): pinning the old value turns a layout shift into a signature failure that can fall back to an unrelated copy of the same instruction sequence in another struct's reader.

### PF-093: Request IDs failed on UTF-8 BOM descriptions written by Windows PowerShell

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-07, by a mod author in Porting-help running `tools/request-ids.ps1` from CDAL SDK 0.8.0.
- **Builds:** none (ID request tooling)
- **IDs:** none
- **What broke:** `tools/request-ids.ps1` stopped with `Stopped: cdal request failed (exit 1)` and `json.decoder.JSONDecodeError: Unexpected UTF-8 BOM (decode using utf-8-sig)` right after the author typed a description at the interactive "What is it?" prompt.
- **Root cause:** On Windows PowerShell 5.1, `Set-Content -Encoding UTF8` in `tools/request-ids.ps1` always prepends a UTF-8 BOM (`EF BB BF`) when writing `descriptions.json`, and `cmd_request` in `python/cdal_tools/cli.py` opened `--describe` (and `--render`) with `encoding="utf-8"` instead of `encoding="utf-8-sig"`. Automated runs passed `-NoQuestions`, skipping the `if ($notes.Count)` block and hiding the bug.
- **Fix or workaround:** Updated `cmd_request` (`--render` and `--describe`), `cmd_request_import` (`request.json`), and `request.load_collect` (`hooks-*.json`) to decode JSON with `encoding="utf-8-sig"`, and updated `tools/request-ids.ps1` to resolve `$Out` to a full path and write `descriptions.json` without a BOM via `[IO.File]::WriteAllText(..., (New-Object Text.UTF8Encoding $false))`.
- **Check that catches it now:** `python/tests/test_tools.py::test_request_accepts_utf8_bom_json` verifies `cdal request` (`--collect`, `--render`, `--describe`) and `cdal request-import` with UTF-8 BOM-prefixed JSON files, and `python/tests/test_tools.py::test_request_ids_ps1_writes_descriptions_without_bom` checks `tools/request-ids.ps1`.
- **Lessons:** Never use Windows PowerShell 5.1's `Set-Content -Encoding UTF8` for JSON passed to Python, and always decode user- or PowerShell-produced JSON inputs in `cdal_tools` with `encoding="utf-8-sig"`.

### PF-094: EffectParameterMap ApplyOverrides had a 0x94-byte caller contract, EffectType at +0x11A, and absolute ParticleLifeTime seconds

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-03, during live testing of `havok_physics_ragdoll_blood` (formerly `blood_physics_lab`) on `1.0.0.3850` when ground blood pools and splatters showed no visible difference.
- **Builds:** 1.0.0.3850
- **IDs:** 695, 5435, 5921, 6180, 6181
- **What broke:** Detouring `EffectParameterMap::ApplyOverrides` (`695`) inside `bsx/lua/blood_physics_runtime.cpp` produced effectively zero visible ground blood or splatter changes on `1.0.0.3850`: the detour gated on `*(uint8_t*)(desc + 0x116) == 9`, only multiplied pre-existing override flag bits, and scaled `ParticleLifeTime` as if it were a multiplier. Meanwhile, direct melee `AttackSuccess` ground-decal spawns bypassed `5435` (`0x7F2CD0`) and skipped `695` whenever no named preset matched.
- **Root cause:** Disassembly of `1.0.0.3850` established three contract mismatches on `695`: (1) 14 of 15 callers pass a bare `0x94`-byte `ActionChartFrameEvent_EffectVariationParameter` (often stack-allocated), not the larger ActionChart event wrapper from `5435`, and inside `5435`'s wrapper `EffectType` sits at `desc + 0x11A` (not `+0x116`, which is a `uint16_t` string-table index usually `0xFFFF`); (2) vanilla blood and decal events leave `[+0x90] & 0x20` and `[+0x91] & 0x40` clear, and bit `0x40` drives both `ParticleScaleMinRatio` (`+0x80`) and `ParticleScaleMaxRatio` (`+0x84`); (3) `"ParticleLifeTime"` and `"ParticleLifeTimeMax"` overwrite emitter `_lifeTimeMin` (`+0x1D8`) and `_lifeTimeMax` (`+0x1DC`) in absolute seconds, not multipliers, whereas `"ParticleScaleMinRatio"` and `"ParticleScaleMaxRatio"` are true multipliers.
- **Fix or workaround:** Stopped detouring `695` in `blood_physics_runtime.cpp` and kept `695` solely as a callable helper. Added `EffectComponent::ApplySpawnParameters` (`6180`) and `EffectEmitterInstance::Init` (`6181`) to `db/symbols/blood_physics_api9.json` (which both melee `AttackSuccess` and ActionChart paths converge on after `5921`): `6180` matches effect paths containing `"_blood_"` (excluding `"_off"`) and injects a wildcard `""` `1.0f` scale ratio entry via `695` to force per-emitter cloning, and `6181` scales cloned emitter `_scaleMinRatio`/`_scaleMaxRatio` (`+0x2E4/+0x2E8`) and `_lifeTimeMin`/`_lifeTimeMax` (`+0x1D8/+0x1DC`) separately for GPU deferred decals (`*(uint8_t*)(clone + 0x32D)` in `{3, 5, 7}`) versus splatters while updating `*max_life_ptr`.
- **Check that catches it now:** `bsx_lua_api9` tests in `bsx/lua/tests/api9_tests.inc` exercise `game.blood.set_pool_lifetime_scale`, `set_max_body_decals`, and `game.blood.status()` live hook diagnostic counters; `cdal validate --check-generated` verifies `6180` and `6181`.
- **Lessons:** Never read past the callee's own argument struct (`0x94` bytes on `695`) by assuming one caller's enclosing wrapper layout, and always verify reflection property semantics (absolute seconds vs multiplier) before scaling an effect override field. Hook convergence points (`5921`, `6180`, `6181`) instead of one caller-specific path.

### PF-095: SetRagdollPreset takes a source tag in edx, frees RagdollPresetRequest on return, and stores transition time at +0x1C

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-03, during live testing of `havok_physics_ragdoll_blood` (formerly `blood_physics_lab`) on `1.0.0.3850` when manual ragdoll triggers did nothing and hit or death ragdolls looked scripted.
- **Builds:** 1.0.0.3850
- **IDs:** 2346, 4057, 5873, 5884, 6146, 6155, 6156, 6182, 6183, 6184, 6185, 6186, 6187, 6188, 6189
- **What broke:** Clicking **Ragdoll Player** or **Ragdoll Nearest NPC** did nothing, `transition_scale` modified the wrong blend fields, and death ragdolls still played baked animated poses with stiff motors instead of entering dynamic free-fall.
- **Root cause:** Disassembly of `5884` (`SetRagdollPreset`), `4057` (`ClientFrameEventSetRagdollPreset::Slot1`), and `2346` (`RagdollController::RequestPreset`) on `1.0.0.3850` exposed five contract bugs: (1) `edx` in `5884` is a caller source tag (`0`/`1`/`2`), not a preset ID; (2) `r9` points to a `0x38`-byte `RagdollPresetRequest` whose `+0x00` ref-counted `pa::String*` is freed by `4057` immediately upon return, making a raw `0xA0`-byte copy cache a use-after-free hazard; (3) the actual preset transition time lives at `RagdollPresetRequest + 0x1C` (and `xmm3` in `6183` `RagdollPresetDataSet::ApplyPreset`), not `+0x14` or `+0x18` (exit blend); (4) `Ragdoll::EnablePenetrationCheck` (`6185`) rejects standing living actors during `2346`/`5873` tick processing; (5) death ragdolls default to `Ragdoll::UseBakedDiePose = 1` (`6184`) plus timed transitions (`6183`) and powered animation motor stiffness (`6188`, `6189`), and `parse_ragdoll_chain_offsets` had an inverted ModRM check (`0x80` vs `0xC0`) that failed to resolve `RagdollController*`.
- **Fix or workaround:** Added IDs `6182`-`6189` to `db/symbols/blood_physics_api9.json` and removed the raw `0xA0` preset cache in `bsx/lua/blood_physics_runtime.cpp`. `trigger_ragdoll(preset?, actor_key?, duration_sec?)` now resolves static `pa::String*` preset names via `Ragdoll::GetDefaultPresetName` (`6182`), constructs a valid `0x38`-byte `RagdollPresetRequest`, and drains on `RagdollController::Tick` (`5873`) while temporarily bypassing `6185` across `2346` and that tick. `5884` now scales `+0x1C` (saving and restoring `+0x22..+0x2C`), `instant_free_fall` sets `6184` to `0` and zeroes `xmm3` in `6183`, `motor_stiffness` scales `xmm2` in `6188`/`6189`, death impulse speeds `6186`/`6187` scale alongside `6146`, and live baselines (`6155`, `6156`, `6184`-`6187`) restore on reset or unload.
- **Check that catches it now:** `bsx_lua_api9` tests in `bsx/lua/tests/api9_tests.inc` verify `trigger_ragdoll` presets `0..6` / `"off"` and `instant_free_fall` / `motor_stiffness` tuning and reset; `cdal validate --check-generated` verifies `6182`-`6189`.
- **Lessons:** Never cache raw byte copies of stack-allocated engine request structs that hold ref-counted string pointers owned by the caller; resolve engine static preset names through `6182`, queue state transitions onto the physics component's own tick (`5873`), and verify every offset (`+0x1C` vs `+0x14/+0x18`) directly from disassembly.

### PF-096: SkinnedDecalList Update (693) 5-parameter Win64 ABI dropped owner actor (R8) and 5th stack byte

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-04, during live play on `1.0.0.3850` when the game crashed within ~20 seconds (`0xC0000005` at `exe+0x5971FD` reading `0x218`, stack through `BSX.Lua.dll` and `#693 SkinnedDecalList::Update+0x1DC`).
- **Builds:** 1.0.0.3850
- **IDs:** 693
- **What broke:** Four consecutive live crashes hit the identical access violation at `exe+0x5971FD` reading `0x218` inside `SkinnedDecalList::Update` (`693`).
- **Root cause:** `bsx/lua/blood_physics_runtime.cpp` declared `SkinnedDecalUpdateFn` and `detour_update_decal_list` with only 2 parameters `(list, dt)`. The native `693` Win64 ABI takes 5 parameters (`RCX` list, `XMM1` float `dt`, `R8` `owner_actor`, `R9` unused, and 5th `uint8_t` flag at `[RSP+0x28]`). Forwarding only `(list, dt)` left stale `R8` (`0x18`) and stack argument garbage, causing `exe+0x5B5B57 -> exe+0x5971E0(0x18)` to dereference `[0x18 + 0x200] = 0x218`.
- **Fix or workaround:** Updated `SkinnedDecalUpdateFn` and `detour_update_decal_list` in `bsx/lua/blood_physics_runtime.cpp` to declare and forward all 5 parameters `(list, dt, owner_actor, r9_unused, flag)`. Audited all remaining hooks in `blood_physics_runtime.cpp` against `1.0.0.3850` disassembly.
- **Check that catches it now:** Visual inspection of `db/symbols/damage_health.json` ID `693` notes (`RCX`, `XMM1`, `R8`, `R9`, `[RSP+0x28]`) alongside `bsx_lua` Release build and `ctest --test-dir build -C Release -R bsx_lua`.
- **Lessons:** When hooking a native Win64 function solely as a pass-through wrapper, preserve every register and stack parameter (`R8`, `R9`, and stack slots `[RSP+0x28]+`) documented in the symbol contract even if the detour body only inspects `RCX`.

### PF-097: EnqueueImpulse (6146) AttackBreakDesc +0x04..+0x0C hitbox origin scaling shut off destruction

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-04, during live play on `1.0.0.3850` when destructible props stopped breaking completely (and previously broke inconsistently when ragdoll impulse tuning was enabled).
- **Builds:** 1.0.0.3850
- **IDs:** 6021, 6146
- **What broke:** With `combat_overhaul_kit` setting `KnockbackScale = 4` (or `havok_physics_ragdoll_blood`, formerly `blood_physics_lab`, enabling non-vanilla ragdoll impulse scaling), weapon attacks stopped breaking destructible props altogether or skipped `kind == 4` melee attacks; additionally, `debris_no_cull = true` wrote `1` to `ID 6021` (`GlobalVariableBool::Instance_BD547646`), which enabled non-physics stand-in replacement instead of disabling culling.
- **Root cause:** Disassembly of `ClientPhysicsActorComponent::EnqueueImpulse` (`6146`) and its callers on `1.0.0.3850` proved that its `rdx` parameter is a non-POD `0x110`-byte `AttackBreakDesc` for breakable-prop Havok queries: `+0x04..+0x0C` is the physics-world-space hitbox origin `(pos - worldOrigin)` for all shape kinds `0..5`, `+0xA8` is the radial break radius and `> 0.0f` dispatch gate, and `+0xE8`/`+0x100` hold dynamic vectors deep-copied inside `6146`. `bsx/lua/cdal_adapter.cpp` (`enqueue_impulse_detour`) shallow-copied `0x180` bytes past the struct and multiplied `+0x04..+0x0C` by `knockback_scale`, teleporting every attack's breakable Havok query hitbox away from floating origin so zero props hit. `bsx/lua/blood_physics_runtime.cpp` (`detour_enqueue_impulse`) similarly mutated `+0x04..+0x0C` on `kind == 4` attacks and scaled `+0xA8` on other kinds. Separately, the two readers of `ID 6021` force non-physics stand-in mode when both `ID 6020` and `ID 6021` are non-zero.
- **Fix or workaround:** Replaced the `0x180`-byte shallow copy and `+0x04..+0x0C` scaling in `bsx/lua/cdal_adapter.cpp` with in-place SEH save/scale/restore of only the positive finite impulse-strength scalars (`+0x84`, `+0xAC`, `+0xB0`), gated `set_knockback_scale(1.0f)` lazily so vanilla installs no hook, converted `blood_physics_runtime.cpp`'s `detour_enqueue_impulse` into a non-mutating observer, and fixed `ID 6021` polarity for `debris_no_cull` (writing `0` to `6021`, `6008`, and `6020`).
- **Check that catches it now:** Disassembly verification of `6146` (`AttackBreakDesc` copy helper and `Havok` break query consumers) and `6021` readers alongside `bsx_lua` Release build and `ctest --test-dir build -C Release -R bsx_lua`.
- **Lessons:** Never shallow-copy non-POD engine request structs or assume `+0x04..+0x0C` is a direction/impulse vector without verifying every shape kind in the consumer; keep `6146` hitbox geometry (`+0x04..+0x0C`) and radial gate (`+0xA8`) untouched.

### PF-098: Living falls crashed on ID 338 single-deref, and BuildStateSpecs (6208) indexed hknpRagdollState slots rather than PARagdollState

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-05, during live testing of `havok_physics_ragdoll_blood` Tab 4 (`Upper Pulse NPC`, `Upper Spring NPC`, `Trip / Fall Nearest NPC`, `Trip / Fall Player`) and Stage 2/3 living hit flinches and trips on `1.0.0.3850`.
- **Builds:** 1.0.0.3850
- **IDs:** 338, 339, 385, 2346, 5873, 6208, 6211, 6212
- **What broke:** Every NPC `trigger_fall` call failed inside SEH with `"exception calling living fall handler"`; `Trip / Fall Player` returned `ok` without tumbling Kliff on flat ground; `Upper Pulse NPC`, `Upper Spring NPC`, and Stage 2 living hit flinches showed little or no visible upper-body reaction; and `heavy_hit_min_damage` compared displayed HP thresholds against raw milli-HP values (`1000x` scale).
- **Root cause:** Disassembly of `1.0.0.3850` established four bugs: (1) `ServerActorManager::CharacterManagerRoot` (`338`) requires a double dereference (`[[338]] -> ServerActorManager*`) before calling `FindCharacterScope` (`339`), whereas `seh_call_server_fall_for_key` dereferenced it only once; (2) `ClientTransformSyncActorComponent::RequestFall` (`6212`) queues asynchronously and always returns `1`, while `ServerTransformSyncActorComponent::ProcessFall` (`6211`) with `cliff_fall = false` (`CommonFalling`) hits the `0x94061` restriction mask or lands immediately on flat ground (whereas `cliff_fall = true` / `CommonCliffFall` skips the restriction mask and enters full tumbling ragdoll); (3) `RagdollPresetDataSet::BuildStateSpecs` (`6208`) and `[state_mgr + slot*8 + 0x2C0]` index `hknpRagdollState::StateId` (only singleton slots `[0, 1, 2, 3, 4, 6, 14, 15]` are populated; slots `7..13` are always null, and partial-body presets are `MIXED_STATE` presets with `n_states > 1` and 22-bit `BoneGroup` bitmasks at `[preset + 0x38 + slot*4]`), yet `seh_find_preset_in_dataset` skipped all `n_states > 1` presets and `detour_ragdoll_tick` erased `pending_state_overrides` before deferred `ApplyPreset` ran; (4) `StatusComponent::ApplyHpDelta` (`385`) passes fixed-point milli-HP (`1000 raw = 1 displayed HP`), and active-ragdoll `PULSE`/`SPRING` states hold idle poses unless paired with a bone-targeted impulse delivered after the pending preset transition settles (`[ctrl + 0x2F0] != 0`).
- **Fix or workaround:** Fixed the `ID 338` double dereference in `seh_call_server_fall_for_key`, defaulted `trigger_fall` / Stage 3 trips / Human Bowling to `cliff_fall = true` (`CommonCliffFall`, with `param[0x0B] = 0xFF` and server `ProcessFall` fallback for both player and NPCs), converted `ApplyHpDelta` raw delta to displayed HP (`(raw + 500) / 1000`) for `heavy_hit_min_damage`, updated `seh_find_preset_in_dataset` to match `n_states > 1` `MIXED_STATE` XML presets by name and 22-bit `BoneGroup` masks with a one-time diagnostic dump to `bsx.log`, removed bogus `state_mgr + 0x2C0[7..16]` swaps, fixed `detour_ragdoll_tick` override lifetime, added deferred `PendingBoneImpulse` queueing in `havok_powers_runtime::apply_bone_impulse` (also used by Stage 2 living hit flinches for localized `"chest"`/`"head"` whip), updated ID `6208`'s symbol description, and paired `havok_physics_ragdoll_blood` Tab 4 partial buttons with directional whip impulses.
- **Check that catches it now:** `bsx_lua_api9` tests in `bsx/lua/tests/api9_tests.inc`, `cdal validate --check-generated`, `cdal lua-check`, and `bsx-lua-run.exe --mock-world --fast` plus one-time `RagdollPresetDataSet+0x50` diagnostic logging to `bsx.log`.
- **Lessons:** Verify single-vs-double pointer indirection on manager-root globals (`338`), distinguish `hknpRagdollState::StateId` slots from `PARagdollState` reflection enums before indexing `state_mgr + 0x2C0`, and defer Havok `PhysicsWorldWriter` bone impulses until `[ctrl + 0x2F0] != 0` so impulses do not fire while bodies are still `KEYFRAMED`.

### PF-099: Blood emitter tinting, TtCollisionFilter offset 0x28, inverted EnableEarlyFreeze, and ServerActor Logout corpse despawns

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-05, during a full four-tab binary audit of `havok_physics_ragdoll_blood` and its BSX Lua API 9 runtimes (`blood_physics_runtime`, `havok_powers_runtime`, `combat_anim_runtime`) on `1.0.0.3850`.
- **Builds:** 1.0.0.3850
- **IDs:** 695, 2346, 5884, 6008, 6011, 6012, 6014, 6180, 6181, 6183, 6191, 6198, 6214, 6226, 6228, 6243, 6244, 6252, 6260, 6261, 6276
- **What broke:** Non-vanilla blood tint turned hit sprays, fog clouds, and viewport blood effects neon pink or white; ground decal crispness and all-surface toggles hit non-ground emitters; `debris_fade_scale` skipped the real debris fade-out duration global; `debris_scatter_scale` squared velocities on async debris registration; `debris_density` clobbered explicit `debris_mass`; `blast_bodies` rejected `upward > 5.0` despite a `150.0` C++ clamp; `antigrav_pulse` restored hardcoded `1.0f` gravity; `corpse_piling`, `debris_hits_ragdolls`, `debris_hits_npcs`, and `corpses_hit_npcs` wrote the wrong `TtCollisionFilter` table offset and did not wake sleeping bodies; `never_freeze` froze ragdolls early and allowed `"freezing"` presets; `corpse_lifetime_sec` and `max_dead_bodies` still lost corpses to AI/death-timer `ServerActor::Logout` (`6214`) calls; `ragdoll_impulse_scale` duplicated `death_launch_scale` on `DieImpulseMin/Max` instead of scaling `RagdollImpulse::Execute` (`6244`); `detour_contact_setup` (`6252`) skipped restoring cached motor scales at `1.0`; and `npc_hit_reaction_speed` clamped at `3.0` instead of `4.0`.
- **Root cause:** Disassembly on `1.0.0.3850` established each contract mismatch: (1) `seh_inject_wildcard_clone_trigger` (`695`) injected `vp[0x90] |= 0x02` (`Color`) unconditionally onto attached, viewport, volumetric (`+0x320 & 0x108` / `+0x432`), and character/particle-decal (`+0x324 & 0x210`) emitters and replaced `_color` (`+0x348`) directly instead of multiplying `_color` and `_color2` (`+0x354` when `_useRandomColor` `+0x435 != 0`), while `opacity_scale` skipped `_opacity` (`+0x360`) and `pool_lifetime` computed `spawn_end - spawn_start` instead of `_spawnDelayMax (+0x1B0) + _spawnTime (+0x1A4) + new_max`; (2) `ID 6014` (`0x73CAFF8`) is the live debris fade-out divisor (`alpha = clamp(rem_time / ID_6014, 0, 1)`), `ID 6276` (`0x73CAB60`, `+0x38` default `100000`) is the secondary break-dispatch cap, `IDs 6011`/`6012` hold `DebrisLoop2` lifetimes, `TriggerBreak` (`6226`) + async `RegisterDebrisBody` (`6228`) double-scaled scatter velocity, and `setBodyDensity` ran after `setBodyMass`; (3) `hknpGroupCollisionFilterBase<6,5,5,16>` stores its 64-layer bitmask array at `filter_ptr + 0x28` (not `+0x20`), layer `0x2A` is `CharacterMovingPlatform` rather than a ragdoll layer, `Ragdoll::EnableEarlyFreeze` (`6191`, `0x73A8DE8`) has inverted polarity (`1` honors float freeze timeouts, `0` freezes early), `ServerActor::Logout` (`6214`, `0x235FEA0 -> 0xCE3C710`) despawns dead NPCs on AI/GC death reason codes (`0x0D`, `0x15`, `0x19`, `0x24`, `0x25`, `0x29`, `0x2A`, `0x36`, `0x3B`, `0x42`, `0x55`, `0x57`, `0x59`, `0x5C`, `0x64`) before `ActorGarbageCollection::Run` runs, and `PhysicsWorldWriter::setAirDensity` writes `hknpWorld::m_airDensity` passively without runtime drag integration.
- **Fix or workaround:** Added `pa::GlobalVariableInt::Instance_74B0B9F0` (`6276`) and wired `6276`, `6011`, `6012`, and `6014` in `blood_physics_runtime.cpp`. Removed `vp[0x90] |= 0x02` from `seh_inject_wildcard_clone_trigger`, gated emitter overrides on attached/viewport/volumetric/ground-decal flags, switched blood tint to multiplicative linear RGB on `_color`/`_color2`, scaled both `_opacity` and `_baseColorOpacityScale`, fixed `pool_lifetime` and `splatter_lifetime` bounds, removed `TriggerBreak` scatter double-scaling and `ID 6008` `eff_dist > 1.5` clearing, ran `setBodyDensity` only when explicit `debris_mass` is unset, added `is_broken` guard to `can_unlock_disabled_destructible`, raised `blast_bodies` `upward` validation to `[-100.0, 150.0]`, and restored per-body `hknpMotion +0x78` gravity factors after `antigrav_pulse`. Fixed `TtCollisionFilter` mask base to `+0x28` with nearby `activateBodiesInAabb` wake, removed layer `0x2A` from ragdoll/bowling sets, inverted `EnableEarlyFreeze` (`6191`) to `1` under `never_freeze` with `"freezing"` preset rejection on `5884`/`6183`/`2346`, hooked `ServerActor::Logout` (`6214`, following its `E9` thunk) with an explicit-despawn thread-local guard for `cdal_adapter.cpp` (`spawned_actors` cap raised `32 -> 512`), wired `ragdoll_impulse_scale` into `RagdollImpulse::Execute` (`6244`), cached/restored per-ragdoll `hknpMotion +0x74/+0x76` dampings across `512` slots, removed `detour_contact_setup`'s early return at `1.0`, raised `npc_hit_reaction_speed` ceiling to `4.0`, aligned `heavy_hit_min_damage` defaults to `40.0`, and removed the duplicate `havok_powers_runtime::on_game_frame()` call.
- **Check that catches it now:** `cdal validate --check-generated`, `cdal compile`, `cdal docs-check`, `python/tests/test_pitfalls.py`, `bsx_lua` Release build, and `ctest --test-dir build -C Release -R bsx_lua` (including `blast_bodies` `upward = 15.0`).
- **Lessons:** Verify Havok base-class struct offsets (`+0x28` vs `+0x20`), boolean cvar polarity (`6191`), emitter classification bits before mutating cloned VFX data, and every server despawn pathway (`ServerActor::Logout` reason codes alongside GC exclusion) directly from game disassembly.

### PF-100: Blood emitter flags and overrideVolumeRendering rejected ground decals while ClientActorManager capped corpses at 20

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-06, during live testing of `havok_physics_ragdoll_blood` on `1.0.0.3850` (`Grd:0` and `blood_effects_matched == 0` across 82 kills, corpses capped at ~14-15 visible, and partial ragdoll state `7` matching `CharacterClimbStiff`).
- **Builds:** 1.0.0.3850
- **IDs:** 1, 193, 695, 6152, 6180, 6181, 6208, 6214, 6277, 6278
- **What broke:** Every ground blood decal and hit blood splatter returned `false` inside `seh_apply_cloned_emitter_overrides` (`Grd:0`, clean floor beneath corpses); ground pool lifetime extensions could still be cut short by `EffectInstance +0x168`; dead NPCs stopped accumulating past 20 globally (~14-15 visible in view) despite `max_dead_bodies = 200` and `ServerActor::Logout` (`6214`); `corpses_protected` held a stale monotonic high-water mark instead of the live corpse count; and partial ragdoll state `7` (`upper_additive_pulse`) resolved `CharacterClimbStiff` instead of combat hit presets.
- **Root cause:** Disassembly of `1.0.0.3850` combined with decoding all 336 blood `.pae` assets (1,618 emitters) proved five contract bugs: (1) `EmitterRenderData` (`clone + 0x2F8`) ctor `0x0F98FF50` (`0x0F990185: mov dword ptr [rcx+0x138], 0x1010100`) and reflection `0x0FE52785` default `clone + 0x432` (`_overrideVolumeRendering`) to `1` (`true`) with zero runtime readers, so testing `override_vol_render != 0` rejected 100% of emitters; (2) `clone + 0x320` (`_gpuParticleRenderingFlags`) uses bit 3 (`0x08`) for `IS_BLOOD_PARTICLE` and bit 8 (`0x100`) for `IS_THIN_PARTICLE` (`0x033D5DF0..0x033D60B1`), whereas `IS_VOLUMETRIC_RENDERING_FLUID_2D` (`0x08`) and `IS_RENDERING_METABALL` (`0x100`) live on `clone + 0x328` (`_particleRenderingFlags`), while all 45 moving blood smoke/cloud/mist emitters uniquely set `0x00060000` (`ENABLE_CUSTOM_DEPTH_TEST | DISABLE_DEPTH_TEST`) on `clone + 0x320`; (3) `clone` (`[emitter_inst+0x40] - 0x28`) is `EmitterData` (where `+0x90` is `_emitterMoveTrack`), whereas `_enableAttachParticleToParent` (`+0x90`) lives on `EmitterVariationData` (`[emitter_inst+0x30]`), 58 directional ground blood decals (`0x003F`) set both ground `0x0F` and `CHARACTER` `0x10` with `blend_mode == 3` (`OPAQUE`), `clone + 0x354` is compile-time `_brightness` rather than `_color2`, scaling both `+0x360` and `+0x364` squared opacity, and `EffectEmitterInstance::Init` (`6181`) writes `[emitter_inst+0x74] + xmm6` to 3rd argument `r8` (`float* total_duration_ptr` -> `EffectInstance +0x168/+0x16C`, checked by `EffectInstance::Update` at `0x03560923`); (4) `ClientActorManager::Tick` (`0x00A153D5`) caps the client dead-actor FIFO queue `[CAM + 0x400]` (live size at `+0x408`) at `ClientActorManager::MaxDeadActorCount` (`6277`, `0x07339B88`, default `20`), sending packet `0x0B9F` (`TrocTrLogoutReservedActorLogoutReq`) which calls `ServerActor::Logout` with unwhitelisted reason `0x62`, while 203 inlined server `Logout` sites bypass `6214` and call shared `vt[+0x110]` `ServerActor::DoLogout` (`6278`, `0x02CFB320`) after `SetLoggingOut` (`0x0EA18200`); (5) `seh_find_preset_in_dataset` allowed `CharacterClimbStiff` to win the state `7` mask fallback over `UpperBodyHitRagdoll`, `CharacterHit`, and `PULSE_BUT_PELVIS`.
- **Fix or workaround:** Added `ClientActorManager::MaxDeadActorCount` (`6277`) and `ServerActor::DoLogout` (`6278`). In `blood_physics_runtime.cpp`: removed `clone + 0x432`, fixed `+0x320` (`0x00070000`) vs `+0x328` (`0x0108`) masks, read `ev + 0x90` from `[emitter_inst + 0x30]`, skipped light-only (`0 && 0`) and non-ground decals using `geom == 3 && (flags & 0x0F) != 0 && (flags & 0x200) == 0 && blend_mode == 3`, extended both `*r9` (`max_life_ptr`) and `*r8` (`total_duration_ptr`) in `detour_emitter_init`, scaled `+0x360` opacity linearly, preserved native `0x10` in `decal_all_surfaces` (`orig | 0x02F`), and dropped the dead `+0x354` tint branch. Wired `6277` baseline save/write/restore into `apply_corpse_globals_locked` and `reset`, whitelisted logout reason `0x62`, hooked `ServerActor::DoLogout` (`6278`) restoring `[actor+0x5E]` from `[actor+0x5C]`/`[actor+0xC8]` when suppressing dead NPC logouts, read live corpse count from `[ClientActorManager + 0x408]` (`ID 1` + `ID 193`) with live fallback, and excluded traversal presets (`climb`/`ladder`/`mount`/`ride`/`swim`/`horse`) while prioritizing `UpperBodyHitRagdoll`/`CharacterHit`/`PULSE_BUT_PELVIS`/`FullBodyPulseLoose` in `seh_find_preset_in_dataset`.
- **Check that catches it now:** `cdal validate --check-generated`, `cdal compile`, `cdal docs-check`, `python/tests/test_pitfalls.py`, `bsx_lua` Release build, and `ctest --test-dir build -C Release -R bsx_lua`.
- **Lessons:** Never trust `.pae` serialized defaults without verifying the C++ constructor and reflection default (`_overrideVolumeRendering` defaults to `1` in memory even when omitted on disk), verify bit positions against the engine's enum registration and bitfield unpacker before masking flags, and check both client-side actor queues (`6277`) and shared virtual logout funnels (`6278`) when enforcing corpse retention.

### PF-101: Blood ground-decal sword blacklist, 5-pool EffectLimitManager eviction, thin 0.05m Y-box, and SkinnedDecal streaming pop-in

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-06, during live blood-visual verification and binary audit of all 336 `.pae` blood assets on `1.0.0.3850` (ground pools still missing on sword slashes, evicted after 5 hits globally, clipping out on uneven stone/grass terrain, near-black on dark floors, and body blood decals popping in blank until a camera/LOD refresh).
- **Builds:** 1.0.0.3850
- **IDs:** 692, 693, 695, 3386, 5433, 5916, 5981, 6180, 6181, 6275, 6279, 6280, 6281
- **What broke:** Vanilla sword/blade blood hits failed to extend or scale ground decals (`is_blood_effect_path` rejected `sword`/`blade` paths); at most 5 ground blood pools survived anywhere in the world simultaneously even with extended lifetimes; ground blood decals vanished on slightly uneven terrain or cobbles and looked nearly black under dark-crimson tinting; `crisp_blood_decals` overwrote only the low byte of a `uint16_t` shading rate; `max_body_decals` allowed `cap - 1` decals instead of `cap`; and newly created character `SkinnedDecal` stains popped in late or invisible when their `.dds` texture finished streaming asynchronously.
- **Root cause:** Disassembly of `1.0.0.3850` and inspection of all 336 blood `.pae` assets proved six defects: (1) `is_blood_effect_path()` blacklisted `sword`/`blade` substrings even though combat hit blood effects live under `.../sword_slash_blood*.pae` (distinct from weapon-blade stains/drips under `weapon_blood`/`blood_drip`); (2) `EffectLimitManager::Register` (`6279`, `0x034361F0`) enforces `_limitEffectInstanceCount = 5` globally on ground blood decals, immediately deleting older pools once 5 exist; (3) vanilla ground blood decals project a `0.05m` Y-height box (`clone + 0x2D0/+0x2DC`), which misses uneven ground/cobbles, while oversizing Y or setting bit `0x40` (`DISABLE_SLOPE_BLEND`) causes wall/floor barcode striping across 90-degree corners, `clone + 0x3D0` (`_shadingRate`) is `uint16_t`, and linear-space RGB values below `(0.06, 0.008, 0.008)` crush to near-black on dark stone floors; (4) `EffectInstance + 0x78` holds the live emitter list that requires guarding when mutating cloned render data; (5) `SkinnedDecalList::Create` (`692`) compares `size >= cap` before inserting, causing an off-by-one cap (`cap - 1`), and `SkinnedDecalManager::BuildInstanceData` (`6275`) skips decals whose async `.dds` textures are not yet resident (`[tex + 0x48] == 0`) without marking `[actor + 0x10]` dirty again after streaming completes; (6) `SkinnedDecal::MultiHitBloodCount` (`6281`, `0x0731F008`, default `3`) caps multi-hit body splatter stamps independently of `max_body_decals`, and vanilla combat never calls `ClientEffectActorComponent::AddSkinnedDecal` (`6280`, `0x005C49F0`) on the attacker.
- **Fix or workaround:** Added `EffectLimitManager::Register` (`6279`), `ClientEffectActorComponent::AddSkinnedDecal` (`6280`), and `SkinnedDecal::MultiHitBloodCount` (`6281`). In `bsx/lua/blood_physics_runtime.cpp`: narrowed `is_blood_effect_path` while splitting weapon blade stain/drip paths (`weapon_blood_lifetime_scale`/`weapon_blood_opacity_scale`), hooked `6279` (`unlimited_blood_pools`) to bypass 5-pool blood eviction (`pool_evictions_blocked`), scaled only horizontal X/Z (`+0x2CC/+0x2D4/+0x2D8/+0x2E0`) on decals while clamping effective Y depth (`+0x2D0/+0x2DC`) to `[0.18m, 0.28m]` (`[0.18m, 0.25m]` for footprints), preserved native GPU slope blending (clearing bit `0x40` `DISABLE_SLOPE_BLEND`), fixed `uint16_t` `_shadingRate = 0`, added a linear dark-crimson floor, guarded `EffectInstance + 0x78`, added a 2.5 s streaming dirty-flag retry across `6275` and `693` (`popin_refreshes`), fixed `max_body_decals` to `cap + 1` (up to `33`), wired `6281` (`multi_hit_blood_count` `1..5`), added Kliff attacker spatter via `6280` + `1173`/`2761` with immortal `PaStringHeader` capture in `692` and magic UID `0x7A000000..0x7AFFFFFF` auto-fade + `clean_player_blood()`, and added a dedicated `BloodVfxPool` native spawner (`5433`/`3386`/`5981`/`5916`) normalizing spawned pool/wall/footprint XZ sizes directly in `clone + 0x2CC..+0x2E0` via `EffectComponent*` tags (`spawned_blood_scale` `0.15..2.5`, `max_spawned_blood_pools` `32..256`, `clear_spawned_blood()`), with live-actor-following `fx_blood_spurt_a__blood1/2/7` bursts and true boot-sized tapering footprints (`0.28m -> 0.21m`, 8 steps at `0.70m` stride).
- **Check that catches it now:** `cdal validate --check-generated`, `cdal compile`, `cdal docs-check`, `python -m cdal_tools.bsx_api_export --check`, `python/tests/test_pitfalls.py`, `cargo test --workspace`, `bsx_lua` Release build, and `ctest --test-dir build -C Release -R bsx_lua` (Phase 14 tests in `bsx/lua/tests/api9_tests.inc`).
- **Lessons:** Separate combat-hit blood path filters from weapon-blade effect filters, inspect global `EffectLimitManager` (`6279`) eviction caps alongside per-emitter lifetimes, keep ground/wall decal projection depth tightly clamped (`[0.18m, 0.28m]`) with native slope blend intact (never setting `0x40` `DISABLE_SLOPE_BLEND`), normalize spawned GPU decal XZ directly in `clone + 0x2CC..+0x2E0` without double-scaling, and re-dirty `SkinnedDecal` actors across `6275`/`693` while async `.dds` textures finish streaming.

### PF-102: Open-world grass blood missed on layer 0x55 and 0.30 birth scale while EnableVelocityStabilizer and 20x per-bone impulses launched dead ragdolls

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-06, during open-world sloped grass terrain testing on `1.0.0.3850` (ground blood pools missing across kills while flat Test Area stone worked, and killed NPCs launching airborne under realistic combat profiles).
- **Builds:** 1.0.0.3850
- **IDs:** 381, 385, 3386, 5433, 5873, 5916, 6181, 6190, 6197, 6198, 6199, 6201, 6243, 6244
- **What broke:** On sloped grassy open-world terrain, `BloodVfxPool` floor and corpse blood pools disappeared or shrank to tiny specks while flat Test Area stone rendered pools normally; cleaving multiple enemies or killing an enemy dropped kill blood pools; and killed NPCs flew away even on realistic physics profiles with `unclamp_speed = false` and `ragdoll_lift <= 0`.
- **Root cause:** Binary audit of `1.0.0.3850` proved ten compounding defects across blood raycasting/projection and Havok kill impulses: (1) `PhysicsQuery::CollectHitsByMode` (`5916`) layer `0x55` (`Query_Terrain`, mask `0x0034442000947EB0`) includes `0x25: RagdollDynamicDead` and small clutter (`0x05/0x0A/0x0C`), snapping corpse/kill pools onto floating dead limbs or failing 4x8 cm actor-step exits with zero fallback, whereas `0x56` (`Query_TerrainIgnoreSmallObject`, `0x0010440000946A90`) and `0x43` (`Query_LandscapeCategory`, `0x00000400001000F0`) exclude dead ragdolls and small clutter natively; (2) clamping ground decal `scaleY` to `[0.18m, 0.28m]` (`+-9..14 cm`) fell short of `15..35 cm` open-world grass canopies and 20-35 deg terrain slopes, and `BloodVfxPool` ground decals did not force `OBJECT|GRASS|TERRAIN` (`0x00B`) when `decal_all_surfaces` was off; (3) `CorpseBleedPool` spawned with `ID 3386` local scale `0.30` expecting `2.5 s` growth, permanently freezing GPU decals emitted at `t = 0` to `30%` diameter (`0.21..0.30m`); (4) sub-emitter normalization against `max(asset_native_xz, eff_max_xz)` collapsed inner `decal1` puddles to `5 cm` and double-shrank `0.4..0.5m` `decal4` emitters, while a single global `last_hit_blood_spawn_ms` dropped multi-target cleaves and `NotifyDead` (`6201`) kill blood after `HandleTargetResult` (`381`); (5) `Ragdoll::EnableVelocityStabilizer` (`6190`) is Pearl Abyss's anti-flyaway velocity spike clamp (`0x38E0220`, NOT a corpse freeze timer), yet `never_freeze = true` wrote `0` to `6190`; (6) `detour_client_notify_dead` Branch B added unconditional `+0.6f * launch_sc` upward lift and broadcast raw `N*s` per bone across all ~20 ragdoll bodies (`~20x` amplification vs normalized `RagdollImpulse::Execute` `6244`); (7) `impulse_mode == 1` (`Limb-Whip`) added an extra `+35%` of whole-body `desc.mag` onto one bone after `orig()` already delivered `100%`; and (8) deferred living `PendingFlinchJob`, `PendingFallJob`, and `PendingBoneImpulse` (`900 ms` TTL) fired unpurged onto freshly killed zero-stiffness corpses.
- **Fix or workaround:** In `bsx/lua/blood_physics_runtime.cpp`: switched blood raycasts from `0x55` to `0x56` with `0x43` secondary raycast fallback and ground-position fallback for floor/corpse pools; split `scaleY` clamps by surface (`[0.55m, 0.75m]` floor/corpse/vanilla ground, `[0.35m, 0.50m]` footprints, `[0.20m, 0.30m]` walls) with `0x40` (`DISABLE_SLOPE_BLEND`) kept off and `0x00B` (`OBJECT|GRASS|TERRAIN`) enabled on `BloodVfxPool` floor/corpse/footprint decals; spawned `CorpseBleedPool` at full `1.0` scale (`1.10..1.55m` base); fixed sub-emitter normalization (`<= 1.05f` native direct normalization and `0.48x` inner puddle floor on `decal1`) and `HitFloorPool` base diameters (`0.65..1.15m`); replaced global `last_hit_blood_spawn_ms` with a 16-slot per-`target_key` cooldown ring (`130 ms` hit, `250 ms` kill dedup bypassing non-kill cooldown); restricted `EnableVelocityStabilizer` (`6190`) disabling to `unclamp_speed` only; added two-phase mass-proportional `seh_apply_ragdoll_body_delta_vel` (using `PhysicsWorldReader` `6243` `vt+0x0C8` `getBodyMass` clamped `[0.3, 60.0]` kg) and removed unconditional `+0.6f` lift in Branch B; calibrated living flinch/fall impulses as `living_only` delta-V/bone jobs and purged all pending living flinch/fall/bone impulses on death (`6201`). In `bsx/lua/havok_powers_runtime.{hpp,cpp}`: added `living_only` death checks and `cancel_pending_bone_impulses`, and made `Limb-Whip` momentum-conserving (`0.82x` native + mass-capped `<= 0.15x` off-center whip).
- **Check that catches it now:** `cdal docs-check`, `python/tests/test_pitfalls.py`, `python/tests/test_docs.py`, `bsx_lua` Release build, and `ctest --test-dir build -C Release -R bsx_lua`.
- **Lessons:** Inspect Havok query layer bitmasks (`0x56` vs `0x55`) so ground decal casts never hit `RagdollDynamicDead`; calibrate decal `scaleY` separately for sloped grass terrain vs thin walls while relying on GPU slope blend (`0x40` off); never spawn single-emission GPU decals scaled down expecting post-spawn growth; verify global flag semantics (`EnableVelocityStabilizer` `6190`) before coupling them to corpse freeze timers; and always apply mass-proportional delta-V (or normalized whole-body impulse) while purging living hit impulses when an actor dies.

### PF-103: SkinnedDecal emissive glow and X-axis roll projection on Kliff plus sprint-gated bloody footprints

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-06, during open-world combat testing on `1.0.0.3850` (bright glowing neon-red slash outlines appeared on Kliff's upper back, helmet, left elbow, and belt on melee hits even without taking damage, and bloody footprints never spawned).
- **Builds:** 1.0.0.3850
- **IDs:** 692, 694, 695, 5916, 6180, 6181, 6275, 6280
- **What broke:** Injecting attacker blood spatter onto Kliff via `ClientEffectActorComponent::AddSkinnedDecal` (`6280`) rendered sharp glowing neon-red slash-outline lines across Kliff's upper back, helmet, left elbow, and belt instead of dark crimson blood spatter on his front chest, forearms, and thighs; scaling body blood lifetimes stretched enemy hit-cut emissive outlines; setting `body_wet_gloss` forced permanent neon-red emissive glow on body decals; and `bloody_footprints` produced zero footprints whenever `sprint_bump_trips` was off.
- **Root cause:** Reflection and disassembly of `1.0.0.3850` proved five distinct defects: (1) `SkinnedDecalDynamicProperty::_emissiveIntensity` (`0x031EA612`, outer `+0x6C` / inner `[sub28 + 0x44]`) and `SkinnedDecalProperty::_emissiveTintColor` (`0x031EE392`, `[mat + 0x1E0]` -> `out_gpu_inst + 0x64`, with `_decalEmissiveTexture` slot 4 valid bit `0x10` in `out_gpu_inst + 0x58`) were mislabeled as wetness/wet gloss: `arg7` (`desc_78 + 0x48` -> `elem + 0x88`) in `AddSkinnedDecal` (`6280`) and `UpdateMaterialFade` (`694`) is `emissive_fade_duration_ms`, so passing `wet_ms = 45,000 ms` on Kliff spatter (and scaling `desc_78 + 0x48` by `stain_scale` in `692` or writing `body_wet_gloss` into `out_gpu_inst + 0x64` in `6275`) held the fresh-cut emissive layer at full neon-red glow; (2) `drain_player_spatters_on_frame` swapped Euler axes, feeding the `+-180 deg` `roll` into `xf.quat[0]` (X-axis pitch) instead of Z-axis roll, flipping `BuildDecalMatrix` (`0x031EAAE0`) projection `R * (0,0,1)` backward/up/down while `xf.scale[2] = 0.50..0.72m` pierced straight through Kliff's ~24 cm torso onto his back, helmet (`zone 4`), elbow, and belt; (3) `capture_blood_mi_name` matched any `"blood"` substring without restricting to standard crimson `skinneddecal_blood_001a..006a` / `007`; (4) `out.on_physics_frame` in `bsx/lua/cdal_adapter.cpp` gated `seh_read_client_player_pos` behind `get_ragdoll_sprint_bump_trips()` alone, starving `bloody_footprints` with `has_player_pos = false`; and (5) `fx_blood_common_a_tpl__foot_l/r.action.effect` carries a second `1.0m` blob emitter (`cdem_standard_blood_decal_center_01a`) plus `_limitEffectInstanceCount = 5`, whereas `fx_action_footprint_mud_a__human_left/right.action.effect` (`limit = 0`) is a clean single-emitter human bootprint (`0.21..0.24m x 0.35..0.42m`).
- **Fix or workaround:** In `bsx/lua/blood_physics_runtime.cpp`: passed `arg7 = 1ULL` (`1 ms`, avoiding `0.0f/0.0f = NaN` in `694` `0x005B587F..0x005B5937`), unconditionally zeroed `out_gpu_inst + 0x64` (`_emissiveTintColor`), cleared bit `0x10` of `out_gpu_inst + 0x58`, and zeroed `[sub28 + 0x44]` on injected player spatter (`uid 0x7A000000..0x7AFFFFFF` at `SkinnedDecalData + 0x50` in `6275` and `GameSkinnedDecalElement + 0x70` in `694`); restricted `capture_blood_mi_name` to `skinneddecal_blood_00*` (rejecting `yellow`/`rapier`/`bridge`/`titan`/`finish`/`emissive`/`fire`/`ice`/`electric`/`bismuth`); left `desc_78 + 0x48` untouched at vanilla `1.0x` in `detour_try_create_decal`; removed the `out_gpu_inst + 0x64` write from `body_wet_gloss` in `seh_tune_body_blood_gpu_instance`; fixed Kliff spatter quaternion composition (`q_flip_y180 * q_yaw_y * q_pitch_x * q_roll_z`) to project strictly front-to-back along `-Z` from just outside the front surface (`z = 0.20..0.28m`) with shallow depth `xf.scale[2] = 0.16..0.22m` across front chest, forearms, and thighs only (no helmet zone). In `bsx/lua/cdal_adapter.cpp`, `bsx/lua/blood_physics_runtime.{hpp,cpp}`, `bsx/lua/host.hpp`, and `bsx/lua/modules.cpp`: fed `seh_read_client_player_pos` whenever `get_ragdoll_sprint_bump_trips() || get_blood_footprints()`; switched `FootprintL/R` to `fx_action_footprint_mud_a__human_left/right.action.effect` matched by spawn tag (`kind = 4`) in both `detour_apply_spawn_params` (`6180`) and `detour_emitter_init` (`6181`) with crimson recolor `(0.24, 0.003, 0.003)` (+ active blood tint), tapered opacity `2.0 -> 0.55`, decal flags `(df & ~0x040u) | 0x02Fu`, `scaleY [0.40, 0.50]`, `25s * pool_life` duration, expanded pool + recent kill-site arming, `0.62m` stride, `py` raycast fallback, and `footprints_spawned` telemetry in `game.blood.status()` / `game.blood.settings()`.
- **Check that catches it now:** `cdal docs-check`, `python/tests/test_pitfalls.py`, `python/tests/test_docs.py`, `bsx_lua` Release build, and `ctest --test-dir build -C Release -R bsx_lua` (`api9_tests.inc`).
- **Lessons:** Verify reflection names for every GPU instance color/fade field before labeling it (`_emissiveTintColor` + `_emissiveIntensity` vs PBR wetness), verify quaternion axis order and orthographic `znear`/`zfar` projection depth against `BuildDecalMatrix` (`0x031EAAE0`), decouple shared frame-position inputs from unrelated feature flags, and match non-`"blood"` native decal templates by spawn tag in both `ApplySpawnParameters` (`6180`) and `EmitterInit` (`6181`) so wildcard cloning activates cleanly.

### PF-104: Overlay 250ms widget snap-back, save-load tweak wipes, batch-setter early aborts, and combat ragdoll motor hook gaps

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-06, during end-to-end verification of BSX Overlay sliders/dropdowns, save-load persistence, and all 4-tab combat, ragdoll, and blood controls on `1.0.0.3850` (sliders snapping back to old values while dragging, active settings silently resetting after save-load, passive/pacified Test Area targets bypassing hitstop/camera/speed hooks, `bypass_fatal_bleedout` missing direct stat writes, and Mode 3 hit-reaction stripping still letting stagger animations and pushbacks play).
- **Builds:** 1.0.0.3850
- **IDs:** 381, 385, 2302, 2346, 5873, 6184, 6185, 6201, 6202, 6203, 6204, 6250, 6251, 6252, 6253, 6254, 6255, 6256, 6257, 6260, 6261, 6262, 6263, 6264, 6265, 6267, 6282, 6283
- **What broke:** Dragging BSX Overlay sliders or clicking checkboxes/combos snapped widgets back to stale values on the 250 ms telemetry tick; save-loads and fast travels wiped native blood/physics/ragdoll overrides without reapplying active `gameplay_tweaks`; a single unavailable or conflicting field in `game.blood.set_settings`, `game.physics.set_destruction`, or `game.physics.set_ragdoll_tuning` aborted the rest of the batch (including swapping `player_only` and `npc_only` in one call); `bypass_fatal_bleedout` missed lethal HP writes routed through `StatusComponent::ApplyStatValue`; `frame0_death_ragdoll` could be rejected by `EnablePenetrationCheck` (`6185`) on frame 0 and dropped locking/impulses when `RequestPreset` returned `0` on an already-ragdolled target; passive or pacified Test Area targets ignored `suppress_kill_slowmo`/`suppress_finisher_camera` (`all_combat`), `player_attack_anim_speed`, `player_recovery_speed`, and `npc_hit_reaction_speed`; `reduce_hit_reactions` Mode 3 restored `hit_entry + 0x1C0` flags before the caller copied them, lost `ActionRestriction` type lookups after 30 s cache expiry, skipped `BuffedActionRestriction` (`ar_type == 1`), and did not zero `CalcDuration` (`6255`) or `BuildPushback`/`ConsumePushback` (`6256`/`6257`); and active ragdoll motor sliders (`motor_tau_scale`, `motor_damping_scale`, `motor_max_force_scale`, `hierarchy_gain_scale`) did not live-refresh existing ragdolls or restore cached motors cleanly on reset. Read-only panels and Visual Flow hooks could also call absent setters. Free Fly showed success after refusal, and changing the HUD hotkey left its old binding active.
- **Root cause:** Full-stack audit of BSX Overlay, BSX Lua host, and `1.0.0.3850` disassembly uncovered ten root defects: (1) `BSX.Overlay`'s `App::frame()` ran ahead of `BSX.Lua` on `BSX_EVENT_FRAME`, cleared `refreshed = {}`, and called `snapshot()` on the same submission frame before `BSX.Lua` drained `ui_actions` (overwriting `bsx/overlay/ui.cpp`'s already-mirrored optimistic widget edits back to pre-click values until the next 250 ms poll), while `bsx/lua/ui.cpp`'s `set_value_locked` left stale `ui_actions` queued and paused Lua panels remained interactive; (2) `state_receive` called `reset_world_observers()` on `BSX_EVENT_SAVE_LOAD`/`TITLE_SCREEN`/`LOAD_REQUEST` (and `reset_server_queue()` duplicated `blood_physics_runtime::reset()`), wiping native runtime settings without reapplying active `gameplay_tweaks` on the next `BSX_EVENT_WORLD_READY`; (3) `blood_set_settings`, `physics_set_destruction`, and `physics_set_ragdoll_tuning` returned early on the first runtime setter failure and applied `player_only` before `npc_only`, while `physics_reset_ragdoll_tuning` and `physics_reset` never cleared cached runtime state (`pow_cache`, `hier_cache`, `body_prop_entries`, cooldown rings); (4) `StatusComponent::ApplyStatValue` (`6282`, `0x019E2CE0`, 10-arg `void __fastcall`) checks `byte [dmg_ctx+0x4F] == 0` (`0x019E3144`) independently of `ApplyStatDelta` (`385`), and `dmg_ctx` (`[TLS[0x260] + 0x2E0]`) can be shared across worker threads without a refcounted guard; (5) `detour_client_notify_dead` (`6201`) called `RequestPreset` (`2346`) without synchronously clearing `EnablePenetrationCheck` (`6185`), locked dead controllers only after `orig(NotifyDead)` could reset them, and treated `accepted == 0` on already-ragdolled actors as failure; (6) hidden OR-gates coupled `frame0_death_ragdoll`, `instant_free_fall`, `no_kill_animations`, and `bypass_fatal_bleedout`, while `suppress_kill_slowmo`/`suppress_finisher_camera` (`all_combat`) only hooked frame events (`6202`-`6204`) without suppressing hitstop (`2302`/`6267`) or camera locks (`6262`-`6265`); (7) `should_suppress_combat_fx`, `should_suppress_frame_event_for_actor`, and `apply_effective_anim_speed` gated strictly on `IsInBattle`, which stays `false` when striking passive or pacified NPCs; (8) `PostProcessTargetHitEffects`'s (`6253`) sole caller (`0x02CA6853`) copies `[hit_entry + 0x1C0]` via `vmovups` after return, so restoring `saved_flags` undid the mask, while `ActionRestriction::ShouldPlayReactionAnim` (`6254`) and `CalcDuration` (`6255`) lacked direct `ActionRestrictionOrderInfoManager::Lookup` (`6283`, `0x00591210`) resolution, ignored `ar_type == 1`, and Mode 3 did not install/apply `CalcDuration` (`6255`) or `BuildPushback`/`ConsumePushback` (`6256`/`6257`); (9) `havok_powers_runtime` only scaled `Pow`/`Hier` motors on state entry (`6250`/`6251`) with a 64-slot cache, skipping live-refresh on `OnContactImpulseSetup` (`6252`) and slider updates and leaving stale world pointers in `pow_cache`/`hier_cache` across save-loads; and (10) `havok_physics_ragdoll_blood` Lua state persisted stale rev-3 profiles and lacked master-switch dirty-tracking and widget sync guards. The examples treated saved preferences as applied settings and assumed all requested functions were present.
- **Fix or workaround:** Added two game-code-proven IDs: `StatusComponent::ApplyStatValue` (`6282`) and `ActionRestrictionOrderInfoManager::Lookup` (`6283`). In `bsx/overlay/{plugin,ui}.cpp` and `bsx/lua/{ui,host,console}.cpp` + `host.hpp`: added `submitted_to_lua` + `deferred_refresh` in `bsx/overlay/plugin.cpp` to skip the same-frame pre-Lua `snapshot()` and refresh on the following frame after `BSX.Lua` drains `ui_actions`, added paused-panel read-only guards and optimistic `is_paused` sync in `bsx/overlay/ui.cpp`, cancelled stale pending `ui_actions` inside `bsx/lua/ui.cpp`'s `set_value_locked`, added multi-command console draining and stop-all-before-load-all `:reload-all` in `bsx/lua/console.cpp`, preserved active persistent `gameplay_tweaks` across save-load and reapplied them in deterministic two-pass order on `BSX_EVENT_WORLD_READY` (skipping transient Wave-B session keys), and added `Requirements::{reset_ragdoll_runtime,reset_physics_runtime}` invoked on script unload/pause/reset. In `bsx/lua/modules.cpp` and `cdal_adapter.cpp`: refactored `blood_set_settings`, `physics_set_destruction`, and `physics_set_ragdoll_tuning` to validate all Lua arguments upfront, apply `player_only`/`npc_only` false-before-true, and apply all fields best-effort without early abort; deduplicated `reset_server_queue` vs `reset_world_observers` and `set_ragdoll_{no_kill_animations,reduce_hit_reactions}` delegation; and wired `reset_ragdoll_runtime`/`reset_physics_runtime`. In `bsx/lua/blood_physics_runtime.{hpp,cpp}`, `combat_anim_runtime.{hpp,cpp}`, and `havok_powers_runtime.cpp`: hooked `6282` with lock-free-across-`orig` refcounted `ScopedDmgCtxFatalBypass` and synchronous refcounted `ScopedPenetrationBypass` around `2346`; decoupled hidden OR-gates and pre-armed dead ragdoll locks in `6201` while handling already-ragdolled targets; added timestamped combat/lethal activity tracking plus attack-action detection so passive/pacified Test Area targets trigger `all_combat` suppression, hitstop/camera suppression (`2302`/`6262`-`6267`), and anim speed hooks (`6260`/`6261`); kept `hit_entry + 0x1C0` masked on return in `6253`, resolved `ActionRestrictionOrderInfoManager::Lookup` (`6283`) for both `ar_type == 0` and `1`, and wired Mode 3 into `6255`/`6256`/`6257`; expanded `havok_powers_runtime` motor caches to 256 slots with vtable liveness checks, generation-tracked live slider refresh via `6252`, safe live-restore on `reset_ragdoll()`, and pointer-safe clear on save-load `reset()`. Updated `bsx/lua/examples/havok_physics_ragdoll_blood` to rev-4 schema with clean toggle/preset sync and mock E2E verification. Check availability and return values before reporting success. Rebind the HUD key on change and use actual viewport and measured text dimensions. God Mode ignores a late save replay when an existing world is ready. Panels and generated rules retain rejected hook removals for retry.
- **Check that catches it now:** `cdal validate --check-generated`, `cdal compile`, `cdal docs-check`, `python/tests/test_pitfalls.py`, `python/tests/test_docs.py`, `bsx_lua` Release build, `ctest --test-dir build -C Release --output-on-failure` (including batch-setter, `player_only`/`npc_only` swap, reset-runtime, and save-load reapply tests in `bsx/lua/tests/api9_tests.inc`), and `bsx-lua-run.exe` mock E2E tests. The panel example tests drive declined actions, read-only hooks and HUD controls. The Flow Builder tests and the Rust scaffold test check that generated hooks go through the approval guard. They also cover late save replay and retaining the handle when a removal fails. Follow-up tests in `bsx_lua_ui` and `bsx_overlay_model` cover two stale UI failures. **Save & Reload** used to write truncated or unchanged settings back to disk. The editor now omits oversized fields and queues only edits. A colon in a display name could also turn Pause into Reload. The sidebar now reads structured Lua status rows.
- **Lessons:** Defer the overlay panel `snapshot()` by one frame after submitting queued UI actions (`submitted_to_lua` + `deferred_refresh`) so an early `BSX_EVENT_FRAME` subscriber does not overwrite optimistic edits before `BSX.Lua` processes them, and cancel stale queued actions when Lua sets widget values programmatically; keep save-load runtime teardown separate from script override ownership so persistent `gameplay_tweaks` reapply automatically on `BSX_EVENT_WORLD_READY`; validate batch Lua tables completely before mutating and apply runtime setters best-effort with false-before-true ordering for mutually exclusive flags; check every caller of a mutated output struct (`PostProcessTargetHitEffects` copying `[hit_entry+0x1C0]` after return) and every alternate HP-write funnel (`ApplyStatValue` `6282` alongside `ApplyStatDelta` `385`); and never gate combat hooks solely on `IsInBattle` when players fight passive or pacified NPCs.

Offline checks also found that loading a save dropped active gameplay hooks, a rejected setter could look successful and an invalid pack could leave partial changes. The world-ready pass replayed direct tweaks alone. Hook composition discarded native setter results. Pack processing validated later sections after applying earlier ones.

Recompose active hooks after restoring persistent tweaks, propagate refused setters to Lua and roll back failed registration edits. Check all fatal pack structure errors before writes or preview replacement. The offline `bsx_lua_api4` cases cover world changes, rejected hook edits and malformed packs.

### PF-105: SpawnByEvent mud footprints rendered zero particles and unconfirmed TargetResult or CanActorsCollide calls triggered phantom 0-HP NPC hits

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-06, during live testing of `havok_physics_ragdoll_blood` on `1.0.0.3850` (bloody footprints incremented `footprints_spawned` while rendering zero ground marks, and unhit bystander NPCs standing nearby or behind Kliff played phantom 0-HP hit flinches/trips during melee swings).
- **Builds:** 1.0.0.3850
- **IDs:** 381, 5433, 5561, 5563, 6180, 6181, 6253, 6279
- **What broke:** Walking out of blood pools incremented `footprints_spawned` with zero visible bootprints on the ground; ground decals that had `GRASS` (`0x02`) or `CHARACTER` (`0x10`) newly added by emitter overrides could still be skipped by the grass decal pass; and swinging near or past other NPCs could cause unhit bystanders (even behind Kliff, losing 0 HP) to visibly flinch or trip.
- **Root cause:** PAZ asset inspection and `1.0.0.3850` disassembly proved two independent contract defects plus three supporting runtime races: (1) `fx_action_footprint_mud_a__human_left/right.pae` sets `_emitterSpawnType = 2` (`SpawnByEvent` at `EmitterData + 0x19C`), which makes `EffectEmitterInstance::Init` (`6181`, `0x0342C230`) set `[emitter_inst + 0x61] |= 0x02` so runtime tick (`0x035665B0`) skips time-based emission (static `SpawnWorldEffect` `5433` pushes zero footstep events, emitting 0 particles), compounded by a discarding `_alphaTestSpline`, OOB `_initialSequenceIndex = 2`, and `nonetexture0xffffffff.dds`; meanwhile native `fx_blood_common_a_tpl__foot_l/r.action.effect` (`SpawnByTime`, flat alpha test, `blendMode = 3`) carries a second `1.0m` center-blob emitter (`ev_id = 0x48EF666D` vs `foot_l = 0x3A39CE4C` / `foot_r = 0x02672D49`), `_limitEffectInstanceCount = 5` (`6279`), and darker `foot_r` RGB (`0.1301, 0.0006, 0.0006`); (2) `spawn_native_blood_vfx_on_frame` cleared `t_blood_vfx_spawn_tag` before `register_blood_vfx_comp_tag`, leaving a tagless async window, and `EffectEmitterInstance::Init` (`0x0342C946..0x0342C9DB`) latched `[emitter_inst + 0x61]` bit `0x20 == 0` from `(orig_decal_flags & 0x12) != 0` before `detour_emitter_init` mutated `clone + 0x324`; (3) `SendAttackTargetAck` (`0x02CA67A0`) still sends `TargetResult` packets to `HandleTargetResult` (`381`, `0x00552190`) for non-damaging/rejected hitbox overlaps (`decoded_result + 0x0C` in `0..4`, `+0x1C` bit 0 `== 0`, 0 HP lost), yet `detour_handle_target_result` never checked `+0x1C & 1`, `+0x0C >= 5`, `+0x04 & 1`, or `attacker_key == pkey` (nor did `detour_post_process_target_hit` `6253` check `hit_entry + 0x1D8 & 1`), unconditionally queueing `PendingFlinchJob` (`UpperBodyHitRagdoll` + chest/head Havok impulse) and combat blood on unhit bystanders; and (4) `CanActorsCollide`'s (`5561`/`5563`) caller (`0x00C036D0`) calls it even when capsule overlap is `0.0`, while `detour_can_actors_collide` triggered `sprint_bump_trips` without checking `orig != 0`, melee attack state, 3D distance, or forward velocity cone.
- **Fix or workaround:** In `bsx/lua/blood_physics_runtime.cpp`: switched `BloodVfxKind::FootprintL/R` to native `fx_blood_common_a_tpl__foot_l/r.action.effect` (`target_max_diam` `0.50 -> 0.45` with `_emitterScale = 0.7`, `asset_native_xz = 0.60`, opacity `1.8 -> 0.55`), added `seh_suppress_footprint_center_emitter` in `detour_emitter_init` (`6181`) to disable Emitter 1 (`ev_id == 0x48EF666D` or neither `0x3A39CE4C` nor `0x02672D49`) via `[emitter_inst + 0x61] &= ~0x01` and cloned count/life/opacity/scale zeroing, normalized `foot_r` RGB to match `foot_l` (`0.235, 0.0015, 0.0015` * blood tint), synced `[emitter_inst + 0x61]` bit `0x20` when overrides newly add `0x02 | 0x10`, kept `t_blood_vfx_spawn_tag` live across `register_blood_vfx_comp_tag` with `"__foot_"` path fallbacks across `6180`/`6181`/`6279`, and bypassed `_limitEffectInstanceCount = 5` in `detour_effect_limit_register` whenever `bloody_footprints` is active. Added `seh_read_decoded_hit_info` in `detour_handle_target_result` (`381`) gating `record_combat_activity`, `seh_mask_decoded_result`, `enqueue_combat_blood_events`, `heavy_hit_trips`, and `PendingFlinchJob` on `hit_confirmed` (`+0x1C & 1`, `+0x0C >= 5`, `+0x04 & 1`, non-self `attacker_key`), plus `attacker_key == pkey` for player heavy trips and flinches; tightened `detour_can_actors_collide` (`sprint_bump_trips`) to require `orig != 0`, `!combat_anim_runtime::is_actor_in_attack_action(player_actor)`, `horiz_dist <= 1.25m`, `|dy| <= 1.20m`, and forward velocity alignment `dot > 0.55`. In `bsx/lua/combat_anim_runtime.cpp`: gated `detour_post_process_target_hit` (`6253`) on `(*(uint8_t*)(hit_entry + 0x1D8) & 1) != 0` while preserving bit `0x01` when masking reaction bits `0x10 | 0x04 | 0x02 | 0x20`.
- **Check that catches it now:** `cdal docs-check`, `python/tests/test_pitfalls.py`, `python/tests/test_docs.py`, `bsx_lua` Release build, and `ctest --test-dir build -C Release --output-on-failure`.
- **Lessons:** Check `_emitterSpawnType` (`SpawnByTime` vs `SpawnByEvent`) and per-emitter hashes (`ev + 0x17C`) before selecting native `.pae` templates for static `SpawnWorldEffect` spawns, keep `[emitter_inst + 0x61]` pass latches synchronized after mutating `clone + 0x324`, gate `HandleTargetResult` (`381`) and `PostProcessTargetHitEffects` (`6253`) strictly on server hit-confirmation bits (`+0x1C & 1` / `+0x1D8 & 1`, `hit_enum >= 5`, `raw_flags & 1`), and verify caller overlap geometry plus attacker state in `CanActorsCollide` (`5561`) before queueing proximity trips.

### PF-106: EmitterVariationData alias hash zeroed all footprint emitters while Limb-Whip, stacked death impulses, and Frame-0 depenetration catapulted dead ragdolls

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-07, during live testing of `havok_physics_ragdoll_blood` after PF-105 on `1.0.0.3850` (bloody footprints remained invisible despite `footprints_spawned > 0`, and normal melee kills unexpectedly launched or catapulted enemy ragdolls across the battlefield even on grounded profiles).
- **Builds:** 1.0.0.3850
- **IDs:** 381, 694, 2302, 5873, 5884, 6146, 6181, 6183, 6197, 6198, 6199, 6201, 6243, 6244, 6247, 6256, 6257, 6267
- **What broke:** Native `fx_blood_common_a_tpl__foot_l/r.action.effect` bloody footprints rendered zero visible marks after PF-105; normal melee kills on realistic profiles launched dead NPCs unpredictably across yards or up into the air; and a 124-setting end-to-end audit uncovered six secondary setting contract gaps (`reset_blood` leaving `spawned_blood_scale` and footprint stride state stale, `decal_fade_scale` slowing emissive fade at `elem + 0xC0`, `HitFloorPool` scaling by `splatter_scale` instead of `pool_scale`, `world_gravity_dirty` missing an address-resolution retry in `on_game_frame`, `ApplyPreset` forcing `transition_time = 0` under `frame0_death_ragdoll` when `instant_free_fall` was off, and Mode 3 `reduce_hit_reactions` / Mode 2 `suppress_kill_slowmo` silently clobbering explicit non-1.0 `hit_pushback_scale` / `player_hitstop_scale` / `npc_hitstop_scale` sliders).
- **Root cause:** Binary inspection of `1.0.0.3850` and full-stack C++ audit proved five root defects: (1) `EmitterVariationData + 0x17C` is `pa_hash(_alias)` (NOT `_emitterDataName` hash), and both emitters in `fx_blood_common_a_tpl__foot_l/r.pae` leave `_alias` empty (`""`), so `[ev + 0x17C]` read `0x00000000` on BOTH Emitter 0 (`foot_l`/`foot_r`, `_emitterVariationID = 0`, `_isOverrideEmitter = 0`) and Emitter 1 (`cdem_standard_blood_decal_center_01a`, `_emitterVariationID = 1`, `_isOverrideEmitter = 1`); PF-105's fail-closed whitelist in `seh_suppress_footprint_center_emitter` therefore suppressed Emitter 0 alongside Emitter 1 (`[emitter_inst + 0x61] &= ~0x01`, zeroing count/life/opacity/scale on every footprint emitter), while `detour_emitter_init` (`6181`) lacked the `comp + 0xD0` effect-path fallback used by `detour_effect_limit_register`; (2) `impulse_mode == 1` (`Limb-Whip` in `RagdollImpulse::Execute` `6244`) redirected whole-body impulse magnitude (`0.82x`, up to hundreds of `N*s`) into Havok point mode (`PointImpulseWeights` `0x03F024E0`, concentrating ~45% onto a single `2..6 kg` limb bone) plus an extra `bmass * 3.0` off-center whip, generating `15..40 m/s` single-bone velocity spikes that dragged the ragdoll skeleton through the air; (3) `ApplyHitDirectionImpulse` (`6197`) scaled `min_speed`/`max_speed` by `death_launch_scale` and pushed a `0x38`-byte impulse command onto `[ctrl + 0x378]` via `RagdollController::ApplyImpulse` (`6247`, `0x038E7C70`) for async execution inside `RagdollController::Tick` (`5873`), where `RagdollImpulse::Execute` (`6244`) then re-multiplied by `ragdoll_impulse_scale`, while `detour_client_notify_dead` (`6201`) Branch B stacked `death_launch_scale * ragdoll_impulse_scale * horizontal_scale` (`2.6 m/s` base) and Branch A (active flinch/fall kills) fired an unscaled raw `ApplyHitDirectionImpulse(comp, 2.0, 8.0)` on top of residual flinch velocity (compounded by `hit_flinch`'s `4.0/2.5 N*s` clamp floor and `heavy_hit_trips`'s `0.55x`/`0.30x` fall velocity); (4) newly spawned Frame-0 dynamic ragdolls experienced single-tick Havok depenetration spikes against adjacent NPC capsules, corpses, or geometry with no short post-spawn bone linear speed clamp (`PhysicsWorldReader::vt+0x098` `getBodyVelocity` / `vt+0x0A0` `getBodyLinearVelocity` -> `PhysicsWorldWriter::vt+0x2C8` raw `setBodyLinearVelocity`, avoiding `vt+0x0A8` which multiplies by global time scale); and (5) `seh_prepare_fade694` (`694`) scaled both `elem + 0xBC` and `elem + 0xC0` (`_emissiveIntensity` fade), `HitFloorPool` multiplied by `splat_sc` instead of `pool_sc`, `reset_blood` and `set_blood_settings` omitted `spawned_blood_scale` / footprint stride reset, `detour_apply_ragdoll_preset` (`6183`) zeroed `transition_time` even when `instant_free_fall` was false, `set_ragdoll_impulse_scale` redundantly hooked `EnqueueImpulse` (`6146`), and `combat_anim_runtime.cpp` unconditionally zeroed `hit_pushback_scale` (`6256`/`6257`) under Mode 3 and `player_hitstop_scale`/`npc_hitstop_scale` (`2302`/`6267`) under `suppress_kill_slowmo == 2` even when explicitly set below `1.0`.
- **Fix or workaround:** In `bsx/lua/blood_physics_runtime.{hpp,cpp}`: rewrote `seh_suppress_footprint_center_emitter` to read `_emitterDataName` (`ev + 0x40` `StaticStringA` double-deref with `is_canon_ptr` checks on both hops), `_isOverrideEmitter` (`ev + 0x50`), and `_emitterVariationID` (`ev + 0x6C`), positively suppressing ONLY Emitter 1 (`contains_ci(name, "blood_decal_center") || (ev_var_id == 1u && is_override != 0u)`) while leaving Emitter 0 completely untouched, and added `seh_copy_effect_path_from_comp_d0` fallback in `detour_emitter_init` (`6181`). Added cross-runtime death-launch correlation (`thread_local t_in_death_launch_impulse`, `t_current_ragdoll_tick_ctrl`, and a 16-slot `recent_death_launches` ring bound in `detour_ragdoll_tick` `5873` and consumed in `6244`) so `ragdoll_impulse_scale` never double-stacks onto `death_launch_scale`; unified Frame-0 Branch A and Branch B in `detour_client_notify_dead` (`6201`) to clamp residual flinch/fall bone speed (`<= max(2.2, 2.8 * launch_sc)` m/s when `!unclamp_speed`) and apply a single `dv_h = clamp(0.65 * launch_sc * h_sc, 0, 18)` push; added a 3-tick post-spawn Frame-0 bone linear speed clamp (`<= max(5.0, 5.5 * launch_sc)` m/s via two-phase Reader `vt+0x098` -> Writer `vt+0x2C8` raw linear velocity); removed the `4.0/2.5 N*s` clamp floor on `hit_flinch` (`3.0x`/`1.5x`, skipping `<= 0.01`); tamed `heavy_hit_trips` (`0.35x` horizontal, `0.15x` vertical); restricted `seh_prepare_fade694` (`694`) to `elem + 0xBC` only; scaled `HitFloorPool` by `spawned_blood_scale * pool_scale`; updated `reset_blood()` and `set_blood_settings()` for `spawned_blood_scale` and footprint stride reset; retried `resolve_physics_world_addrs_locked()` for `world_gravity_dirty` in `on_game_frame`; restricted `transition_time = 0.0f` in `detour_apply_ragdoll_preset` (`6183`) to `instant_free_fall` only; and removed the redundant `6146` hook in `set_ragdoll_impulse_scale`. In `bsx/lua/havok_powers_runtime.{hpp,cpp}`: updated `detour_ragdoll_impulse_execute` (`6244`) to respect `consume_death_launch_impulse_guard(rd)`, apply `horizontal_scale` cleanly to horizontal components, cut `Limb-Whip` (`impulse_mode == 1`) point factor from `0.82f` to `0.42f` with pre-`orig` mass-based cap and post-`orig` single-body linear speed clamp (`<= 4.5 * max(0.5, eff_scale)` m/s via Reader `vt+0x0A0` -> Writer `vt+0x2C8` when `!unclamp_speed`), lowered extra whip cap to `min(0.10 * |orig_mag|, clamp(bmass, 1, 20) * 1.1)`, and exported `ensure_ragdoll_impulse_hook`. In `bsx/lua/combat_anim_runtime.cpp`: updated `detour_build_pushback`/`detour_consume_pushback` (`6256`/`6257`) and `detour_get_hitstop_speed_scale`/`detour_build_hitstop_window` (`2302`/`6267`) to honor explicit `< 0.999f` user/profile slider scales while still zeroing vanilla `1.0` defaults under Mode 3 / `suppress_kill_slowmo == 2`.
- **Check that catches it now:** `cdal docs-check`, `python/tests/test_pitfalls.py`, `python/tests/test_docs.py`, Release build (`cmake --build build --config Release --parallel`), and `ctest --test-dir build -C Release --output-on-failure`.
- **Lessons:** Verify reflection field semantics (`EmitterVariationData + 0x17C` is `pa_hash(_alias)`, not `_emitterDataName` hash) before writing fail-closed emitter whitelists; verify whether impulse emitters execute synchronously or enqueue onto a controller tick buffer (`RagdollController::ApplyImpulse` `6247` -> `[ctrl + 0x378]` -> `5873` -> `6244`) when building cross-hook anti-stacking guards; cap single-bone delta-V in point-impulse modes (`Limb-Whip`) and on Frame-0 ragdoll spawn ticks using `PhysicsWorldWriter::vt+0x2C8` (raw linear velocity without global time-scale multiplication); and preserve explicit non-vanilla fine-tuning sliders when coarse override modes (Mode 3 / `all_combat`) are enabled.

### PF-107: Suppressing ClientFrameEventRotate (6266) in combat froze player turn speed while test blood foot decals embossed glossy hollow rims

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-07, during live testing of `havok_physics_ragdoll_blood` on `1.0.0.3850` (Kliff lost normal turning and strafing during combat when `Suppress Forced Attack Rotation` was enabled, `fx_blood_common_a_tpl__foot_l/r` bloody footprints rendered as glossy 3D embossed jellybeans aligned heel-forward and swapped left/right, and switching to `fx_action_footprint_normal_a__human_left/right` initially rendered zero visible marks despite `footprints_spawned > 0`).
- **Builds:** 1.0.0.3850
- **IDs:** 5433, 6180, 6181, 6266, 6279, 6284
- **What broke:** Enabling `suppress_forced_attack_rotation` (`ID 6266`) locked Kliff's yaw in combat so normal turning and strafing failed across walking, running, guarding, and dodging; `fx_blood_common_a_tpl__foot_l/r.action.effect` bloody footprints rendered with thick 3D embossed hollow outlines, mirror-wet plastic gloss, bright ketchup red color, inverted toe/heel orientation, swapped left/right foot offsets, and uniform stamped trails directly on top of blood pools; and the initial switch to `fx_action_footprint_normal_a__human_left/right.action.effect` bypassed `EffectEmitterInstance::Init` (`6181`) altogether so footprints stayed invisible on ground and grass.
- **Root cause:** Disassembly of `1.0.0.3850` and PAZ/DDS inspection proved five compounding contract defects: (1) `ClientFrameEventRotate::Slot1` (`6266`, `0x007FAD20 -> jmp 0x09374930`) is NOT a forced enemy-snap event: it copies the `0x3C`-byte `FrameEventAttribute_Rotate` struct (`+0x10` constant turn speed, `+0x14/+0x18` `_characterRotationAcc`/`_characterRotationDcc`, `+0x1C/+0x20` yaw-delta range, `+0x28/+0x2C` min/max turn speed, `+0x30` turn threshold, `+0x34` damping turn speed, `+0x38` direction constraint byte, `+0x39` `use_constant_speed`, `+0x3A` stat rate ID) into `[[CharCtrl+0xC8] + 0x360][layer]`. On every ActionChart action transition (`0x009D08B0`), the engine resets that slot to `use_constant_speed (+0x39) = 1` and `turn_speed (+0x10) = 0.0f`. Because `detour_fe_actor_rotate` gated on `should_suppress_frame_event_for_actor` (`Actor::IsInBattle`, `3500 ms` combat timer, and `seh_inspect_layer_attack_phase` misclassifying `0x0F MoveCancel` and `0x10 EvadeCancel` as attack actions), dropping `6266` left `NormalMovementMethod` (`0x00C41C80 -> 0x00C42A90 -> 0x00C436D0` `CalcTurnSpeed`, plus `0x01A72D80 -> 0x0227D1B0`) returning `0.0f` rad/s into `0x02A59240` (`0x00C4365C`), freezing Kliff's yaw (Havok, collision, and ragdoll hooks were audited and confirmed zero bleed onto Kliff); (2) `fx_blood_common_a_tpl__foot_l/r.pae` uses unfinished test shader `EffectTest_GameUber_CD_Decal_Opaque` (`_opacityContrast = 5.0`, `_normalIntensity = -4.0`, `_roughnessScale = 0.1`, `_displacementScale = 0.2` over hollow-perimeter `pafx_foot_mud_003a_khu.dds`, `_rotationMin/Max = (0,0,0)` causing heel-forward orientation on `pafx_foot_mud_001a_khu.dds`, and stubby `1 : 1.5` scale), while `blood_physics_runtime.cpp` computed `rx = uz, rz = -ux` (character LEFT in RH Y-up instead of RIGHT `(-uz, 0, ux)`); (3) `fx_action_footprint_normal_a__human_left/right.pae` (`EffectStandard_Decal_Opaque`, pure-white `_textureBase`, `_normalIntensity = -0.1`, `_roughnessScale = 1.0`, `_alphaTest = 0.001` with 4-point `_alphaTestSpline` `(0.0, 10.0) -> (0.1, 0.9634) -> (0.5001, 0.9919) -> (1.0, 10.0)`, `_rotationMin/Max = (0,180,0)`, sleek `1 : 2.1` `(0.175..0.20, 0.5, 0.35..0.42)` boot scale, native `_opacity = 0.65`) sets `EffectData::_canBeStaticEffect = 1` (`[EffectData + 0x87]`, `0x0334BC50`). In `EffectComponent::OnPrepared` (`0x03418612..0x03418658`), static mode (`[comp + 0x290]`) only clears to `0` when `override_count > 0 && [comp + 0x118] != 0` (`EffectComponent::_useOverrideEmitterData`, setter `0x03410F90`). Because `[comp + 0x118]` remained `0`, `EffectComponent::CreateInstance` (`0x03418E8B`) routed every `normal_a` footprint straight into `StaticEffectManager::Add` (`0x0343F190`) and bypassed `EffectInstance::Init` and `EffectEmitterInstance::Init` (`6181`) completely; (4) `EffectEmitterInstance::Init` calls `EffectEmitterInstance::InitRenderBucket` (`6284`, `0x0342CFE0`) before returning to `detour_emitter_init` while `orig_decal_flags = 0x109` still has `[emitter_inst + 0x61]` bit `0x20 == 1`, baking `[emitter_inst + 0x224] = 0` and the non-grass GPU bucket ID `[emitter_inst + 0x228]`, so clearing bit `0x20` post-`orig` without re-invoking `6284` left decals out of the grass/terrain pass; and (5) `seh_apply_cloned_emitter_overrides` read `ev + 0x90` (`float _trackingRotationSpeed`, `0x0335BE20`) instead of `ev + 0x10B` (`uint8_t _enableAttachParticleToParent`, `0x03362620`), while the initial `SpawnByEvent` (`2`) -> `SpawnByTime` (`0`) conversion left cached expiry `[emitter_inst + 0x74]` at `0.01667f` (copied at `0x0342CB14..0x0342CB38`), event queue `[emitter_inst + 0xC0] + 0x10` unprimed for the `0x034314B4` hitch-frame guard, `[emitter_inst + 0x144]` unaligned with `[inst + 0x20] & 0x40`, and `[inst + 0x23]` bit `0x10` ("all emitters SpawnByEvent", latched by `EffectInstance::Init` at `0x0355ED05..0x0355ED30`) set.
- **Fix or workaround:** Added game-code-proven ID `EffectEmitterInstance::InitRenderBucket` (`6284`). In `bsx/lua/combat_anim_runtime.cpp`: split strict attack tags (`0x0C`, `0x0D`, `0x13`, `0x14`) from `MoveCancel`/`EvadeCancel` (`0x0F`, `0x10`) in `seh_inspect_layer_attack_phase`, and gated `detour_fe_actor_rotate` (`6266`) strictly on non-cutscene player attack swings with `seh_is_forced_rotate_attr` suppressing ONLY instant-snap (`+0x39 != 0 && +0x10 < 0.0f`) or forced-direction (`+0x38 != 0`) rotate attributes while always preserving positive turn speeds (`+0x10 > 0.0f && +0x38 == 0`). In `bsx/lua/blood_physics_runtime.cpp`: switched `BloodVfxKind::FootprintL/R` to `fx_action_footprint_normal_a__human_left/right.action.effect`; eagerly registered `BloodVfxCompTag` and set `*(uint8_t*)(effect_comp + 0x118) = 1` (`seh_enable_override_emitter_data`) inside `if (match)` of `detour_apply_spawn_params` (`6180`) so matched `_canBeStaticEffect == 1` spawns route through `EffectInstance::Init` and `6181` while vanilla dry footprints stay in `StaticEffectManager`; updated `seh_suppress_footprint_center_emitter` to suppress only Emitter 1 (`opaque_standard_2`/`_3`, `blood_decal_center`, or `ev_var_id >= 4u`) without blocking `human_right` Emitter 0 (`ev_var_id == 1`, `_isOverrideEmitter == 1`); fixed `_enableAttachParticleToParent` offset from `ev + 0x90` to `ev + 0x10B`; completed post-`orig` Emitter 0 `SpawnByEvent` (`2`) -> finite single-shot `SpawnByTime` (`0`) conversion on the per-instance clone (`clone + 0x19C = 0`, `_loopCount + 0x1A0 = 1`, `+0x1A4/+0x1B4/+0x1B8/+0x1F4 = 0.25f`, `+0x1AC/+0x1B0 = 0.0f`, `_infinityLoop + 0x1E1 = 0`, counts `+0x1C0/+0x1C4/+0x1F8 = 1`, `[emitter_inst + 0x74] = 0.25f`, `[emitter_inst + 0x60] &= ~0x40u`, `[emitter_inst + 0x61] &= ~0x02u`, `*(uint32_t*)(ev_queue + 0x10) = 1u` when `[emitter_inst + 0xC0]` is canonical without nulling/leaking it, `[emitter_inst + 0x144] = (([inst + 0x20] & 0x40) != 0) ? 1u : 0u`, and `[inst + 0x23] &= ~0x10u`); resolved `ID 6284` (`EffectEmitterInstance::InitRenderBucket`) in `ensure_blood_hooks` and re-invoked `fn_init_render_bucket_6284(emitter_inst, 0u)` after clearing `[emitter_inst + 0x61] &= ~0x20u` whenever overrides newly add `0x12` (`GRASS|CHARACTER`) flags; raised linear oxblood tint for stone/dirt/grass legibility (`0.095 -> 0.042, 0.0022, 0.0022` * tint) with exponential opacity fade (`0.65 * 0.98 * exp(-0.38 * step_idx) * rng(0.55, 1.05)`); added a one-time `bsx.log` diagnostic confirming footprint Emitter 0 conversion and `6284` grass bucket rebuild; fixed RH right vector (`rx = -uz, rz = ux`), anatomical toe-out (`+4..8 deg` left / `-4..8 deg` right), yaw/lateral/fore-aft/size/stride jitter, `4..8` rolled steps with pool-core stamping skip and `18%..32%` late-step skip, and reset cleanup.
- **Check that catches it now:** `cdal docs-check`, `python/tests/test_pitfalls.py`, `python/tests/test_docs.py`, Release build (`cmake --build build --config Release --parallel`), and `ctest --test-dir build -C Release --output-on-failure`.
- **Lessons:** Never drop `ClientFrameEventRotate::Slot1` (`6266`) wholesale across combat locomotion because `0x009D08B0` resets turn speed to `0.0f` on every action transition; check `EffectData::_canBeStaticEffect` (`+0x87`) and set `EffectComponent::_useOverrideEmitterData` (`+0x118`) alongside wildcard overrides whenever overriding a static-eligible `.pae` asset so `OnPrepared` does not bypass `EffectEmitterInstance::Init` (`6181`); re-invoke `EffectEmitterInstance::InitRenderBucket` (`6284`) after clearing `[emitter_inst + 0x61]` bit `0x20` so newly grass-enabled decals enter the grass/terrain GPU bucket; verify every `EmitterVariationData` and `EmitterSpawnData` reflection offset (`ev + 0x10B`, `+0x1A8`, `+0x1F4`, `[emitter_inst + 0x74]`, `[inst + 0x23]`); and require explicit spawn-tag attribution (`tag.kind == 4u`) when reusing a vanilla shared `.action.effect` asset so dry-world vanilla spawns remain unaltered.

### PF-108: Spawned prop summoner ID triggered AllyCheck rejection on Wooden Guard Tower while BreakRotationBash props lacked multi-hit chipping

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-07, during live testing of `havok_physics_ragdoll_blood` on `1.0.0.3850` (spawning `Wooden Guard Tower` and hitting it repeatedly produced zero destruction and `atk=0`/`unl=0` even with `One-Hit Destroy` and `All Fractured (Sandbox)` active, and heavy structures required enabling 1-hit/Easy Shatter overrides because repeated normal sword hits never wore them down).
- **Builds:** 1.0.0.3850
- **IDs:** 3280, 6146, 6200, 6226, 6231, 6233, 6234, 6240, 6268, 6270, 6273, 6274
- **What broke:** Props spawned via `game.world.spawn_prop` (including `Wooden Guard Tower`, `Wooden Watchtower`, `Wooden Scaffold`, crates, barricades, and siege gear) ignored player melee attacks (`atk=0`, `unl=0` on `Destruction` telemetry) and `Break Radius (12m)` failed to shatter them; additionally, heavy no-HP world structures (`BreakRotationBash`, `BreakBomb`, `BreakCannon`) refused repeated normal sword hits (`attack_level = 3`) whenever `One-Hit Destroy` and `Easy Shatter` were off; and `seh_probe_bso_fracture_geometry` rejected multi-node prefabs whose fracture mesh sits on child `SceneNode`s or whose `MeshData + 0x503/+0x504` booleans were `0` even when `[breakable_mesh + 0x80] - 0x28` state bytes `+0x395 == 5 && +0x396 == 5` were loaded.
- **Root cause:** `1.0.0.3850` disassembly, `BSX.Lua.dll` disassembly, and PAZ `gimmickinfo`/`breakableobjectinfo` inspection proved seven causes: (1) `seh_spawn_prop_core` copied `child_id` into `CreateServerActorDesc_InstantGimmick + 0x52C` (`6268`), forcing `GimmickComponent + 0x412` (`check_ally_to_break`) = `1` and triggering `AllyCheck` (`0x2539600`) rejection in `ClientBreakDispatch`, and also passed an 8-byte `uint64_t` stack slot to `SceneObjectUid::Generate` (`6270`, `0xE571C00`) even though `Generate` writes 16 bytes; (2) individual setters (`set_destruction_persistent`, `set_destruction_full_physics_debris`, `set_destruction_damage_scale`) dispatched by `modules.cpp` only called `ensure_prop_hp_hooks()`, never `ensure_breakable_hook()`, leaving `GetRequiredBreakLevel` (`6200`), `IsLevelBreakable` (`3280`), and `CheckBreakableGimmick` (`6234`) unhooked when `One-Hit Destroy`, `Easy Shatter`, and `Unlock Disabled` were off; (3) `BreakableObjectInfo` rows `11`/`20`/`21` set `_breakingImpulseDamage = 8/8/10`, `_minImpulseDamage = 0xB`, `_breakableHp = 0`, so upstream `detour_check_breakable_gimmick` (`6234`) and `detour_is_level_breakable` (`3280`) rejected `attack_level = 3` before `TryApplyAttackImpulse` (`6231`) even ran; (4) `detour_try_apply_attack_impulse` required strict `block_flags == 0u` (`bso + 0x280`), `allow_accum != 0u`, and `attack_level >= 2u`, rejecting valid swings whose bit `0` in `[bso + 0x280]` was ignored by `IsUnbreakableOrBlocked` (`6233`, `0xBCBA500`); (5) `seh_probe_bso_fracture_geometry` only inspected the root `SceneNode`, missing multi-node prefabs where `GimmickComponent::HasBreakableMesh` (`0x9977270`) and `GimmickFullBreak` (`0x65B210`) traverse child `SceneNode`s at `[node + 0x220]` (count `[node + 0x228]`); (6) `seh_call_radial_break_enqueue` left `AttackBreakDesc + 0x46` (collision filter group used by `PhysicsWorld::OverlapQuery` `0x3ED8CE0`), `+0x48` (actor handle from `0x615C20`), and `+0xD8` (`ctx_key`) zeroed and set `+0x88 = 0xFFFFFFFF` instead of matching the real `EnqueueImpulse` (`6146`) combat caller at `0x8895DD..0x8896A3` (`+0x88 = 1`, non-zero `+0xD8`, `+0x46`/`+0x48`, and `+0xE2`); and (7) `havok_physics_ragdoll_blood/main.lua` called `game.blood.set_settings` in `apply_all()` without guarding read-only startup before change approval.
- **Fix or workaround:** In `bsx/lua/cdal_adapter.cpp`: left `CreateServerActorDesc_InstantGimmick + 0x52C` (`summonerActorId`) at `0u` and fixed `scene_uid` in `seh_spawn_prop_core` to `alignas(16) uint64_t scene_uid[2]{}`. In `bsx/lua/blood_physics_runtime.cpp`: installed `ensure_breakable_hook()` from `set_destruction_persistent`, `set_destruction_full_physics_debris`, and `set_destruction_damage_scale`; unified `is_progressive_heavy_chip_candidate` across `detour_is_level_breakable`, `detour_check_breakable_gimmick`, and `detour_try_apply_attack_impulse` (`break_mode <= 1u`, `attack_level >= 1u`, using `IsUnbreakableOrBlocked` instead of raw `block_flags == 0u`, with 150 ms per-GUID swing debouncing and `target_hp = clamp((brk - frag) * 2 - 3, 6, 20)` scaled by `destruction_damage_scale`); extended `seh_probe_bso_fracture_geometry` to walk child `SceneNode`s (`[node + 0x220]`, max 64 nodes) alongside the loaded-resource fallback (`[breakable_mesh + 0x80] - 0x28` `+0x395/+0x396 == 5`); updated `seh_call_radial_break_enqueue` (`seh_read_player_impulse_filter` + `+0x88 = 1` + monotonic `+0xD8` `ctx_key` + `+0xE2`); and added bounded `[DestDiag:*]` telemetry to `bsx.log` across `TryApplyAttackImpulse`, `IsUnbreakableOrBlocked`, `TriggerBreak` (`6226`), and radial breaks. In `bsx/lua/examples/havok_physics_ragdoll_blood/`: added category-aware `spacing` in `presets.lua` and `ui_arena.lua`, guarded `apply_all()`/`revert_all_to_vanilla()` against read-only startup in `main.lua`, and updated `ui_destruction.lua` tooltips.
- **Check that catches it now:** `bsx_lua` Release build, `ctest --test-dir build -C Release --output-on-failure`, `bsx-lua-run.exe` mock E2E validation, `python/tests/test_pitfalls.py`, and `python -m cdal_tools validate --check-generated`.
- **Lessons:** Never assign the player's `child_id` as `summonerActorId` (`CreateServerActorDesc_InstantGimmick + 0x52C`) for neutral destructible prop spawners because `GimmickComponent + 0x412` (`check_ally_to_break`) blocks all allied attacks in `ClientBreakDispatch`; distinguish vanilla no-HP level-gated structures (`minLv = 0xB, hp = 0`) from true static `0xB` geometry when designing progressive multi-hit destruction; and match the game's resource-state fallback (`[breakable_mesh + 0x80] - 0x28` bytes `+0x395/+0x396 == 5`) when probing `MeshData` fracture readiness.

### PF-109: Inflating ID 6014 above 1.0 aborted fracture execution before debris creation while uncapped heavy-prop chipping broke on hit 1

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-07, during live testing of `havok_physics_ragdoll_blood` on `1.0.0.3850` (hitting `Wooden Guard Tower` and `Camp Tent` logged `TriggerBreak` `validMesh=1 flag=0 breaks=1..7` with zero visible shattering, and `Wooden Guard Tower` jumped directly to `tag=chip_brk` on hit 1 without any prior `tag=chip` hit).
- **Builds:** 1.0.0.3850
- **IDs:** 6013, 6014, 6016, 6017, 6226, 6228, 6231
- **What broke:** Folding `pa::GlobalVariableFloat::Instance_DA6737F6` (`6014`, vanilla `1.0f`) back into `GlobalKind::FloatFadeDuration` scaled `0x073CAFF8` above `1.0f` whenever `debris_fade_scale > 1.0f` (including presets `one_hit_demolition` and `carnage_ruins` at `debris_fade = 1.5`), causing normal destructible props to log `TriggerBreak` while producing zero Havok debris and zero visual shattering; additionally, `detour_try_apply_attack_impulse` (`6231`) applied uncapped `attack_level * dmg_scale` synthetic chip damage so high `destruction_damage_scale` broke heavy structures on hit 1 even when `One-Hit Destroy` and `Easy Shatter` were off, and `TriggerBreak` (`6226`) stayed unhooked on default settings until `Unlock Disabled Destructibles` or debris physics tuning was toggled.
- **Root cause:** Disassembly of `1.0.0.3850` proved that normal destructible props (`[comp + 0x406] == 0`) initialize intact root piece entries in `0x03BFCC50` with a hardcoded `piece->+0x28 = 1.0f` (`.rdata 0x0634F36C`) regardless of `persistent` or `ID 6016/6017`, unlike the secondary `0x03BF27E0` path that writes `max(ID_6014, rand(ID_6016, ID_6017))`. Both `0x03BFDBE0` (`0x03BFDC8B..0x03BFDC98`) and `0x03C01660` (`0x03C01752..0x03C0175F`) guard fracture execution with `vmovss xmm0, [0x073CAFF8]; vcomiss xmm0, [rax + 0x28]; ja abort`. Whenever `ID 6014 > 1.0f`, `TriggerBreak` (`6226`) still enqueues `[comp + 0x248]` and marks `[comp + 0x64] |= 0x40`, then next frame `DestructionComponent::Update` (`0x03BF49C0`) runs `0x03C05800` (keeping intact matrices), aborts immediately inside `0x03BFDBE0` before creating Havok debris (`0x03BFF8B3`), before `RegisterDebrisBody` (`6228`, `0x03C00275 -> 0x11175670`), and before detaching chunks (`0x03BF92D0`), and clears the pending queues (`0x03BF529D`/`0x03BF52A9`). Separately, `detour_try_apply_attack_impulse` (`6231`) had no per-hit chip cap when `!one_hit && !easy`, so `atk * dmg_scale >= target_hp` triggered `tag=chip_brk` on hit 1.
- **Fix or workaround:** In `bsx/lua/blood_physics_runtime.cpp`: restored `GlobalKind::FloatFadeGate` for `ID 6014` (`Instance_DA6737F6`, `0x073CAFF8`) clamped to `(std::min)(g.orig_f32, g.orig_f32 * eff_fade)` (never above `1.0f`, restored cleanly on reset) while keeping `ID 6013` (`Instance_E6A6789B`, vanilla `9.0f`) on `FloatFadeDuration`; installed `Destruction::TriggerBreak` (`6226`) inside `ensure_breakable_hook()` (with idempotent reuse in `ensure_destruction_fx_hooks()`) so PF-097 mesh null-guard protection, `brk=` telemetry, and `[DestDiag:TrigBrk]` remain active on default settings; expanded `[DestDiag:TrigBrk]` post-`orig` under SEH (`hits`, `q248`, `q268`, `q28c`, `f64`, `d1DE`, `map1EC`, `g6014`) and added bounded `[DestDiag:Debris]` logging in `detour_register_debris_body` (`6228`); tightened `is_progressive_heavy_chip_active()` to `dmg_scale > 1.001f`, capped per-hit synthetic chip damage to `target_hp * 0.5f` while `!one_hit && !easy` so heavy structures always take at least 2 hits, and added `dmg` and `frag` to `[DestDiag:TryAtk]`.
- **Check that catches it now:** `python/tests/test_pitfalls.py`, `python/tests/test_docs.py`, `python -m cdal_tools docs-check`, `bsx_lua` Release build, and `ctest --test-dir build -C Release --output-on-failure`.
- **Lessons:** Never inflate `pa::GlobalVariableFloat::Instance_DA6737F6` (`6014`, `0x073CAFF8`) above its vanilla `1.0f` baseline because `0x03BFCC50` hardcodes `piece->+0x28 = 1.0f` on normal destructible props and `0x03BFDC98`/`0x03C0175F` abort fracture execution whenever `ID 6014 > piece->+0x28`; cap progressive synthetic chip damage below `target_hp` whenever `One-Hit Destroy` and `Easy Shatter` are off so multi-hit chipping never collapses into a silent 1-hit break.

### PF-110: Unpaused position and blood/physics getters tripped the 50 ms watchdog during loading in Havok Physics

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-08, from a user `bsx.log` on `1.0.0.3850` showing `havok_physics_ragdoll_blood` disabled 8.2 s after load (`wall=72.23 ms`, `script=72.23 ms`, `host_paused=0.00 ms`, `budget=50 ms` at `main.lua:239` in `get_player_pos_safe` -> `main.lua:378` in `refresh_status` -> `main.lua:1141`).
- **Builds:** 1.0.0.3850
- **IDs:** none
- **What broke:** `havok_physics_ragdoll_blood` was disabled until reload 8 seconds after startup (`off: callback time limit exceeded`) while the game was still booting/loading, before `WORLD_READY` had fired.
- **Root cause:** Four factors combined: (1) `main.lua` ran `refresh_status()` unconditionally every 30 frames from initial load, before `world_ready`, querying `game.blood.status()`, `game.physics.destruction()`, `game.physics.ragdoll_tuning()`, `game.world.spawned_actors()`, `game.world.spawned_props()`, `game.player_position()`, and calling `panel:set_text()` 9+ times without caching; (2) `get_player_pos_safe()` discarded the second return value from `game.player_position()` and retried 4 times in a tight loop even on deterministic pre-world failures (`"no world yet"`), multiplying `Walk` CDAL lookups and `VirtualQuery` guarded reads during loading stalls; (3) the first `game.physics.destruction()` / `ragdoll_tuning()` calls took `g_bp.data_lock` and performed cold lazy address/baseline resolution (`resolve_actor_offsets`, `resolve_physics_world_addrs_locked`, `capture_ragdoll_baselines_locked`); and (4) `game_player_position`, `game_camera_position`, several `read_helpers.inc` snapshot helpers (`actors.nearby`, `actors.screen_bounds`, `game.position`, `stats.read`, `game.in_cutscene`, `game.player_state`), `read_gameplay_original`/`push_gameplay_value`, and the API 9 blood/physics/world getters and batch setters in `bsx/lua/` did not wrap host-side native work in `Watchdog::HostPause`, so the entire 72.2 ms loading stall counted against the script's 50 ms wall-clock budget.
- **Fix or workaround:** Wrapped `game_player_position` and `game_camera_position` (`bsx/lua/position_helpers.inc`), remaining snapshot/state readers (`bsx/lua/read_helpers.inc`), `read_gameplay_original`/`push_gameplay_value` (`bsx/lua/host.cpp`), and API 9 `blood_*`, `physics_*`, `world_spawned_*`, `camera_rig`/`reset_rig`, and `push_*_getter` bindings (`bsx/lua/modules.cpp`) in `Watchdog::HostPause` (with Lua stack work kept outside the pause scope). Updated `bsx/lua/examples/havok_physics_ragdoll_blood/main.lua` and `ui_profiles.lua` to gate periodic `refresh_status()` ticks and `get_player_pos_safe()` on `rt_obs.world_ready` (cleared on `title_screen`, `load_request`, and `save_load`), retry `game.player_position()` only when the error is `"player position changed while reading"`, and skip unchanged `panel:set_text()` writes via `set_text_cached`.
- **Check that catches it now:** `bsx_lua_api9` tests 12A and 12B in `bsx/lua/tests/api9_tests.inc` (`TimeBudgetMs=15`/`20` with 25 ms simulated host delays and pre-`world_ready`/post-`title_screen` frame assertions), plus `bsx_lua_positions`, `bsx_lua_read_perf`, and `ctest --test-dir build -C Release --output-on-failure`.
- **Lessons:** Periodic frame telemetry must stay gated on `world_ready` and avoid retrying deterministic pointer-walk failures; wrap slow host-side `Walk`/SEH/lock/runtime bindings in `Watchdog::HostPause` so OS scheduling or `VirtualQuery` stalls during loading do not trip `TimeBudgetMs`.

### PF-111: ImFontAtlas ClearInputData cleared mouse cursor CustomRects and faulted DX12 overlay FRAME

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-09, during live testing of `BSX.Overlay` 0.6.0 on `1.0.0.3850` when pressing F10 logged `status: on: DX12 status window; toggle with configured key` followed 22 ms later by `error [BSX.Overlay] off: overlay FRAME native fault`.
- **Builds:** 1.0.0.3850
- **IDs:** none
- **What broke:** Opening the BSX DX12 overlay in game with F10 caused the very first `FRAME` after `Renderer::initialize()` to raise an unhandled native fault inside `guarded()` and permanently disable `BSX.Overlay`.
- **Root cause:** `Renderer::initialize()` and `Renderer::rebuild_fonts_if_needed()` (`bsx/overlay/renderer.cpp`) called `ImFontAtlas::ClearInputData()` after `ImGui_ImplDX12_CreateDeviceObjects()` to release CPU TTF buffers. In ImGui 1.91.9b (`imgui_draw.cpp`), `ImFontAtlas::ClearInputData()` also clears `CustomRects` and resets `PackIdMouseCursors = PackIdLines = -1`. In game, while the OS cursor is hidden, pressing F10 sets `io.MouseDrawCursor = true` in `InputQueue::frame()`, causing `ImGui::Render()` -> `ImGui::RenderMouseCursor()` -> `ImFontAtlasGetMouseCursorTexData()` to index `CustomRects[-1]` and access-violate (`0xC0000005`), while `guarded()` (`bsx/overlay/plugin.cpp`) discarded the SEH exception code and RVA.
- **Fix or workaround:** Added `release_font_atlas_cpu_buffers()` in `bsx/overlay/font_atlas.hpp` to free owned `ImFontConfig::FontData` allocations, null `GlyphRanges`, call `atlas->ClearTexData()`, and clear `font_cjk_ranges` while leaving `CustomRects`, `PackIdMouseCursors`, and `PackIdLines` intact; replaced both `ClearInputData()` calls in `bsx/overlay/renderer.cpp`; and added `NativeFaultInfo` capture (`code`, `mod`, `rva`) to `guarded()` in `bsx/overlay/overlay.hpp` and `bsx/overlay/plugin.cpp` so any future `FRAME` native fault logs the exact exception code and module-relative RVA.
- **Check that catches it now:** `bsx_overlay_interaction` (`bsx/overlay/interaction_tests.cpp`) calls `release_font_atlas_cpu_buffers(&atlas, cjk_ranges)` across all 5 `FontProfile` builds, checks `PackIdMouseCursors` bounds, and renders a full ImGui frame with `io.MouseDrawCursor = true`, alongside `ctest --test-dir build -C Release --output-on-failure`.
- **Lessons:** Never call `ImFontAtlas::ClearInputData()` after `ImGui_ImplDX12_CreateDeviceObjects()` on an atlas that renders software cursors via `io.MouseDrawCursor`; free owned `ImFontConfig::FontData` and call `ClearTexData()` directly so `CustomRects` and `PackIdMouseCursors` stay valid.

### PF-112: DX12 ImGui shutdown destroyed Win32 main viewport PlatformUserData and faulted GetWindowDpiScale on CJK switch or resize

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-09, during live testing of `BSX.Overlay` 0.6.0 on `1.0.0.3850` when the Language dropdown rendered `??? (JPN)` / `??? (KOR)` / `???? (ZHO-CN)` / `???? (ZHO-TW)` on the `Base` profile and selecting `JPN` logged `error [BSX.Overlay] off: overlay FRAME native fault (code=0xC0000005 mod=BSX.Overlay.dll rva=0xD944D)`.
- **Builds:** 1.0.0.3850
- **IDs:** none
- **What broke:** Selecting any CJK language (`JPN`, `KOR`, `ZHO-CN`, `ZHO-TW`) in the overlay Language selector on `Base` showed `???` in the list and immediately triggered an access violation (`0xC0000005` at `BSX.Overlay.dll+0xD944D`) on the next `FRAME`, permanently disabling the overlay. Swap-chain resize re-initialization (`release_buffers()` -> `initialize()`) shared the same un-paired backend teardown bug.
- **Root cause:** Two bugs in `bsx/overlay/`: (1) `ImGui_ImplDX12_Shutdown()` in ImGui 1.91.9b calls `ImGui_ImplDX12_ShutdownPlatformInterface()` -> `ImGui::DestroyPlatformWindows()`, which invokes `ImGui_ImplWin32_DestroyWindow(main_viewport)` and frees/nulls `main_viewport->PlatformUserData` and `PlatformHandle` while leaving `PlatformIO.Platform_GetWindowDpiScale` registered; because `Renderer::rebuild_fonts_if_needed()` and `Renderer::release_buffers()` (`bsx/overlay/renderer.cpp`) shut down only DX12 without pairing `ImGui_ImplWin32_Shutdown()` and re-calling `ImGui_ImplWin32_Init(window)`, the next `ImGui::NewFrame()` -> `UpdateViewportsNewFrame()` called `ImGui_ImplWin32_GetWindowDpiScale(main_viewport)` (`rva=0xD944D`) and dereferenced null `PlatformUserData`; (2) `build_overlay_font_atlas()` (`bsx/overlay/font_atlas.hpp`) only merged CJK glyphs for the active profile, omitting the 12 glyphs used by `日本語`, `한국어`, `简体中文`, and `繁體中文` on `Base` and non-matching CJK profiles.
- **Fix or workaround:** Added `ensure_win32_backend()` and `shutdown_dx12_and_win32_backends()` on `Renderer` (`bsx/overlay/renderer.cpp`) so every `ImGui_ImplDX12_Shutdown()` (both live `rebuild_fonts_if_needed()` and resize `release_buffers()`) shuts down the Win32 backend in tandem and re-initializes it before the next DX12 init / `NewFrame()`, and merged the 12 CJK native language-name glyphs (`kNativeNameJpnRanges`, `kNativeNameKorRanges`, `kNativeNameZhoCnRanges`, `kNativeNameZhoTwRanges`) into every non-matching profile in `build_overlay_font_atlas()` (`bsx/overlay/font_atlas.hpp`).
- **Check that catches it now:** `bsx_overlay_renderer` test 4 (`bsx/overlay/renderer_tests.cpp`) exercises `DestroyPlatformWindows()` + `shutdown_dx12_and_win32_backends()` + `ensure_win32_backend()` + `ImGui::NewFrame()`/`Render()` (calling `Platform_GetWindowDpiScale`), and `bsx_overlay_interaction` (`bsx/overlay/interaction_tests.cpp`) checks all installed locale native names across all 5 `FontProfile` builds (`<= 4096x4096`).
- **Lessons:** Whenever calling `ImGui_ImplDX12_Shutdown()` on an ImGui 1.91.9b context that keeps running, pair it with `ImGui_ImplWin32_Shutdown()` and re-initialize `ImGui_ImplWin32_Init()` so `DestroyPlatformWindows()` does not leave `main_viewport->PlatformUserData` null beneath `Platform_GetWindowDpiScale`; always include every locale selector item's native glyphs in every font profile.

### PF-113: Unpaused Win32 system/memory/mouse/i18n bindings and wall-clock preemption tripped the 50 ms watchdog during loading

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-09, during live testing of `photo_studio_pose` on `1.0.0.3850` when loading a save logged `warn [BSX.Lua] [photo_studio_pose] callback time limit exceeded (wall=63.250900ms script=63.250900ms host_paused=0.000000ms budget=50ms expired=1)` at `main.lua:1206`.
- **Builds:** 1.0.0.3850
- **IDs:** none
- **What broke:** During save loading, `photo_studio_pose`'s `frame` callback exceeded the 50 ms budget in a single frame with `host_paused=0.000000ms`, disabling the mod until reload.
- **Root cause:** Three issues combined: (1) `lua_system_info()` (`bsx/lua/modules.cpp`) called blocking Win32 display/window APIs (`EnumDisplaySettingsW`, `EnumWindows`, `GetClientRect`, `GetForegroundWindow`) on every call with zero caching and no `Watchdog::HostPause`; other host/OS/FS bindings (`lua_system_copy_text`, `lua_system_paste_text`, `lua_memory_info`, `lua_memory_trim`, `bsx.i18n.*`, `ui_mouse`, audio volume mutexes, `bus_emit` native bus mutex, `hotkey` registration, and `world_time_scale` / `camera_dof` / `ui_letterbox` / `input_gamepad_camera` / `render_resolution_scale`) also omitted `HostPause` (following the incomplete audit in [PF-110](#pf-110-unpaused-position-and-bloodphysics-getters-tripped-the-50-ms-watchdog-during-loading-in-havok-physics)); (2) `Watchdog` (`bsx/lua/host.cpp`) checked only raw wall clock (`Clock::now() >= deadline_`), so any brief OS scheduler preemption or loading I/O stall triggered `expired=1`; (3) `bsx/lua/cookbook/photo_studio_pose/main.lua` called `bsx.system.info().uptime_sec` at the top of every `frame` callback before checking `world_ready`.
- **Fix or workaround:** Updated `Watchdog` (`bsx/lua/host_internal.hpp`, `bsx/lua/host.cpp`) to measure thread CPU time via `GetThreadTimes` and tolerate OS preemption up to `clamp(10x budget, 500 ms, 2000 ms)` while still halting runaway CPU loops at `TimeBudgetMs`; cached `monitor_hz` for 2 s / viewport change in `lua_system_info()` and wrapped all remaining Win32/OS/FS/service/`requirements.*` bindings in `Watchdog::HostPause`; gated `photo_studio_pose/main.lua`'s `frame` callback on `world_ready` (using `os.clock()` for active pose deltas) and extracted/throttled `fastload_qol/main.lua` and `dps_meter/main.lua` frame helpers; and added `heavy_call_in_frame` warnings to `cdal lua-check` (`python/cdal_tools/bsx_lua_tools.py`).
- **Check that catches it now:** `bsx_lua_timeout_interpreted` / `bsx_lua_timeout_jit` (`HostTestAccess::watchdog_preemption_tolerance_ok`), `bsx_lua_api9` tests `12C` and `12D` (`bsx/lua/tests/api9_tests.inc`), `python/tests/test_bsx_lua_host_pause.py`, and `python/tests/test_bsx_lua_tools.py::test_callback_pitfall_warnings_for_i18n_load_and_heavy_frame_calls`.
- **Lessons:** Never add a Lua-callable C++ binding touching Win32, filesystem, locks, services, or `requirements.*` without `Watchdog::HostPause`; cache static/slow-changing OS queries such as `EnumDisplaySettingsW`; keep `frame` callbacks gated on `world_ready` and avoid per-frame `bsx.system.info()` calls.

### PF-114: Calling bsx.i18n.load on language change exhausted the 16-catalog limit in Photo Studio Pose

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-09, during live testing of `photo_studio_pose` on `1.0.0.3850` after repeatedly switching overlay languages logged `Status: off: main.lua:1124: i18n catalog limit exceeded (max 16)`.
- **Builds:** 1.0.0.3850
- **IDs:** none
- **What broke:** Switching UI languages 16 times caused `photo_studio_pose` to error and turn off until reload.
- **Root cause:** `bsx/lua/cookbook/photo_studio_pose/main.lua` called `T = bsx.i18n.load()` inside its `language_changed` callback even though existing folder translators already reload automatically before `language_changed` fires, and `build_catalog_from_lua()` (`bsx/lua/i18n.cpp`) appended a brand-new slot on every `bsx.i18n.load()` call until `kMaxCatalogsPerScript` (`16`) filled up.
- **Fix or workaround:** Removed the redundant `bsx.i18n.load()` inside `photo_studio_pose`'s `language_changed` handler, updated `build_catalog_from_lua()` (`bsx/lua/i18n.cpp`) to reuse existing folder-mode `(dir, fallbacks)` catalog slots and sync their active language cleanly, and added `i18n_load_in_callback` warnings to `cdal lua-check` (`python/cdal_tools/bsx_lua_tools.py`).
- **Check that catches it now:** `bsx_lua_i18n` (`bsx/lua/tests/i18n_tests.inc`, testing 20 consecutive language switches with a folder translator and explicit 16-catalog inline cap verification) and `python/tests/test_bsx_lua_tools.py::test_callback_pitfall_warnings_for_i18n_load_and_heavy_frame_calls`.
- **Lessons:** Call `bsx.i18n.load()` once at script startup and never inside `language_changed`, `bsx.i18n.on_change`, `frame`, or `bsx.every` callbacks; folder translators refresh their strings automatically on language switch.

### PF-115: Including cdal.hpp in non-shared BSX.Lua broke all native game.photo.* settings

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-09, during live testing of `photo_studio_pose` on `1.0.0.3850` after graduating Photo Studio IDs into `BSX.Lua.dll`, when `BSX/bsx.log` logged `PHOTO_STUDIO_POSE_READY` and `CDAL/session.json` showed `build_matched: true`, yet `CDAL/hooks.log` recorded zero `photo_pose_runtime` hooks and every native Photo Studio setting failed silently.
- **Builds:** 1.0.0.3850
- **IDs:** 2028, 5856, 5867, 5941, 6291, 6292, 6293, 6294, 6295, 6296, 6297, 6298, 6299, 6300, 6301, 6302, 6303, 6304, 6305, 6306, 6307, 6308, 6309, 6310, 6311, 6312, 6313, 6314, 6315, 6316, 6317, 6318, 6319, 6320, 6321
- **What broke:** Every `game.photo.*` feature reported `true` in `game.photo.availability()`, while every mutator (`play_pose`, `set_expression`, `set_look_at`, `set_character_transform`, `set_idle_props`, `set_bone_gizmo`, `set_cloth`, `set_world_speed`, `set_light`, `set_lantern_suppressed`) returned `(nil, "CDAL is not initialized")` on first call, and `photo_studio_pose` discarded those error returns inside bare `pcall(...)` wrappers.
- **Root cause:** `bsx_lua` (`bsx/lua/CMakeLists.txt`) links `cdal.dll`'s C ABI without defining `CDAL_SHARED` (matching `vfx_runtime.cpp`, `camera_input_runtime.cpp`, `hud_runtime.cpp`, `blood_physics_runtime.cpp`, and `cdal_adapter.cpp`, which all use `<cdal/cdal.h>`). `bsx/lua/photo_pose_runtime.cpp` instead included `<cdal/cdal.hpp>` and called `cdal::require`, `cdal::value`, and `cdal::ptr`. Without `CDAL_SHARED`, `cdal.hpp` compiled against a private uninitialized header-only `cdal::Library` instance inside `BSX.Lua.dll` rather than `cdal.dll`, while `availability()` called C ABI `cdal_build_matched()` and `cdal_build_supports()`. Separately, `photo_pose_runtime.cpp::play_ready_pose_handle_locked()` cleared pending preset scrubs before application, `set_character_transform()` did not release `have_base` at zero offsets, and `studio_lights.lua` eagerly called `set_light`/`set_lantern_suppressed` on `world_ready` even when disabled.
- **Fix or workaround:** Removed `<cdal/cdal.hpp>` from `bsx/lua/photo_pose_runtime.cpp` and switched `supports_all` plus all offset/address lookups to C ABI `cdal_require`, `cdal_value`, and `cdal_address` with hook owner `"BSX.Lua.Photo"`, populated the actor cache immediately after actor offsets resolve, preserved pending scrubs across clip load ready, and released `have_base` when yaw/XZ offsets return to zero. Updated `bsx/lua/cookbook/photo_studio_pose/{main.lua,studio_lights.lua,studio_presets.lua}` to inspect and log `game.photo.*` errors once per distinct failure, separate yaw/XZ transform updates, restore saved scrub on preset load, and keep Studio Lights hooks lazy until enabled.
- **Check that catches it now:** `python/tests/test_bsx_cdal_abi_guard.py`, `bsx_lua_photo_pose_core`, `bsx_lua_api9`, `bsx_lua_run_mock_photo_studio_pose`, and `ctest --test-dir build -C Release --output-on-failure`.
- **Lessons:** Never include `<cdal/cdal.hpp>` or call header-only `cdal::*` lookup helpers inside `bsx/lua/` or `bsx/src/` targets that do not define `CDAL_SHARED`; use `<cdal/cdal.h>` C ABI functions alongside `<cdal/ids.hpp>` and `<cdal/hooks.hpp>`, and never discard `(ok, res, why)` returns from native Lua bindings inside bare `pcall`.

### PF-116: Clearing ID 6007, scaling tree-fall timers 6011 and 6012, and uncapped AddAttackImpulseCount broke fallen tree trunk wood chopping

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-09, from a `havok_physics_ragdoll_blood` (`1.0.0`) bug report on `1.0.0.3850` where enabling **Persistent Destruction** (or using **Debris Lifetime Scale** and **Destruction Damage Scale** with **Persistent Destruction** disabled) prevented felled tree trunks from being chopped into smaller pieces for wood gathering.
- **Builds:** 1.0.0.3850
- **IDs:** 6007, 6008, 6009, 6010, 6011, 6012, 6013, 6016, 6017, 6019, 6027, 6231, 6232, 6271, 6272
- **What broke:** After chopping down a standing tree with `Persistent Destruction` enabled, hitting the fallen trunk never broke it into smaller choppable pieces or yielded wood; with `Persistent Destruction` disabled and `Debris Lifetime Scale` (default `8.0`) plus `Destruction Damage Scale` active, the fallen trunk still failed to spawn choppable wood pieces on normal strikes, and tool-gated gathering gimmicks (collectable trees and mineral/ore nodes) could be chipped down through synthetic `TryApplyAttackImpulse` (`6231`) hits instead of `AddAttackImpulseCount` (`6232`).
- **Root cause:** Disassembly of `1.0.0.3850` proved three contract bugs in `bsx/lua/blood_physics_runtime.cpp`: (1) in `DestructionComponent::Update` (`0x03BF49C0`) and `0x03BFDBE0`, `MeshData + 0x3D8` (`_treeType == 1`, `"tree"`) routes standing felled trees (`0x03BFFA5D`) through `ID 6011` (`Instance_48F7AFB3`, default `3.0f`) and `ID 6012` (`Instance_848DCD01`, default `3.0f`) rather than non-tree debris lifetimes (`6009`/`6010`/`6016`/`6017`/`6019`). Each frame (`0x03BF59C3`), `Update` checks `ID 6007` (`Instance_6765133B`, `BoolLifetimeEnabled`) at `0x03BF59D3` before decrementing `[piece + 0x38]` and before the `[rsp + 0x74] == 1` transition at `0x03BF5BEC`, which sets `[comp + 0x409..0x40A] = 0x0101`, resets the visual trunk lifetime to `ID 6013 (9.0f) + 1.0f`, and dispatches the `PostUpdate` (`0x03BF67D1`) `[comp + 0x128]` delegate (`0x0088E150 -> 0x0061F580 -> 0x00D60F00`, opcode `0xBD5` `pa::TrocTrCollectSceneObjectTransformReq`, `0x02E11E50`) to activate the choppable fallen log for wood gathering. Clearing `ID 6007 = 0` and clamping `ID 6011`/`6012` to `>= 3600.0f` under `persistent = true` prevented that callback from firing altogether, while scaling `6011`/`6012` under `Debris Lifetime Scale` delayed it by `3.0 * scale - 1.0` seconds (`23s` at default `8.0`); separately, `ID 6027` (`Instance_1FC59269`, default `5.0f`) initializes only `[DestructionComponent + 0x2C4]`, the non-tree settle timer (`0x03BF64C2`) before clearing `+0x404`/`+0x405` and firing `+0x140`/`+0x138`; (2) `BreakableSceneObject::AddAttackImpulseCount` (`6232`, `0x01A934F0`) has a client caller (`0x01A93DD1`, `cmp eax, ebx; jae`) and a server caller (`0x0D07B6DA`, `cmp eax, ebx; sete dil`, exact equality `count == required_count`). `detour_add_attack_impulse_count` added `bonus = 999` (`one_hit_destroy`) or `round(destruction_damage_scale) - 1` (`dmg_scale > 1.001f`) without clamping against `GimmickInfo + 0xD0` (`_attackImpulseCompleteData`), overshooting `required_count` so server completion failed permanently; and (3) `0x0088A259` calls `0x01A93CC0` (`AddAttackImpulseCount` dispatch) on every hit to tool-gated gathering gimmicks (`gimmick_idx != 0xFFFF` with non-empty `_attackImpulseCompleteData` at `GimmickInfo + 0xD0`), then falls through to `TryApplyAttackImpulse` (`6231`, `0x0BCC3E80`) whenever `count < required_count` or the wrong tool is swung. Because `is_progressive_heavy_chip_candidate()` accepted any `brk 4..10, min_lv >= 0xB, hp == 0` object without checking `_attackImpulseCompleteData`, it bypassed tool filtering and chipped gathering nodes with synthetic `attack_level = 10` (`tag=chip_brk`).
- **Fix or workaround:** In `bsx/lua/blood_physics_runtime.cpp`: removed `BoolLifetimeEnabled` (`ID 6007`) and `ID 6011`, `ID 6012`, and `ID 6027` from `g_bp.globals` (`globals[17]`, keeping `Instance_AE5BFBA3` at index `0`) so tree-felling and non-tree settle callbacks keep vanilla timing, while raising the `FloatLifetime` `persistent` floor on the remaining non-tree debris lifetime globals (`6009`, `6010`, `6016`, `6017`, `6019`) from `3600.0f` to `86400.0f` alongside `ID 6008` (`BoolEarlyCull = 0`); added `seh_read_gimmick_attack_impulse_table()`, `seh_gimmick_has_attack_impulse_complete_data()`, and `seh_lookup_gimmick_required_impulse_count()` reading `GimmickInfo + 0xD0` (`1900`/`6271`/`6272`); updated `detour_add_attack_impulse_count` (`6232`) and `seh_boost_gimmick_impulse_count()` to fail closed when `count >= required_count` or lookup fails and clamp boosted counts strictly to `<= required_count`; and excluded `gimmick_idx != 0xFFFFu` objects with `_attackImpulseCompleteData` from `is_progressive_heavy_chip_candidate()` (`6231`) so collectable trees and mineral/ore nodes always complete via `AddAttackImpulseCount`. Removed `6007`, `6011`, `6012`, and `6027` from `db/mods/havok-physics-ragdoll-blood.json` and regenerated `docs/reference/mods.{md,json}`.
- **Check that catches it now:** `python/tests/test_bsx_destruction_tree_compat.py`, `python/tests/test_pitfalls.py`, `bsx_lua_api9`, `bsx_lua_run_mock_havok_physics_ragdoll_blood`, and `ctest --test-dir build -C Release --output-on-failure`.
- **Lessons:** Separate tree-felling lifecycle timers (`6007`, `6011`, `6012`) and settle-state timers (`6027`) from general debris lifetime globals so persistent debris never stalls `PostUpdate` gameplay callbacks; verify server-side equality checks (`sete` at `0x0D07B6DA`) before boosting hit counters and clamp every `AddAttackImpulseCount` (`6232`) boost to `GimmickInfo + 0xD0`'s exact required count; and exclude `_attackImpulseCompleteData` gathering gimmicks from synthetic heavy-prop chipping (`6231`) so tool-gated trees and mineral/ore nodes never bypass gathering completion.

### PF-117: StopLayer left Layer 1 playing on pose reset and paused dt froze Layer 5 facial expressions

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-09, during live testing of `photo_studio_pose` on `1.0.0.3850`, where clicking **Reset Pose** restarted the selected pose instead of returning Kliff to default standing, and changing **Expression** while a pose was frozen produced no facial change.
- **Builds:** 1.0.0.3850
- **IDs:** 2028, 6295, 6297, 6305, 6306, 6309
- **What broke:** (1) Clicking **Reset Pose** or **Stop Pose** left Kliff playing or restarting the previously selected pose clip, kept the old pose selected in the UI, and left custom gizmo bone or IK offsets intact on reset; (2) changing or clearing **Expression** while **Freeze Pose** or `0.0x` Pose Speed was active left Kliff's face unchanged.
- **Root cause:** Disassembly of `1.0.0.3850` proved two `AnimPlayer` contract details: (1) inside `AnimPlayer` (`0x32F71B0` at `0x32F7225..0x32F722B`), base full-body Layer `1` (`Locomotion_Transition`) has a null `LayerBlend*` pointer (`layers[1].blend == nullptr`), so `AnimPlayer::StopLayer(body_ap, 1, ...)` skips the request and leaves Layer `1`'s looping clip active once `pose_override_active` drops; additionally, `main.lua` (`btn.rst_p` / `btn.stp_p`) did not clear `active_entry_idx` or set `W.pose_lb` to `0`, and `btn.rst_p` omitted bone/IK and pose-speed resets; (2) `FadeState_Update` (`0x32D6920`) only advances fades when `dt > 0`, whereas `ProcessPendingReq` (`0x32F727B` / `0x32F7A38`) snaps weights immediately when fade duration is `0.0f`. `apply_face_layer_on_players_seh()` and `stop_face_layer_on_players_locked()` passed `0.15f` / `0.2f` fades without marking `body_ap` and children dirty or bumping `scrub_sample_frames`, and `effective_kliff_pose_dt()` zeroed both `EaseTarget::UpdateEntries` (`PreUpdate`) and `AnimPlayer::Update` (`dt == 0.0f`) even when `expr_override_active` was set while Layer `1` was already pinned at `pose_clock_sec`.
- **Fix or workaround:** In `bsx/lua/photo_pose_runtime.cpp` and `bsx/lua/photo_pose_core.hpp`: captured Kliff's pre-pose Layer `1` clip reference (with `InterlockedIncrement` + `ClipNode` metadata at `+0x68/+0x78/+0x91`) before starting a pose and replayed it (or cached fallback idle `cd_kliff_basic_00_00_nor_std_idle_ing_00.paa`) on stop with `scrub_sample_frames` bumped (and `0.0f` fade when world-frozen) so Kliff cleanly returns to idle; switched facial expression play/stop to `0.0f` fade when pose-paused or world-frozen, marked `body_ap` and children dirty, bumped `scrub_sample_frames`, and let `EaseTarget::UpdateEntries` (`PreUpdate`) advance Layer `5` with `wall_dt` while `AnimPlayer::Update` holds Layer `1` pinned at `pose_clock_sec`. Updated `bsx/lua/cookbook/photo_studio_pose/main.lua` so `Stop Pose` and `Reset Pose` clear `active_entry_idx`, `active_clip_path`, and `W.pose_lb` (`0`), and `Reset Pose` also resets pose speed and bone/IK state.
- **Check that catches it now:** `bsx_lua_photo_pose_core` (`bsx/lua/tests/photo_pose_core_tests.cpp`), `python/tests/test_pitfalls.py`, `bsx_lua_api9`, `bsx_lua_run_mock_photo_studio_pose`, and `ctest --test-dir build -C Release --output-on-failure`.
- **Lessons:** Layer `1` in `AnimPlayer` owns no `LayerBlend` object, so stopping a base full-body override requires restoring the prior Layer `1` clip rather than calling `StopLayer`; when driving Layer `5` expressions on a frozen Layer `1` pose, use `0.0f` fade on switch/clear and keep `EaseTarget::UpdateEntries` ticking while Layer `1` is seek-pinned.

### PF-118: Patch day waited hours on the Ghidra import before it could open the pull request

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-10, by the maintainer during the `1.0.0.3999` patch day, when the progress window stopped moving after the analysis and WSL kept the laptop busy.
- **Builds:** 1.0.0.3999 (the patch day tools; any build)
- **IDs:** none
- **What broke:** The resolve, in-game check, analysis, Lua bytes and validate were done 29 minutes after the start, but no `build/1.0.0.3999` branch or pull request appeared. Patch day sat idle between "keep the exe copy" and "Commit and push build branch" while Ghidra's fast import of the new build ran in WSL at full load. Earlier fast imports had taken 6 to 12 hours, and the `1.0.0.3850` import had never finished, so the Version Tracking it was started for couldn't have run either.
- **Root cause:** `Run.start_ghidra()` in `python/cdal_tools/patch_day.py` started `tools/ghidra/import-build.ps1 -Background` with `subprocess.run(..., capture_output=True, timeout=300)`. The script's `-Background` path starts a hidden PowerShell with `Start-Process`, which inherited the pipes. When the 300 seconds ran out, Python on Windows waits for the pipes to close (`communicate()` again with no timeout), so patch day waited for the import to end.
- **Fix or workaround:** Stopping the Ghidra processes let that run go on; it opened the Wave 1 and Wave 2 pull requests within minutes. Patch day now starts the import only with `-Ghidra` (`--ghidra`; Command Center: **Start the Ghidra import**), because Ghidra is the last step for what the Auto-Repair AI leaves ([MAINTAINING.md](../maintainers/MAINTAINING.md#ghidra-in-the-background)), and then starts it detached with no pipes. `-NoGhidra` is still accepted and wins.
- **Check that catches it now:** `python/tests/test_patch_day.py`: `test_patch_day_starts_no_ghidra_import_by_default`, `test_no_ghidra_wins_over_ghidra` and `test_the_ghidra_launcher_is_detached_with_no_pipes` (it fails when the launcher is waited on or given a pipe).
- **Lessons:** Never capture the output of a launcher that leaves a background child behind: on Windows the child keeps the pipe, and a timeout doesn't free the caller. Order patch day work by cost: patch day's own repairs, then the AI on the enrolled-mods queue, then Ghidra only for what is left.

### PF-119: New signatures put first moved the guard test's known lists, and pinned expects sank the 1.0.0.3999 repairs

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-10, on patch day for `1.0.0.3999`: the build pull request failed `test_signature_guards.py`, and the Auto-Repair AI run on the enrolled-mod IDs committed nothing on its first try and dropped 15 answers on its second.
- **Builds:** 1.0.0.3999
- **IDs:** 30, 69, 70, 71, 72, 74, 75, 141, 142, 450, 453, 454, 455, 456, 1330, 1331
- **What broke:** (1) Patch day's auto-repair and the Auto-Repair AI put a new signature first in an ID's list. `KNOWN` and `KNOWN_PINNED` in `python/tests/test_signature_guards.py` named old signatures by their index, so every ID on those lists that got a new signature failed the test (450 on the build pull request, 1330 and 1331 in the AI gate) although no signature had changed. The first AI run failed every batch for 450 alone. (2) Several AI answers wrote an `expect` that spelled out the bytes `read` extracts (453 to 456), which PF-092 refuses; the workers' prompt named PF-075 only.
- **Root cause:** a test list keyed by position in a list that tools insert into, and a prompt that didn't say what the gate refuses.
- **Fix or workaround:** the known lists now name each signature by a fingerprint of its pattern and ops (`fingerprint()` in the test), so putting a signature first moves nothing. The Auto-Repair AI's prompts now say that the gate refuses an unchecked `read` after `add`, `call` or `func_start` and an `expect` that spells out the read bytes (write `??` there).
- **Check that catches it now:** `python/tests/test_signature_guards.py`.
- **Lessons:** a list that tools prepend to must not be referenced by index; tell an AI worker every rule its gate enforces, not only the main one.

### PF-120: QueueRequest took a result pointer and frame-event vtables lost their RTTI names on 1.0.0.3999

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-10, while repairing the enrolled-mod IDs on `1.0.0.3999` after patch day.
- **Builds:** 1.0.0.3999
- **IDs:** 39, 43, 245, 248, 334, 6202, 6204, 6263, 6266, 6322, 6323, 6324, 5665, 6325, 319, 5714, 6326
- **What broke:** (1) `LoadingManager::QueueRequest` (39) and its save-load call site `SaveGame::LoadSlot_QueueCall` (43), which Crimson FastLoad's core feature uses, no longer matched. The function is still there (`0x8D8FB0`, the same 21 callers and the same request copy), but its contract changed: it is now `u32* fn(manager RCX, u32* result_out RDX, const Request* request R8)` and returns `result_out`, where 1.0.0.3850 took `fn(manager RCX, request RDX)`. A mod calling or hooking it the old way would pass the request as the result pointer. The manager's progress byte moved from +0x24C to +0x254. (2) Most RTTI type names are gone on 1.0.0.3999 (diff-query reads 2073 classes against 15386 on 1.0.0.3850), so the `rtti` signatures of the frame-event `Slot1` stubs (6202, 6204, 6263, 6266) failed, although the stubs and their bodies are unchanged. (3) `ClientActor::GetCutsceneHandle` (334), used by Parley and Havok Physics, is gone: the client actor vtable's slots 139-142 (four functions that read the owner through `[[[actor+0x68]+0xA8]+0x18]`, 334 is slot 142) were removed and the later slots shift down by 3. Its only caller now takes the owner's read scope itself and calls a new virtual on the owner, slot 11 of the vtable that RTTI named `pa::ClientSequencerStageManager` on 1.0.0.3850 (whose later slots moved up by one). (4) `LoadingManager::Finish` (245) and `LoadingManager::Progress` (248) failed because the manager grew by 8 bytes from +0x130 on; `Update` now calls `Finish(manager, 1)` instead of writing the terminal state itself.
- **Root cause:** a game update that changed a function's arguments in place, and a build that strips most RTTI names.
- **Fix or workaround:** 39 and 43 are labelled changed meaning on 1.0.0.3999 and point to two new IDs with the new contract: `LoadingManager::QueueRequestOut` (6322, `0x8D8FB0`) and `SaveGame::LoadSlot_QueueRequestOutCall` (6323, `0x94A1353`). Crimson FastLoad must switch to them and to the new contract. 334 is labelled changed meaning and points to the new ID `ClientSequencerStageManager::GetCutsceneHandle` (6324, `0xC47C20`): `u64* fn(owner RCX, u64* out RDX)`, with the caller holding the owner's read scope. Parley and Havok Physics are BSX Lua scripts that reach 334 only through BSX, so the change is in BSX, not in the scripts: `bsx/lua/cutscene_handle.hpp` reads 334 where it has a value, else follows the game's own readers: `Actor::CallTransformSyncSlot40` (5714) fills a stage reference, the stage object's vtable slot 9 returns the manager, `ReadLockScope::Acquire` (319) on `[manager+8]`, 6324 (only when the manager's vtable slot 11 is 6324), release through the lock's vtable `+0x20` with `DL=1`, then the new ID `ClientTransformSyncActorComponent::StageRef_Release` (6326, `0x23F1310`; `0x23D56E0` on 1.0.0.3850) on the reference. The object at the end of 334's old `+0xA8`/`+0x18` walk is not the manager on 1.0.0.3999 (it is used past the manager's 0x350 bytes), so that walk can't be reused. The snapshot provider (`game.in_cutscene`, `game.player_state`), the blood/physics, combat-animation and Havok-powers runtimes and the self-test trace use it, and a script's 334 in `needs_ids` is met by 6324 and 319 on such builds. 245 (`0x8DE220`, same contract) and 248 (`0x254`) got new signatures; `LoadingManager::Finish_StateWrite_Store` (5665) is labelled changed meaning, because its store now uses RBX instead of the RDI its description promises; the new ID `LoadingManager::Finish_StateWrite_StoreRbx` (6325, `0x8DE247`) describes the RBX store. The four `Slot1` IDs got a signature on the class's constructor (it writes the type tag with `mov dword [rcx+0xC], tag`, then stores the vtable). Other frame-event classes share each tag, so the signature takes the Nth such constructor in address order (`index`); three independent runs agreed on each value. Other vtable IDs were repaired from their constructors' vtable stores or from string-anchored registrations (307, 3602).
- **Check that catches it now:** the `index` signatures give the stored value on 1.0.0.3850 and 1.0.0.3999 (`diff-query` `test-sig`); patch day's audit must re-check 6202, 6204, 6263 and 6266 on every build, because a new constructor with the same tag ahead of one of them would return another class's stub.
- **Lessons:** when a function is found again with the same body but its prologue moves different registers, compare the argument registers with the ID's contract before storing a value; a changed contract needs a new ID, not a repair. Without RTTI names, find a vtable from the code that stores it, and prefer an anchor unique to the class over an `index`.

### PF-121: An enrolled mod that needed its author's update looked like it only waited for CDAL

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-10, by the maintainer, looking at Parley on the status page after the `1.0.0.3999` repairs.
- **Builds:** 1.0.0.3999
- **IDs:** 39, 43, 334, 6322, 6323, 6324
- **What broke:** Parley, Havok Physics and Crimson FastLoad showed a plain broken on `1.0.0.3999`, the same mark as a mod whose IDs a patch day is still repairing. Their missing IDs changed meaning (PF-120) and have new IDs, so a CDAL data update never brings them back: the author has to switch the mod to the new IDs. Nothing on the page said so, and nothing said that Parley also uses six addresses from its own site pack that the status doesn't count.
- **Root cause:** `mods.status` only knew whether an ID had a value, not why it had none or what replaced it.
- **Fix or workaround:** `mods.status` takes the replacement of each missing ID (`sourcedb.replacement`: the build's quarantine reason "... Use Name (id)", else the ID's description, and only when the new ID has a value on that build). `mods.json` lists `replaced_by` per off feature and `mod_update` when every missing ID has one; `mods.md` marks it 🔧 and names the new IDs; the Hub shows **Needs a mod update**. Mods with a site pack are marked 📦 in `mods.md`, and the Hub says their status counts only CDAL IDs. Later the same day: an old ID and its replacement listed in one feature count as either (#610); a replacement that needs other IDs with it is named "Use Name (id) with Name (id), ..." and counts as a group. 334's group is 6324 with 5714, 319 and 6326, and a BSX Lua script's 334 counts as there when those four are (BSX Lua's host swaps them in), so Parley and Havok Physics show as working on 1.0.0.3999.
- **Check that catches it now:** `test_enrolled_mod_needs_a_mod_update_when_its_ids_changed_meaning` (`test_tools.py`) and `test_enrolled_mod_that_needs_a_mod_update_says_so` (`test_site.py`).
- **Lessons:** a status page that says why a feature is off (waiting for CDAL or waiting for the author) saves the author a support question and keeps players from waiting for a CDAL update that won't fix it. When a changed-meaning label names its replacement, write it as "Use Name (id)" so the tools can find it.

### PF-122: Mechanical contract changes still forced a separate mod update even with CDAL

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-10, by the maintainer after `1.0.0.3999` broke Crimson FastLoad and BSX loading hooks through mechanical argument and register shifts ([PF-120](#pf-120-queuerequest-took-a-result-pointer-and-frame-event-vtables-lost-their-rtti-names-on-1003999)).
- **Builds:** 1.0.0.3999 (and earlier contract shifts on 1.0.0.3663 and 1.0.0.3840)
- **IDs:** 39, 43, 177, 334, 601, 681, 5665, 6322, 6323, 6324, 6325
- **What broke:** When a game patch keeps the same underlying operation and only inserts an output pointer (`39` to `6322`), shifts registers at a call site (`43` to `6323`), or moves a register at a mid-hook site (`5665` to `6325`), CDAL withheld the old ID as `changed-meaning` and every mod using it went off until its author shipped an update ([PF-121](#pf-121-an-enrolled-mod-that-needed-its-authors-update-looked-like-it-only-waited-for-cdal)). In addition, mods that compute `base + info.value` as an in-image RVA, keep private byte witnesses inside game functions, or hardcode offsets such as `+0x24C` break even if an entry adapter exists.
- **Root cause:** `cdal.dll` and the `.cdal` database format only map IDs to raw RVAs or scalar values and have no declarative adapter layer for argument insertion/permutation, mid-hook register aliasing, or call-site return-address mapping.
- **Fix or workaround:** Declarative contract adapters are implemented end to end in `cdal.dll` (C API 10, `insert_arg`, `move_arg`, `drop_arg`, `return_ptr_to_value`, `reg_alias`, and `return_address_map`), packaged in an `ADPT` chunk between `Signatures` and `Strings` (preserving `CHKD` EOF compatibility for older `cdal.dll` builds), enabled on `1.0.0.3999` (`39 -> 6322`, `43 -> 6323`, `5665 -> 6325`), carried forward cleanly in Wave 1 (`patch-analyze`), and proposed in review-only tables (`proposed-adapters.json`) by Wave 2 (`tools/auto-repair-ai.py`), alongside guidance in [MOD_AUTHORS.md](../guides/MOD_AUTHORS.md#hooking) to hook by ID and avoid private in-body witnesses. Semantic changes and removals (`334` to `6324`) remain `changed-meaning` and belong in BSX or BSX Lua services ([CONTRACT_ADAPTERS.md](../maintainers/CONTRACT_ADAPTERS.md)).
- **Check that catches it now:** `cdal_tools validate`, `cdal_tools docs-check`, `python/tests/test_adapters.py`, `python/tests/test_auto_repair_ai.py`, `python/tests/test_patch_analyze.py`, `python/tests/test_pitfalls.py`, `tests/cpp/test_core.cpp`, `tests/cpp/test_hooks.cpp`, and `tests/c/test_c_api.c`.
- **Lessons:** Separate mechanical ABI/register shifts from semantic rewrites and removals; keep adapter code inside `cdal.dll` driven by validated declarative parameters, and require mods to use CDAL IDs, `cdal_address`, and `offset` IDs rather than raw RVAs or private byte witnesses.

### PF-123: Stamina selector 1563 matched EquipLeftMainWeapon on 1.0.0.3840 and 1.0.0.3850

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-12-10, when resolving Issue #12 (Player Status Modifier (Updated)) against `1.0.0.3999` and auditing `StatDefinitions::StaminaSelector` (1563) inside `StatusInfoManager::ValidateAndCacheRows` (4140).
- **Builds:** 1.0.0.3840, 1.0.0.3850, 1.0.0.3999
- **IDs:** 1563, 4140, 690
- **What broke:** On `1.0.0.3840` and `1.0.0.3850`, `StatDefinitions::StaminaSelector` (1563) resolved to `0xC6` instead of the true Stamina selector offset `0xBE`. Inside `StatusInfoManager::ValidateAndCacheRows` (4140), `+0xC6` had become the slot for `gv_StatusKey_EquipLeftMainWeapon` after an upstream field shifted the known-stat definition struct by `-8` bytes, and on `1.0.0.3999` (where Stamina moved to `0xCE` and `gv_StatusKey_EquipLeftMainWeapon` to `0xD6`) `1563` failed to resolve completely.
- **Root cause:** `1563` carried a hard-coded `C6 00 00 00` byte signature and an old RTTI signature (`fingerprint == "22dde47452"`, grandfathered in `KNOWN_PINNED` of `python/tests/test_signature_guards.py`) whose `expect` pinned the literal `C6` displacement. Because every `0xC6` slot in `4140` has the same lookup loop shape, the `C6`-pinned signature silently matched the neighbouring `gv_StatusKey_EquipLeftMainWeapon` slot on `1.0.0.3840` and `1.0.0.3850`, just as `StatDefinitions::HpSelector` (690) can collide if its displacement is pinned or unguarded.
- **Fix or workaround:** Replaced `1563`'s `C6` byte signature and pinned `22dde47452` RTTI signature with a UTF-8 string-anchored signature on `str [StatusInfo] 코드에서 무조건쓰는 Stamina 가 없습니다.\n\nKey : %#` (`add -0x1B`, `expect` with `?? ?? ?? ??` for the u32 displacement, `read u32 4`) while keeping the legacy `0xE6` signature for `1.0.0.2976`..`1.0.0.3576`. Removed `(1563, "22dde47452")` from `KNOWN_PINNED` and corrected `1563` to `0xBE` on `1.0.0.3840`/`1.0.0.3850` and `0xCE` on `1.0.0.3999` (verified `0xC6` on `1.0.0.3663`/`1.0.0.3732` and `0xE6` on `1.0.0.2976`/`1.0.0.3576`).
- **Check that catches it now:** `python/tests/test_signature_guards.py` (`test_no_new_unguarded_reads` for PF-075 and `test_no_new_pinned_reads` for PF-092, with `(1563, "22dde47452")` removed from `KNOWN_PINNED`).
- **Lessons:** Do not anchor a struct-offset selector on a literal displacement or fixed distance inside a multi-slot validator like `4140`; anchor on each slot's own diagnostic string and wildcard the extracted displacement bytes in `expect` so a struct shift resolves to the real slot instead of a neighbour.

### PF-124: Fresh resolve dropped previous contract adapters before patch-analyze, and a stale cdal-resolve rejected newer recipe ops

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-11, by the maintainer on patch day for `1.0.0.4014` (`Analyze, repair and quarantine` and `Generate and validate` failed right after resolving the exe on disk).
- **Builds:** 1.0.0.4014 (any build after a build with `adapters`)
- **IDs:** 39, 43, 148, 149, 150, 151, 152, 153, 154, 155, 177, 601, 681, 683, 3518, 4077, 4729, 4770, 5665, 5813, 5872, 6090
- **What broke:** (1) On the first patch day after `1.0.0.3999` gained 10 contract adapters, `cdal resolve --build 1.0.0.4014` wrote `db/builds/1.0.0.4014.json` with neither `adapters` nor any quarantine or unavailable record for those 10 IDs. Every next step (`cdal resolve` for `previous-match-meta.json`, `cdal patch-analyze`, and `cdal gen`) then aborted at startup inside `sourcedb.validate()` (`dropped_decisions`: "had an adapter on 1.0.0.3999 but has no value, adapter, or record here"), before `repair.analyze()` ever reached its Wave 1 adapter carry-forward code. (2) In the same run, a stale local `cdal-resolve` binary built before `find_ptr` was added reported `bad recipe op 'find_ptr'` for 12 `find_ptr` IDs (`148`-`155`, `683`, `3518`, `4729`, `4770`), inflating the lost-ID count from 24 to 36. Even with the adapter preserved, a C++ patch with a nonzero offset could target its call thunk.
- **Root cause:** `_write_build()` in `python/cdal_tools/cli.py` carried `carried_held()` and `carried_unavailable()` from the previous build, but when called with `adapters=None` (from `cdal resolve` or `cdal import-report`) it only preserved adapters already on the target file and dropped `carried_adapters(before)`. The adapter carry-forward test called `repair.analyze()` directly without writing a fresh build via `_write_build()` first. Separately, `scan.signature_results()` trusted every `bad recipe op` error returned by `cdal-resolve` even when the Python scanner supports the op. Adding the offset first lost the identity of the adapted ID.
- **Fix or workaround:** `_write_build()` now provisionally quarantines any active ID in `sourcedb.carried_adapters(before)` (`adapter target <id> awaiting audit on <build>`) when `adapters is None` and the ID has no value, adapter, hold, or unavailable record yet (`_REVIEW_PREFIXES` in `python/cdal_tools/sourcedb.py` includes `"adapter target "`). That keeps `resolve` and `import-report` valid without shipping unaudited adapters, and `patch-analyze` replaces those provisional quarantines with audited carried adapters or review quarantines. `scan.signature_results()` in `python/cdal_tools/scan.py` now detects `bad recipe op` rejections from a stale `cdal-resolve`, logs a rebuild warning, and re-resolves only those signatures with the Python scanner ([MAINTAINING.md](../maintainers/MAINTAINING.md#the-native-resolver-cdal-resolve)). Check the lookup status before applying an offset in `Patch::create`.
- **Check that catches it now:** `test_write_build_provisionally_quarantines_carried_adapters_before_patch_analyze` (`python/tests/test_adapters.py`) and `test_stale_native_resolver_re_resolves_unknown_recipe_ops_in_python` (`python/tests/test_scan.py`). `test_hooks.cpp` checks adapter refusal with offsets on either side of zero.
- **Lessons:** Test the full `resolve` (`_write_build`) -> `validate` -> `patch-analyze` pipeline whenever adding a `dropped_decisions` rule, not only `repair.analyze()` in isolation; and rebuild `cdal-resolve` whenever adding a new recipe op to `include/cdal/cdal.hpp` (with a targeted Python fallback so an outdated binary cannot turn valid ops into broken IDs).

### PF-125: Auto-Repair AI burned Claude batches on a base branch whose baseline gate tests already failed

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-11, by the maintainer on Wave 2 for `1.0.0.4014`, when `tools/auto-repair-ai.py` ran both Tier 0 batches (and retries) and reset all valid repairs on `test_bsx_missing_inventory_covers_new_and_previously_missing_ids`.
- **Builds:** 1.0.0.4014 (any Wave 2 run whose base branch fails a gate test)
- **IDs:** 247, 334, 319, 5714, 6324, 6326, 6431
- **What broke:** Wave 2 started on `origin/repair/1.0.0.4014` (`8b396449`) five minutes before the `1.0.0.4014` Wave 1 pull request (`#640`) landed the `bsx_events.py` stand-ins for `ClientActor::GetCutsceneHandle` (`334` -> `6324`/`5714`/`319`/`6326`) and `LoadingManager::AfterCompletionBroadcast` (`247` -> `6431`). On that base commit, `tests/test_build_gates.py` was already failing before any edit. `tools/auto-repair-ai.py` still launched `diff-query` and ran both Claude batches plus retries, then discarded valid repairs for `41`, `65`, `3494`, `6184`, `6212`, and `6323`.
- **Root cause:** `Runner.preflight()` in `tools/auto-repair-ai.py` checked images, Python imports, `pytest`, and `claude --help`, and `Runner.baseline()` resolved both images, but nothing verified that the read-only gate checks (`validate` and `GATE_TESTS`) passed on the unmodified worktree before invoking Claude.
- **Fix or workaround:** Added `run_baseline_checks()` to `tools/auto-repair-ai.py` and called it from `Runner.preflight()` so `validate` and the gate tests run once on the clean worktree before resolving images, starting `diff-query`, or calling Claude; `Runner.make_worktree()` also checks whether `origin/main` is ahead of `origin/repair/<build>` and appends a merge hint if baseline checks fail ([MAINTAINING.md](../maintainers/MAINTAINING.md#after-a-game-patch-one-command)).
- **Check that catches it now:** `test_preflight_stops_when_baseline_gate_tests_already_fail` (`python/tests/test_auto_repair_ai.py`) and `test_3999_cutscene_and_broadcast_stand_ins` (`python/tests/test_build_gates.py`).
- **Lessons:** Always verify that the gate itself is green on the unmodified base worktree before spending time or API quota on automated repair batches, and surface when `origin/main` has moved ahead of the repair branch.

### PF-126: CharacterInfoManager vtable 65 matched another manager on 1.0.0.4014 and bsx.draw persisted across loading screens

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-12-11, after testing BSX Overlay and `dps_meter` on `1.0.0.4014` showed health bars stuck on loading screens during teleports and a bar appearing beside a portal.
- **Builds:** 1.0.0.4014
- **IDs:** 65, 52, 4122
- **What broke:** (1) On `1.0.0.4014`, `pa::CharacterInfoManager::vftable` (`65`) resolved to `0x5D9DBE0` instead of `0x5ECCEE8`, causing `BSX.Lua` character-table lookups (`game.characters`, `character_name`, `display_name`) to fail `failed reading definition table header` and return empty actor names, which broke `dps_meter` prop/portal filtering (`is_non_combat_prop`). (2) `BSX.Lua`'s `Runtime::state_receive` did not clear `ui_draws` or `ui_draws_published` on `BSX_EVENT_LOAD_REQUEST`, `BSX_EVENT_SAVE_LOAD`, or `BSX_EVENT_TITLE_SCREEN`, and `dps_meter` kept `allow_plates` true across loading transitions when `game.actors` existed, leaving stale foreground bars frozen across loading screens whenever `FRAME` stalled. (3) Even with ID `65` fixed, `dps_meter`'s `combat_damage` handler recorded `recent_hits[e.target_key]` before returning on `e.is_heal` and regardless of `e.is_player_attacker`, so passive HP regen/heal ticks or ambient ticks promoted non-aggro actors to full-HP combat plates, while `is_non_combat_prop` (`has_word_match`) did not split CamelCase actor names into whole words or match common teleport/gimmick terms. A related check found stale HP after a failed World HUD read, overwritten heal feedback and actor captures continuing past the trace limit.
- **Root cause:** In `1.0.0.4014`, the `CharacterInfoManager` constructor (`0xC1F6490`) had its `+0x8C` `-1` store rewritten by protector obfuscation, so the shortened constructor prefix added for `65` matched a sibling `StaticInfoManager2` constructor (`0x5D9DBE0`, whose slot 2 writes global `0x70A7080` rather than `CharacterInfoManager::sInstance` `52` at `0x70A7050`). Separately, `Runtime::state_receive` reset `world_ready` and world observers on load/title events without clearing published `bsx.draw` primitives, `dps_meter` stamped `recent_hits` on `is_heal` and non-player `combat_damage` events, and `has_word_match` ran `%a+` on pre-lowercased text so CamelCase identifiers like `WarpPortal` remained single tokens. The HUD reused its zone line and retained the last successful stat. The trace limited output only.
- **Fix or workaround:** Replaced the shortened `65` signature in `db/symbols/actor.json` with a `find_ptr` anchor from `CharacterInfoManager::ValidateAndCacheRows` (`4122`, slot 8 `+0x40`) and corrected `65` to `0x5ECCEE8` in `db/builds/1.0.0.4014.json`; updated `Runtime::state_receive` in `bsx/lua/host.cpp` to clear `ui_draws`, `ui_draws_published`, and active `draw_count` under `ui_mutex` on `BSX_EVENT_LOAD_REQUEST`, `BSX_EVENT_SAVE_LOAD`, and `BSX_EVENT_TITLE_SCREEN`; and updated `bsx/lua/cookbook/dps_meter/main.lua` and `bsx/lua/cookbook/dps_meter/themes.lua` to clear state and gate `allow_plates` strictly on `world_ready`, ignore `is_heal` and non-player-involved damage in `recent_hits`, exclude `child` actors in `FilterMode == 3`, and split CamelCase tokens before matching expanded non-combat prop/teleport words. Clear invalid HP, keep feedback separate and arm each capture once, invalidating pending samples on world transitions.
- **Check that catches it now:** `test_character_manager_constructor_checks_the_store` exercises the shared prefix and the guarded vtable write. On 1.0.0.3999, 1.0.0.4014 and 1.0.0.4084, the final initializers at `+0x100` through `+0x118` uniquely identify the constructor. Its direct write agrees with the validator and deleting destructor. Also run `cdal_tools validate --check-generated`, `bsx_lua_tests ui` (`ui_draw_clear_on_load` in `bsx/lua/tests/ui_tests.inc`), `bsx_lua_tests api8` (`cb_dps` in `bsx/lua/tests/api8_tests.inc`), and `bsx-lua-run bsx/lua/cookbook/dps_meter --mock-world --fast --seconds 1`. The World HUD and self-test fixtures simulate unavailable stats, world changes and the sample cap.
- **Lessons:** Check a non-RTTI manager vtable through a unique member function (`find_ptr`) and an independent class-specific writer ([PF-168](#pf-168-vtable-slots-can-agree-on-a-shifted-start)), clear host-buffered foreground draw primitives immediately when `world_ready` drops on load or title transitions, never record heal or uninvolved actor ticks into combat-engagement caches, and split CamelCase identifiers before whole-word matching.

### PF-127: BuildPushback 6256 shrank to 6 args and PostProcessTargetHitEffects 6253 shifted +0x24 on 1.0.0.3999 and 1.0.0.4014

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-11, after spawning enemies and hitting them with `havok_physics_ragdoll_blood` enabled on `1.0.0.4014` caused an immediate access violation crash (`0xC0000005` writing to `0x000000A0` at `CrimsonDesert.exe+0xB49B213`).
- **Builds:** 1.0.0.3999, 1.0.0.4014
- **IDs:** 6256, 6253
- **What broke:** Hitting spawned enemies with `havok_physics_ragdoll_blood`'s `Realistic Physics (All)` profile active crashed `CrimsonDesert.exe` inside `CharCtrlSub48::BuildPushback` (`6256`) with `vmovsd qword ptr [rcx], xmm0` faulting at `RCX = 0x00000000000000A0`. Separately, `ServerAttackActorComponent::PostProcessTargetHitEffects` (`6253`) checked stale `hit_entry` offsets (`+0x1D8` / `+0x1C0`), so the hit-reaction / no-kill flag filter missed `hit_bits` bit 0 and `effect_flags` on `1.0.0.3999` and `1.0.0.4014`.
- **Root cause:** Crashpad minidump inspection and disassembly of `1.0.0.3999.exe` and `1.0.0.4014.exe` proved two compiler-layout changes from `1.0.0.3999` onward: (1) `CharCtrlSub48::BuildPushback` (`6256`) dropped its 6th argument (`uint8_t flag_s28`), shrinking from 7 arguments (`out_rec` at caller `[rsp+0x30]`) to 6 arguments (`out_rec` at caller `[rsp+0x28]`), so `combat_anim_runtime.cpp`'s 7-argument detour copied `uint8_t flag` (`0xA0`) into `out_rec` before forwarding to `orig`; and (2) `hit_entry` in `PostProcessTargetHitEffects` (`6253`) shifted by `+0x24` (`effect_flags` `+0x1C0 -> +0x1E4`, `hit_bits` `+0x1D8 -> +0x1FC`, `dir3` `+0x1EC -> +0x210`).
- **Fix or workaround:** Added pure `inline` native decoders (`parse_build_pushback_arity` and `parse_post_process_hit_entry_offsets`) in `bsx/lua/combat_anim_runtime.hpp`, split `detour_build_pushback` into 6-arg and 7-arg detours dispatched dynamically from `cdal::hooks::read_original` (failing closed if unrecognized), and derived `hit_entry` `flags_off` and `bits_off` dynamically in `ensure_post_process_hit_hook` (`bsx/lua/combat_anim_runtime.cpp`); documented both contract shifts in `db/symbols/blood_physics_api9.json`.
- **Check that catches it now:** `bsx_lua_tests api9` (`adapter_decode_tests` in `bsx/lua/tests/host_tests.cpp`) and `cdal_tools validate --check-generated`.
- **Lessons:** Never hardcode multi-argument stack forwarding (`>= 5` parameters) or struct field offsets for `BSX.Lua` hooks without decoding the prologue/load instructions via `cdal::hooks::read_original` and failing closed when the binary pattern changes.

### PF-128: Enrolled BSX Lua mods showed Requirements met on unchecked builds

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-11, after users on `1.0.0.4014` saw enrolled BSX Lua mods listed as ready on the status pages, ran `Update CDAL.cmd`, and still hit BSX refusing game events without `[BSX] UncheckedBuild=1`.
- **Builds:** 1.0.0.4014 (and any build without `bsx_checked`)
- **IDs:** none
- **What broke:** `mods.py`, `site.py`, `site_hub.py`, and `mods.md` computed enrolled-mod status solely from declared CDAL ID values in `db/builds/<build>.json` and ignored whether `bsx_checked` was set for that build. Once IDs resolved on `1.0.0.4014`, BSX Lua mods showed `Requirements met` / `✅` publicly even while `BSX.asi` (`build_gate()` in `bsx/src/bsx_asi.cpp`) still kept `FRAME` and all game events switched off until `bsx_checked` was signed off.
- **Root cause:** `mods.status()` and `mods.build_statuses()` did not pass `b.meta.get("bsx_checked")` for `mod.script` entries, `site.game_builds_data()` did not export `bsx_checked` per build, and `site_hub.py` had no UI state for builds awaiting an in-game BSX check.
- **Fix or workaround:** Added `bsx_checked` propagation in `python/cdal_tools/mods.py` (`bsx_unchecked: true` on BSX Lua scripts for unchecked builds while keeping `status` within `ok`/`partly`/`broken` for Discord-bot compatibility, `⏳` in `mods.md`, and `bsx_checked` per build in `mods.json`), exported `bsx_unchecked` and `bsx_checked` in `python/cdal_tools/site.py`, and updated `python/cdal_tools/site_hub.py` to show **Awaiting BSX check** for unchecked BSX Lua scripts, a **BSX checked** / **BSX awaiting check** badge on Overview, and a **BSX** column on `game-builds.html`; also signed off `bsx_checked` on `1.0.0.4014` (`db/builds/1.0.0.4014.json`, `bsx/STATUS.md`).
- **Check that catches it now:** `test_enrolled_bsx_script_awaits_bsx_check_on_unchecked_build` (`python/tests/test_site.py`) and `test_enrolled_bsx_script_marks_unchecked_builds_in_mods_catalog` (`python/tests/test_tools.py`).
- **Lessons:** Public compatibility views for BSX Lua mods must reflect BSX's runtime `bsx_checked` gate as well as CDAL ID availability, so players are never told a BSX mod is ready while `BSX.asi` still keeps its events off by default.

### PF-129: A condition description can end a table

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-12, offline comparison of condition discovery with and without RTTI.
- **Builds:** 1.0.0.3576, 1.0.0.3999, 1.0.0.4014
- **IDs:** none
- **What broke:** With the condition class names stripped, `discover` listed hundreds of descriptions without any Evaluate entries. Reading the pointer after the `CheckLevelLoadingComplete` getter would select a deleting destructor.
- **Root cause:** Slot 20 can end a 21-slot table. In a packed array of tables the next pointer may start another class.
- **Fix or workaround:** Report a separate candidate only for an unambiguous leaf getter and next target with executable slots and matching inherited slots in a sibling table 22 pointers away. Leave the RTTI fields untouched. The [condition map](../research/CONDITIONS.md#candidates-on-builds-without-condition-rtti) lists the five unassigned entries found on both builds.
- **Check that catches it now:** `python/tests/test_gamestrings.py` covers a 21-slot table, duplicate pointers, non-leaf code, mismatched neighbors and a candidate already covered by an ID.
- **Lessons:** Check the table boundary separately from the description and function address.

### PF-130: Coverage totals hid adapters and a shared address hold

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-12, comparing the generated catalogs with fresh offline resolution.
- **Builds:** 1.0.0.3999, 1.0.0.4014
- **IDs:** 5573, 5574
- **What broke:** The build table called 5,161 IDs on 1.0.0.4014 stored values. It omitted a hold from the breakdown. The catalog and Hub attributed the hold to BSX. The release notes also used the 5,120 values from 1.0.0.3999 for 1.0.0.4014. The v0.9.1 tag has 5,151 on 1.0.0.4014, including 31 additions that were recorded only on that build. Python 3.11 also failed to import the ID tools.
- **Root cause:** Coverage includes ten adapters. The compiler folded two functions together and 5573 was held to avoid sharing 5574's address. The labels assumed every hold came from BSX. The roadmap counted 135 mod-requested IDs but omitted 13 successors from the total of 148 new IDs. Two nested format strings used syntax that older supported Python versions could not parse.
- **Fix or workaround:** The [build table](../reference/ids.md#builds) splits coverage into stored values and adapters and counts holds explicitly. Only an explicit BSX hold gets the specific label. Simplified the catalog and table renderer to work on older Python versions.
- **Check that catches it now:** `python/tests/test_catalog_coverage.py`, `test_found_of_total_says_what_is_gone_or_held_and_how_many_are_cataloged` and running `python -m cdal_tools validate --check-generated` with Python 3.11.
- **Lessons:** A covered ID may have no stored address. A deliberate hold can have several causes.

### PF-131: ID evidence and replacement advice outlived their builds

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-12, cross-checking the ID descriptions and designated signatures against build records.
- **Builds:** 1.0.0.3576, 1.0.0.3663, 1.0.0.3732, 1.0.0.3840, 1.0.0.3850, 1.0.0.3999, 1.0.0.4014
- **IDs:** 3140, 3213, 3248, 3252, 3636, 3867, 5215, 5262, 5437, 5682, 6164
- **What broke:** ID 3140 directed authors to 5682 even after the earlier load sequence returned. The condition map still called existing IDs missing. ID 6164 claimed its RTTI recipe worked on 1.0.0.3999.
- **Root cause:** Instructions and available RTTI changed across builds. The evidence for 6164 gained a cross-build prologue signature but still pointed at the old slot recipe.
- **Fix or workaround:** Scoped 5682 to the two builds with the outer-object load. On 1.0.0.3999 and 1.0.0.4014 the site at 5437 +0x63B passes a nested object to 5262. Linked the existing condition IDs and selected the documented cross-build prologue for 6164 without changing the order of its recipes.
- **Check that catches it now:** Compare `resolve --match-meta` with the zero-based `game_code.signature` index on each listed build. Check the call arguments in both builds before following a replacement.
- **Lessons:** A successful fallback can hide a stale proof. Bound migration guidance to the builds where the contract was checked.

### PF-132: Stored values still resolve after their original signatures stop matching

- **Status:** investigating
- **Kind:** value
- **Reported:** 2026-12-12, offline signature and value audit.
- **Builds:** 1.0.0.3999, 1.0.0.4014
- **IDs:** 10, 65, 765, 2013, 2014, 2318, 3511, 3512, 4057, 4191, 4632, 4633, 6184, 6212, 6290, 6322, 6323
- **What broke:** All 5,151 stored values matched on 1.0.0.4014. For 2,943 the designated game-code signature missed, leaving 2,670 with just one matching recipe. Three of the IDs that lost a second signature triggered strict audit findings. Two apparently stable offsets were wrong on both builds ([PF-133](#pf-133-two-inventory-flags-resolved-to-neighboring-fields)).
- **Root cause:** 2,058 of the missed signatures used RTTI, much of which was stripped ([PF-120](#pf-120-queuerequest-took-a-result-pointer-and-frame-event-vtables-lost-their-rtti-names-on-1003999)). Another 745 used byte patterns and 140 used strings. These are historical signatures and their recorded checks predate the mismatch.
- **Fix or workaround:** Slot 22 and its unique deletion thunk recover vtable 2013 independently of the manager factory (2014). The named repeat-timer registration finds dispatch 3511, whose store of 10 identifies 3512 separately from its first load. The initializer computing hash 0x90F92E90 on 4014 identifies 6184 independently of the comparison in 4057. The three strict findings cleared. Added 1,877 further signatures, including 480 condition description getters. Comparing both images found nine more IDs losing coverage. Added checked routes for those too. ID 2318 uses a function body anchor so a port scan of the entry still suggests 10 first. That left 776 single fallbacks, 155 unguarded. A second review added checked alternatives for all 776, including [registration corrections](#pf-141-neighboring-registrations-gave-the-wrong-class) and [row key stores](#pf-142-row-key-stores-can-omit-the-displacement). On 4014 all 2,051 IDs whose designated proof misses now have multiple matches. Historical proofs still need review. For 343, 652 and 664, two method pointers must bracket the entry in the table array and a separate instruction sequence must follow the jump in the next unwind range. Recheck both orders on a patch.
- **Check that catches it now:** Run the [value audit](../maintainers/MAINTAINING.md#the-value-audit) with fresh match data for both images. Its `signature_coverage` lists new losses, single matches and outstanding proof misses. A missed proof on a build it claims to cover blocks the audit.
- **Lessons:** Coverage on a build and the number of independent ways to find an ID on the next patch answer different questions.

### PF-133: Two inventory flags resolved to neighboring fields

- **Status:** fixed
- **Kind:** layout
- **Reported:** 2026-12-12, independent checks of InventoryInfo field reads.
- **Builds:** 1.0.0.3840, 1.0.0.3850, 1.0.0.3999, 1.0.0.4014
- **IDs:** 690, 814, 815, 3610, 3611, 3612, 3613, 3614, 3966, 6286
- **What broke:** The resolver reproduced the stored 0xC for IsMoveableInventory and 0xB for IsPushableItemOnlyOne. Those positions now belong to PushableCheckType and NeedSaveSlotCount.
- **Root cause:** After the row change in [PF-074](#pf-074-game-build-1003840-changed-the-definition-table-and-row-layout), two automatic repairs searched for the old displacement and then read it back. The next fields used identical one-byte read instructions.
- **Fix or workaround:** Use each field's own Korean error message and verify the one-byte read with the displacement wildcarded. Two independent inspections of the 3999 and 4014 loaders put 3611 at 0xA and 3612 at 0x9. The 3576 loader still gives 0xC and 0xB. Removed both conflicting stored values from 3840 and 3850 pending fresh images. The guarded recipes can still scan there. The same review found pinned reads for HpSelector (690), ComboDamageBonus (3966) and ActorComponents::Ai (6286). Two independent paths confirmed each stored value on both 3999 and 4014. Replaced the pinned reads so the displacements can move.
- **Check that catches it now:** Patch analysis rejects auto-repairs that read back a value fully fixed in the byte pattern. The value audit flags formerly distinct offsets that coincide within one type. Database tests check all five fields together.
- **Lessons:** Cross-check a field against its name and its neighbors. The same incorrect signature can match on several builds in succession.

### PF-134: Enrolled mod regressions hidden by missing direct values

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-12, during a patch-day automation review
- **Builds:** 1.0.0.3999 and 1.0.0.4014
- **IDs:** none
- **What broke:** At the Wave 1 commit for 1.0.0.4014 the catalog showed Crimson FastLoad going from working to broken. Replaying the merge check returned no affected mod. The repaired database later showed it working again.
- **Root cause:** The gate ignored adapters and groups of replacement IDs, so it classified the old build as broken too.
- **Fix or workaround:** Use the catalog calculation for preliminary checks and final transitions. Only the comparison after quarantine decides whether to hold a merge.
- **Check that catches it now:** test_fastload_adapter_regression_and_repair and test_replacement_group_requires_all_helpers in test_patch_day.py.
- **Lessons:** Reproduce failures on the exact build commit before later repairs hide them.

### PF-135: Disk resolution made a new dump look published

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-12, during a patch-day automation review
- **Builds:** All builds
- **IDs:** none
- **What broke:** A synthetic dump with the same header and different bytes triggered a successful early exit before the second resolve.
- **Root cause:** The lookup read the database after the new disk entry had been added.
- **Fix or workaround:** Check dump fingerprints against the unmodified base and name the selected image in the report.
- **Check that catches it now:** test_patch_replay.py exercises both selection outcomes and an already known dump.
- **Lessons:** Read membership from a stable snapshot throughout a run.

### PF-136: Incomplete analysis and generation outside the candidate

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-12, during a patch-day automation review
- **Builds:** All builds
- **IDs:** none
- **What broke:** A selected Python could lack NumPy. Analysis failures could still produce an ordinary PR. Generation could write into the launching checkout or update packs during rehearsal.
- **Root cause:** Existence checks did not test imports. A failed scan became optional and paths mixed the two checkouts.
- **Fix or workaround:** Check prerequisites before launch, require complete evidence, run candidate tests before publication and restrict rehearsal outputs.
- **Check that catches it now:** test_patch_replay.py runs two synthetic builds and checks failed scans, failed analysis, include paths and pack isolation.
- **Lessons:** Test the complete pipeline with isolated inputs and verify side effects as well as exit codes.

### PF-137: An interrupted patch could leave a branch without a pull request

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-12, during a patch-day automation review
- **Builds:** All builds
- **IDs:** none
- **What broke:** A lost response during push, PR creation or merge could strand the build or make a successful merge look like a failed patch. The repair queue and draft text could disappear with the worktree. A failed poll could also leave the public status reporting failure after a successful retry.
- **Root cause:** The next run treated the branch as proof of delivery. It had no persistent record of the expected commit, PRs or completed steps. Retrying the same PR skipped the status update whenever the saved description matched, even after an intervening failure.
- **Fix or workaround:** Record the proposed tree and parent before committing, then save the commit, queue, permissions and PR text outside the worktree. Reconcile against GitHub before retrying. Check the fetched build before preparing repairs on main. Stop for review on a changed head, closed PR or uncertain repair launch. Let `patch-status.ps1` suppress duplicate updates by comparing the full status it last published.
- **Check that catches it now:** python/tests/test_patch_delivery.py interrupts pushes, both PR creates, merge confirmation, fetch and worker launch. It checks pending and merged states separately. It also tests a failed poll followed by a successful poll of the same open PR.
- **Lessons:** Read back the outcome of an ambiguous write. Bound remote calls and preserve both the analysis and the human decision.

### PF-138: Patch watch waited for a background window and forgot open updates

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-12, during a review of unattended patch day.
- **Builds:** any
- **IDs:** none
- **What broke:** An open progress window could keep the watch waiting after patch day finished. An unmerged pull request could then mark an executable handled. Other game jobs could change the game folder before patch day saw a running game. A busy slot could also leave a public running status behind and force the next poll to repeat both scans.
- **Root cause:** Windows PowerShell waited for descendants. Exit 0 covered both pending and completed updates. The patch lock excluded only patch day, and the other tools checked a text file before claiming it in a separate step. The status publisher also trusted intermediate Git commands without checking for an empty commit. The slot check came after publication and scan startup.
- **Fix or workaround:** Reinstall the [patch watch](../maintainers/MAINTAINING.md#being-told-when-a-patch-lands). It checks every five minutes, verifies Steam readiness, waits for the direct child and matches its result by run ID. It resumes pending tickets, delays failed retries and treats contention as a deferral. Game jobs reserve a shared file before touching the game. Status writes require a valid commit. Patch day reserves the slot before either scan and closes the public status if a player starts the game during the disk scan.
- **Check that catches it now:** `tests/powershell/watch.Tests.ps1` covers a real sleeping descendant, pending results, failed status writes and retries. `python/tests/test_patch_slot.py` and the Command Center guard tests cover shared reservations and job ownership. `python/tests/test_patch_resume_cli.py` checks that busy runs skip publication and scanning and that a later game launch clears the running status.
- **Lessons:** Keep scheduler state independent of background windows. An open pull request needs another check.

### PF-139: Patch day repeated unchanged audits and delayed tier 0 research

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-12, offline patch-day review.
- **Builds:** all
- **IDs:** none
- **What broke:** Patch analysis repeated a full audit even when safe repairs wrote nothing. Every tier waited for all suggestions and the repair worker waited for the merge decision.
- **Root cause:** The second audit depended only on the repair switch. The workflow treated read-only research and applying repairs as one step.
- **Fix or workaround:** Reuse a complete first audit when all inputs match and there are no edits. Maintainers may defer lower-tier suggestions and opt into read-only tier 0 research on a pinned snapshot while CI runs. Check proposals again on the merged tree before using them.
- **Check that catches it now:** `test_patch_analyze.py` covers changed inputs, quarantine and deferred suggestions. `test_auto_repair_ai.py` covers baseline failure, cancellation, stale inputs and the repair gate.
- **Lessons:** Measure the work saved on both quiet and large patches. Keep the independent checks even when research starts earlier.

### PF-140: A merged database appeared ready before its downloads were verified

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-12, patch-day automation review.
- **Builds:** Any data release, including a refresh of an existing tag.
- **IDs:** none
- **What broke:** The Hub could clear its pending notice while upload was still running. The updater could report that nothing awaited approval during private review or install data under a different tag if publication failed.
- **Root cause:** The Hub inferred release from main. The updater searched for private pull requests in the public repository.
- **Fix or workaround:** [Verify both downloads](../maintainers/MAINTAINING.md#verifying-a-data-release) before publishing the receipt used by Pages and the updater. Wait for the installed build’s own tag whenever the Hub lists the build. Retry failed builds individually. Complete only workflow-marked drafts for the same tag. Recheck both uploaded digests when refreshing the Hub.
- **Check that catches it now:** `python/tests/test_delivery.py`, `python/tests/test_data_release.py`, `python/tests/test_data_draft.py` and `tests/powershell/delivery.Tests.ps1` cover partial uploads, missing catalogs, stale receipts and public projection. Both updater fixtures give the temporary executable its own process name. They still check for a running game even when a separate game on the runner has an unreadable path.
- **Lessons:** A merge records compatibility. Only matching downloadable assets confirm publication.

### PF-141: Neighboring registrations gave the wrong class

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-12-12, offline review of fallback signatures.
- **Builds:** 1.0.0.2976, 1.0.0.3999, 1.0.0.4014
- **IDs:** 1921, 1922, 1923, 2012, 4733, 5104, 5469, 5470, 5782
- **What broke:** On 3999 and 4014 the difficulty table belonged to CheckInteractingWithOwnedObject, the sell-store factory created a key guide, and four UI lookups selected adjacent registrations. Both signatures for 2012 selected ChangeStateSubFactionNode. On 2976 they selected the quest gauge wrapper without the int64 argument.
- **Root cause:** Factory case numbers, member offsets and code distances shifted. Multiple signatures used the same displaced field. A jump or a shared prologue looked valid in either class.
- **Fix or workaround:** The GetDifficultyOption parser and description getter identify the table whose slot 1 is 1922 and reads 1923. Require the sell-store name and verify its 0x1D8 allocation and four table methods. Follow UpdateMissionGauge (2012), HideDialog (5469), ShowDialog (5470) and ArmWrestling_ChangeStatePlay (5782) by name. ResetQuest uses the same no-argument wrapper as the last event. The 2976 RTTI confirms the two-argument gauge wrapper.
- **Check that catches it now:** The [paired audit](../maintainers/MAINTAINING.md#the-value-audit) blocks a formerly matching named proof when only byte patterns agree. Database tests check the corrected values and their named proofs.
- **Lessons:** Follow the label to the constructor and verify the specialization or a known member. Check both the old and new targets.

### PF-142: Row key stores can omit the displacement

- **Status:** fixed
- **Kind:** layout
- **Reported:** 2026-12-12, offline loader review.
- **Builds:** 1.0.0.3576, 1.0.0.3999, 1.0.0.4014
- **IDs:** 452
- **What broke:** The only fallback for a key at the row base read a fixed zero from a later instruction.
- **Root cause:** A store to [RSI] or [RDI] encodes no displacement byte.
- **Fix or workaround:** Read the actual store in each named loader using [read store32](../reference/FORMAT.md#store-displacement). Keep the guarded zero-only route for older runtimes. ItemInfo gives +8 on 3576. Both loaders give zero on 3999 and 4014.
- **Check that catches it now:** Python and native fixtures cover implicit zero, explicit displacements and invalid encodings. Validation requires a legacy fallback.
- **Lessons:** Let the instruction select the displacement width. Check the adjacent field separately.

### PF-143: The address survived but the usage notes changed

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-12, offline cross-check of callers and table slots.
- **Builds:** 1.0.0.3999, 1.0.0.4014
- **IDs:** 72, 73, 3681, 5283, 5303, 5304, 5305, 5306, 5353, 5354, 5356, 5358, 5359, 5480, 5664, 5746, 6086, 6322
- **What broke:** Travel calls 4 and 5 use the result-pointer form. JitgoTtaeng methods gained one slot before historical slot 27. Several register, field-width and table notes described older code.
- **Root cause:** The method address alone did not establish slot numbers, argument registers or ownership.
- **Fix or workaround:** Kept the ID names and documented the new slots, shared container table, call to 6322, +0x540 virtual call, buff table load, ItemInfo loader registers and leading two-byte field in 5746.
- **Check that catches it now:** Compare both callers, inspect the slot before and after each shared stub and follow the field reads to the consumer before relying on a prototype.
- **Lessons:** Keep a method's historical name separate from its position in a particular table.

### PF-144: Havok controls disagreed with runtime settings and spawn ownership

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-12, offline review of the Havok Physics BSX Lua example and API 9 runtime.
- **Builds:** Build-independent Lua and runtime logic. No live game test.
- **IDs:** 692, 693, 694, 3172, 5561, 5563, 5825, 5873, 5884, 6181, 6197, 6214, 6255, 6256, 6257, 6267, 6268, 6275, 6281
- **What broke:** Dragging restitution to 0.98 blocked the entire destruction batch. Filters, effect lifetimes, lift, flinches and combat scales disagreed with their controls. A ragdoll reset changed combat. Profile labels hid failed saves and applies. Arena cleanup could remove another script's spawns and travel could continue across saves. A full queue could strand spawns on reload. Recycled IDs could carry an old actor's passive mode. A checkbox update during hot reload interrupted cleanup.
- **Root cause:** Float endpoints crossed double limits. Several settings shared global state, forced fallback values or hit caps early. A late Lua local hid profile updates, saves mutated the in-memory copy first, and queued operations lacked owner or world checks. Cleanup competed with normal commands. Removing a record without a successful logout left its passive key behind. The host rejects widget writes during teardown. The test fake also ignored section-prefixed Lua integer settings.
- **Fix or workaround:** Normalize slider endpoints and paired material values, separate blood ownership and effect timers, display lift in m/s and respect persistent body caps. Apply combat modes consistently and check player aggro on FRAME. Preserve saved profiles on write errors and report failed applies. Scope spawn tracking to each script load and invalidate travel on world changes. Reserve cleanup for live or in-flight spawns when the queue fills, and derive passive keys from tracked actors. Skip the Vortex checkbox write on unload and test reload separately from timing.
- **Check that catches it now:** `bsx_lua_havok_controls`, `bsx_lua_api9`, and `python/tests/test_bsx_blood_controls.py`. The API 9 tests cover a full queue during reload, ID reuse across kinds and record retirement before logout. In game, compare fresh decals, debris, hit reactions and two scripts' Arena spawns.
- **Lessons:** Exercise actual overlay floats at both ends, test simultaneous settings and distinguish queued commands from observed results.

### PF-145: Photo Studio presets and overrides could outlive their session

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-12, offline review of Photo Studio Pose and the BSX Lua host.
- **Builds:** All builds running the affected Lua API 9 script.
- **IDs:** 701, 1209
- **What broke:** Clipboard imports rejected valid scenes. Distinct names could overwrite a saved scene. Bookmarks lost aim. A paused script could restore a clock from another save. Rejected pose and speed requests could be saved as successful imports. A new save could inherit a stale pose offset or wind scale, and saving settings during freeze could freeze the next session. Wind replaced the selected weather. F9 and drag controls could run without approval or capture. Closing a host with multiple scripts could crash while releasing photo overrides. Stopping the last photo user after a reset could leave the studio active. Pause and resume could also restore camera settings from a previous world.
- **Root cause:** The script read clipboard text from the second return value, collapsed international names onto a shared filename, saved only camera position and treated a successful Lua call as a successful request. Native reset left Lua pose fields unchanged. A paused script can miss the save event and used to ignore the next world generation. Weather setters replace all fields. World changes close the gate for releasing input and wind. At shutdown, photo cleanup checked other entries while the runtime was destroying the script list. Old photo ownership flags and transient tweak records survived native reset.
- **Fix or workaround:** Use the text result, allocate unique filenames, keep saved direction optional and check approval and feature support. Track applied weather, merge wind, defer wind cleanup until the world is ready, clear capture in the host and clear the studio's local controls with native state. On a new world generation, drop any previous clock. Reset the environment for an inactive scene, check the clip length and propagate setter failures before saving an import. Keep world freeze out of settings. Remove each script from the list before destroying it so cleanup sees only live owners. Release ownership on pause. Forget every photo owner on global reset or world exit, and discard transient tweak records and baselines on exit.
- **Check that catches it now:** `bsx_lua_photo_studio_presets`, `bsx_lua_photo_studio_session`, `bsx_lua_examples`, `bsx_lua_api4`, `bsx_lua_server_commands` and `bsx_lua_api9`.
- **Lessons:** Check the next exported scene and the next player action after resetting. Test an unapproved script, a client-only script and a fully enabled script separately.

### PF-146: Lua reload and pause lost track of script work

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-12, offline BSX Lua host tests.
- **Builds:** All builds running the affected Lua host.
- **IDs:** none
- **What broke:** Changing or removing a provider left indirect consumers running with stale state. Pausing after a one-shot timer was queued could silently lose the callback.
- **Root cause:** Reload visited direct dependents only and could forget a removed folder when reusing its slot. Deferred dispatch consumed a one-shot reference even when its script was paused.
- **Fix or workaround:** Collect all consumers from the previous manifests, stop the batch and restart in dependency order from the fresh manifests. Keep queued one-shot handles and references pending until resume, cancellation or teardown.
- **Check that catches it now:** `bsx_lua_reload` exercises a three-script chain, removal, failure, cycles and recovery. `bsx_lua_lifecycle` pauses between deferral and dispatch and checks the callback fires once.
- **Lessons:** Exercise transitions after work has been queued and verify both disabling and recovery across multiple levels of dependencies.

### PF-147: BSX Overlay timed out before the first FRAME

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-12, a player supplied two BSX startup logs.
- **Builds:** 1.0.0.4014 with BSX Overlay 0.7.1
- **IDs:** none
- **What broke:** With `[Overlay] Enabled=1`, the overlay switched off 30.004 seconds after loading. BSX bound key callbacks to the FRAME thread 6.643 seconds later. F10 could no longer open the overlay.
- **Root cause:** The watchdog started at early plugin load. Standalone DX12 needs a FRAME after swap-chain creation before the worker can inspect the queue. A successful creation could already be waiting while the log still reported that creation was missing. The wrapper message alone could not establish whether Streamline forwarded the call.
- **Fix or workaround:** Allow 120 seconds for the first accepted FRAME, then a fresh 30 seconds for discovery. The independent watchdog reports the phase and progress through creation, a later FRAME, queue inspection and Present. Keep the exact queue and successful Present requirements.
- **Check that catches it now:** `bsx_overlay_discovery` replays the reported delay and checks both deadlines. `bsx_overlay_startup_no_frame` and `bsx_overlay_startup_timeout` exercise a blocked worker. `bsx_overlay_renderer` checks deferred factories and pending creations. A slow launch with [overlay diagnostics](../../bsx/overlay/README.md#frame-generation-and-diagnostics) still needs an in-game retest.
- **Lessons:** Give slow launches a separate time budget when a required callback can arrive late. Track successful capture separately from permission to inspect it.

### PF-148: EffectSpawnDesc grew by 8 bytes on 1.0.0.3999 and 1.0.0.4014

- **Status:** fixed
- **Kind:** layout
- **Reported:** 2026-12-12, by live-game testing of `spellcraft_enchants` on `1.0.0.4014`, where weapon and world VFX spawns logged `effect spawn fault`.
- **Builds:** 1.0.0.3999, 1.0.0.4014. Earlier builds (`1.0.0.3576` through `1.0.0.3850`) use the `0x1E0` layout.
- **IDs:** 3051, 5433, 5906, 6073, 6128
- **What broke:** Every `game.vfx.spawn` call faulted inside `WhiteCrowCompanionFunctionA` (`5433`), and native blood VFX spawning in `blood_physics_runtime.cpp` wrote into shifted tail offsets of `EffectSpawnDesc`.
- **Root cause:** The embedded `EffectParam` member (`desc + 0x88`, initialized by `ReflectObjectDerivedDefaultConstructorA` `5906`) grew from `0x110` to `0x118` bytes on `1.0.0.3999` and `1.0.0.4014`, expanding `EffectSpawnDesc` from `0x1E0` to `0x1E8` bytes and shifting `target_weak_ref` (`0x198 -> 0x1A0`), `target_bone_id` (`0x1A0 -> 0x1A8`), `tail_scale` (`0x1A4 -> 0x1AC`), and `tail_flags` (`0x1D8 -> 0x1E0`). Writing `1.0f` (`0x3F800000`) to `0x1A4` corrupted the upper 32 bits of `target_weak_ref` at `0x1A0`, causing a non-canonical pointer dereference inside `5433`.
- **Fix or workaround:** Added fail-closed `cdal::hooks::read_original` decoders (`parse_effect_spawn_desc_dtor` from `3051` -> `6128`, and `parse_effect_spawn_desc_ctor` from `6073` when present) in `bsx/lua/vfx_runtime.hpp`, enlarged the stack descriptor buffer to `0x280` bytes (`kEffectSpawnDescBufSize`), and switched both `bsx/lua/vfx_runtime.cpp` and `bsx/lua/blood_physics_runtime.cpp` to the decoded offsets.
- **Check that catches it now:** `bsx_lua_api4` (`m2_vfx_runtime_native_unit`) tests real `1.0.0.4014` bytes for `3051`/`6128` and `6073`, synthetic `1.0.0.3850` fixtures, and mismatch rejection. Live `game.vfx.spawn` and blood VFX spawns require an in-game retest on `1.0.0.4014`.
- **Lessons:** Never assume tail fields after an embedded reflected struct keep fixed offsets across patches; decode them from original destructor and constructor instructions before calling native spawn helpers.

### PF-149: Photo Studio Pose stuttered after returning to the Default expression

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-12, by live-game testing of Photo Studio Pose on `1.0.0.4014`, where switching expressions and returning to Default caused rapid random body and animation stutter until resetting the pose.
- **Builds:** 1.0.0.4014 and all builds running `BSX.Lua` photo pose hooks.
- **IDs:** 2028, 6295, 6297, 6310, 6318
- **What broke:** Starting a pose, selecting facial expressions, and then selecting Default caused the character's pose and upper/full body to jerk rapidly and randomly while advancing `Update` out of lockstep.
- **Root cause:** Five bugs interacted in `bsx/lua/photo_pose_runtime.cpp` and `bsx/lua/photo_pose_core.hpp`: `detour_update_scene` called `update_kliff_ease_and_scrub_seh` for every Kliff child model (head, hair, gear) rather than only `kliff_body_model`; Layer 1 pending checks read the global `ap + 0x21` byte instead of Layer 1's request slot `[ap + 0x1D8] + layer * 0xA0`, so face requests suppressed Layer 1 snapping and seeking; Layers `7` (`FullbodyAdditive0_Transition`) and `8` (`FullbodyAdditive1_Transition`) were not suppressed or guarded during a pose, firing once `PreUpdate` resumed for expression switches; returning to Default expression cleared `expr_override_active` before issuing a `0.2s` `StopLayer` fade-out while `PreUpdate` returned to `dt = 0.0f`, stranding Layers `5` and `6` in fade state `3`; and unblocking Layer `5`/`6` game calls during an active pose let `AnimPlayer::Update` (`6318`) auto-play random `Face%#_Layered` clips.
- **Fix or workaround:** Scoped `update_kliff_ease_and_scrub_seh` to `kliff_body_model`, added per-layer `has_pending_layer_req_unsafe`, included Layers `7` and `8` in `core::is_suppressed_body_layer`, blocked game animation calls on Layers `5` and `6` whenever `pose_override_active || expr_override_active` (`core::should_block_game_anim_layer`), stopped Layer `5`/`6` with `0.0f` fade and scrub sampling when a pose is active (`core::face_layer_stop_fade_sec`), and snapped stranded `state == 3` face blends once cleared. Also removed the built-in starter scenes from `photo_studio_pose` (`studio_scenes.lua`).
- **Check that catches it now:** `photo_pose_core_tests` covers suppressed layers `7`/`8`, `should_block_game_anim_layer`, and `face_layer_stop_fade_sec`, while `bsx_lua_photo_studio_presets` and `bsx_lua_photo_studio_session` verify preset and session behavior without starter scenes. In-game switching between poses, facial expressions, and Default still requires live confirmation on `1.0.0.4014`.
- **Lessons:** Check every `AnimPlayer` layer slot rather than assuming Layers `0..6` cover all full-body additives, inspect per-layer pending request headers when gating seeks, and flush stop fades immediately whenever `PreUpdate` returns to zero delta time.

### PF-150: Studio Check and port-scan flagged dual-build code and Win32 export hooks

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-13, by a mod author checking a dual-build (`KC_CDAL`) mod in CDAL Studio after completing the CDAL port.
- **Builds:** Build-independent static source scan (`port-scan` and CDAL Studio Check).
- **IDs:** none
- **What broke:** Studio Check reported five remaining blockers on a finished dual-build port: `DllMain` calls inside the standalone `#else` branch, an `#ifndef KC_CDAL` `.rc` binary resource and `.uibin` UI files, `LoadLibraryW(kXiDlls[i])` over a constant XInput DLL array, offline development scripts under `packaging/`, and `MH_CreateHook` on `GetProcAddress` Win32 system DLL exports plus `MH_Initialize()`.
- **Root cause:** `check.rs` and `startup.rs` inspected un-preprocessed C/C++ source without stripping `#else` / `#ifndef KC_CDAL` / `#if 0` blocks; `.rc` scanning skipped `left_out()` filtering and `ASSET_EXTS` omitted `.uibin`/`.uibinary`; `LoadLibrary` only checked inline string literals; `VENDOR_DIRS` and `SKIP_DIRS` did not skip `packaging/`; and `HOOK_CALLS` treated `MH_CreateHook` on `GetProcAddress` Win32 system DLL pointers as game hooks, leaving `MH_Initialize()` flagged as well.
- **Fix or workaround:** Added `strip_left_out()` preprocessing to `startup::read` and `check::run`; applied `left_out()` to `.rc` files and added `.uibin`/`.uibinary` to `ASSET_EXTS`; resolved same-file constant `SYSTEM_DLLS` arrays/initializers in `LoadLibrary`; skipped `packaging/` in source and enrollment scans while still scanning carried `.asi`/`.dll` files; classified `MH_CreateHook` calls resolved from same-file `GetProcAddress` on `SYSTEM_DLLS` as DLL export hooks; and exempted `MH_Initialize()` in `check::run` when only DirectX or DLL-export hooks remain.
- **Check that catches it now:** `studio::core::startup::tests::dual_build_dllmain_skips_non_cdal_and_if_zero_branches`, `studio::core::scan::tests::dual_build_rc_system_dll_arrays_packaging_and_proc_hooks`, `studio::core::check::tests::dual_build_dllmain_and_system_dll_hooks_pass_check`, `python/tests/test_tools.py::test_port_scan_dual_build_rc_arrays_packaging_and_proc_hooks`, and `python/tests/test_studio_parity.py::test_dual_build_scan_parity`.
- **Lessons:** Keep `check.rs`, `startup.rs`, and `.rc` resource scans aligned with the same `#if` / CDAL-switch preprocessing used by `scan.rs` and `port_scan.py`, and resolve same-file constant Win32 DLL arrays and `GetProcAddress` targets before flagging non-game hooks.

### PF-151: BSX Overlay accepts clicks without a visible cursor

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-13 and 2026-12-14, by players using Crimson Frame. One occasionally saw the cursor after switching away from the game and back.
- **Builds:** One player reported ReShade 6.8.0 with full add-on support and RenoDX. Their log confirms game build 1.0.0.4014, CDAL 0.9.2 and BSX Overlay 0.7.2 using the ReShade callback with API 17 and ImGui table 19191. The other player's renderer is unknown.
- **IDs:** none
- **What broke:** The menu could still respond to clicks with no pointer visible. Players also reported that a second F10 sometimes left the window open.
- **Root cause:** Confirmed one way to lose the pointer in Edit mode. With the Windows cursor hidden and ReShade's menu closed, BSX sets `MouseDrawCursor` through ImGui table 19191. [ReShade 6.5.1](https://github.com/crosire/reshade/blob/v6.5.1/source/imgui_function_table_19191.cpp#L13) returns live state. The [6.6.2](https://github.com/crosire/reshade/blob/v6.6.2/source/imgui_function_table_19191.cpp#L290-L295) and [6.8.0](https://github.com/crosire/reshade/blob/v6.8.0/source/imgui_function_table_19191.cpp#L290-L295) adapters refresh a copy on each read. Button and position reads work, but the renderer never sees the write. This matches the reported ReShade setup. The offline reproduction needed neither RenoDX nor frame generation. The log shows one BSX registration for plain F10, but does not record individual presses or the pin setting.
- **Fix or workaround:** BSX checks a fresh `GetIO()` after requesting the pointer. If the request did not reach ReShade, it draws an outlined arrow on the foreground list after script drawings. The fallback runs only in Edit mode with the Windows and ReShade pointers hidden. [Pinning](../../bsx/overlay/README.md#build-and-use) still controls whether F10 closes the menu or switches to Play.
- **Check that catches it now:** `bsx_overlay_interaction` exercises both live and copied IO, invalid positions, existing cursors and inactive menus. Offline checks against ReShade 6.5.1, 6.6.2 and 6.8.0 with their matching ImGui versions verified clicks, the native cursor on 6.5.1 and the fallback on the other two. The maintainer confirmed the cursor fix worked in game with the test DLL.
- **Lessons:** Check whether the player can interact with the menu before diagnosing a missing pointer. The standalone renderer (`bsx/overlay/renderer.cpp`) uses its own ImGui context. Play mode deliberately returns input to the game.

### PF-152: Stale spell targets and queued changes mistaken for successful hits

- **Status:** workaround
- **Kind:** contract
- **Reported:** 2026-12-13, from offline Lua simulations of targeting, visual effect refusal and actor stat requests.
- **Builds:** Lua script behavior independent of game build. In-game reproduction is pending.
- **IDs:** none
- **What broke:** A last-observed key could select an out-of-range or friendly actor. A missing target could center splash on the player or leave coordinates unset. A failed visual spawn could leave a simulated flight running. A refused stat request could be counted as accepted.
- **Root cause:** The target observer stores a previous observation. A protected Lua call can succeed while the helper returns nil and a reason. Even a true queue result only confirms acceptance.
- **Fix or workaround:** Use [API 10 selection and casting](../guides/BSX_ABILITIES.md) for new scripts. Reject missing coordinates, check the actual request result, stop flight on effect loss and revalidate the actual contact before any separate effect. Existing scripts need to opt in.
- **Check that catches it now:** `bsx_lua_abilities` exercises stale and mismatched observations, allegiance, range, missing coordinates, refusal, missed shots and interruptions. `bsx_lua_api10` covers the host gates and equipment key versus row.
- **Lessons:** Keep intended target, physical contact, queue acceptance and observed damage separate. Avoid inferring release or impact from an animation transition.

### PF-153: Arc Beacon shortcut collided with game controls

- **Status:** workaround
- **Kind:** contract
- **Reported:** 2026-12-13, a tester reported the Ctrl and Alt modifiers were already used in game.
- **Builds:** Input mapping depends on the player's bindings.
- **IDs:** none
- **What broke:** Arc Beacon used a fixed keyboard chord that could also trigger game controls.
- **Root cause:** BSX observes input. Registering a shortcut leaves the game's own binding active.
- **Fix or workaround:** The tester also had mouse buttons bound in game. The example defaults to O. Set `Hotkey` in the script's `settings.ini` to an available button and reload.
- **Check that catches it now:** `bsx_lua_abilities` checks O and overrides for Mouse 4, Mouse 5 and middle-click. Only the player can confirm that a particular button is free in their setup.
- **Lessons:** Keep frequently used gameplay shortcuts configurable and log the selected binding.

### PF-154: Arc Beacon gave no visible response without a target

- **Status:** workaround
- **Kind:** contract
- **Reported:** 2026-12-13, during a live test with the shortcut set to O. The separate on-hit effect worked.
- **Builds:** 1.0.0.4014 with the experimental Lua API 10 host.
- **IDs:** none
- **What broke:** Four presses reached the cast callback. All four logged `no eligible target` and stopped before the effect request.
- **Root cause:** The example required a visible hostile for every launch. The old message did not distinguish range, allegiance and visibility, so the exact filter in this session remains unknown.
- **Fix or workaround:** [Arc Beacon](../guides/BSX_ABILITIES.md) opts into a forward visual when the search completes without a target. It reports selection counts and shows flight or refusal feedback when the overlay is available. Required targets and failed visibility queries still refuse the fallback.
- **Check that catches it now:** `bsx_lua_abilities` tests the O binding, empty searches, blocked sight lines, stale snapshots, explicit restrictions, collision and cancellation. A live retest is pending.
- **Lessons:** Trace input, target selection and effect activation separately. An on-hit effect can work independently of all three.

### PF-155: Arc Beacon reported flight without a visible effect

- **Status:** workaround
- **Kind:** contract
- **Reported:** 2026-12-13, a tester saw cooldown and flight notices but no visible Arc Beacon.
- **Builds:** 1.0.0.4014 with the experimental Lua API 10 host.
- **IDs:** none
- **What broke:** Two forward casts ran for about 1.38 seconds and ended without contact. The script selected an equipment effect for free flight. The nearest 16 rows often had no usable faction.
- **Root cause:** A prepared instance was enough to show the flight notice. It gave no proof that particles were visible. In one live sample, 34 of 35 nearby actors had unknown faction. The camera looked down with a vertical component of -0.332 from a hand height of one metre, putting the old path below foot height after three metres. A downward query at that location reported no contact on either tested layer. The exact particle rendering failure and collision coverage remain unconfirmed.
- **Fix or workaround:** [Arc Beacon](../guides/BSX_ABILITIES.md) prefers a loaded lightning projectile, draws a projected charge and trail and logs the emitter, position and draw results. Forward flight levels downward pitch. Normal actors with unknown faction no longer consume the 16 checks.
- **Check that catches it now:** `bsx_lua_abilities` tests a crowded snapshot, downward camera aim, the projected glow and trail, and cleanup. A live retest confirmed a visible shot. The log showed 11 emitters and no measured drift. The separate contributions of the native particles and overlay are unconfirmed.
- **Lessons:** Verify hand placement, direction, effect choice, screen projection and actual particle visibility independently. Foreground drawing does not prove scene visibility or contact.

### PF-156: Arc Beacon passed through enemies and ended silently

- **Status:** workaround
- **Kind:** contract
- **Reported:** 2026-12-13, a tester saw forward flight through enemies with no sound or final burst.
- **Builds:** 1.0.0.4014 with the experimental Lua API 10 host.
- **IDs:** none
- **What broke:** Every launch in the run used forward fallback. Native segment checks reported no contact on completed flights. The example had no sound, impact or damage path.
- **Root cause:** Normal actors with unknown factions were excluded even when attacking. The native ray did not identify an actor in the reported flight. The exact collision coverage remains unverified.
- **Fix or workaround:** [Arc Beacon](../guides/BSX_ABILITIES.md) opts into aggro checks, following moving targets, and estimating actor contact along the travelled segment. Play game sounds and burst at the endpoint. Recheck hostility, range and visibility before any opt-in HP or impulse request. Exclude the direct actor from splash.
- **Check that catches it now:** `bsx_lua_abilities` covers the O binding, moving actors, native contact priority, blocked and duplicate splash targets, cancellation, stale reads and queue refusals. A tester confirmed flight and damage. See PF-157 for the low-HP issue.
- **Lessons:** An active visual, estimated overlap, physics contact, queued change and observed HP are distinct. Avoid counting any of them as a native skill hit.

### PF-157: Arc Beacon looked artificial and repeated hits left low HP unchanged

- **Status:** workaround
- **Kind:** contract
- **Reported:** 2026-12-13, a tester heard synthetic sound, saw a drawn effect and reported enemies surviving repeated casts.
- **Builds:** 1.0.0.4014 with the experimental Lua API 10 host.
- **IDs:** 10, 14, 47, 252, 253, 305, 317, 333, 338, 339, 690
- **What broke:** Client samples showed HP falling from 55 to 30 to 5. Three more direct requests left the same actor at 5 in each 0.22 second sample. Another direct request left 30 HP unchanged at that interval.
- **Root cause:** The example layered foreground shapes over the game effect and played synthesized PCM. The generic stat queue supplied no source actor and discarded the outcome. Those logs cannot distinguish a delayed update, refusal, incapacitation or missing death processing. The exact cause of the last-hit failure remains open.
- **Fix or workaround:** [Arc Beacon](../guides/BSX_ABILITIES.md) uses game lightning and Wwise cues. Submit one bounded HP request with a checked controlled source and target on the existing server drain. Report stored server HP, the dead flag, later client reads and death observations independently. Leave generic stat changes untouched.
- **Check that catches it now:** `bsx_lua_api10` checks bounds, expiry, ticket ownership, reset and readback. `bsx_lua_abilities` checks game event fallback, contact and separate splash targets. In a follow-up session the tester confirmed the visuals. Client HP fell from 63 to 38 to 13 while the server receipts reported faults. Log the fault stage and never retry automatically. See PF-159 for the later lethal trace and PF-158 for audio.
- **Lessons:** A queued stat request gives no guarantee of death or kill credit. Preserve native status decisions and compare both realms before drawing conclusions.

### PF-158: Arc Beacon had no launch or impact sound

- **Status:** workaround
- **Kind:** contract
- **Reported:** 2026-12-13, a tester heard no sound from Arc Beacon with Game sound effects enabled.
- **Builds:** 1.0.0.4014 with the experimental Lua API 10 host.
- **IDs:** 1094, 1680, 1920, 2041
- **What broke:** With Wwise initialized, all eight launches and six impacts ended with a zero playing ID.
- **Root cause:** The script tried event names without requesting their banks. Valid catalog names can refer to unloaded events. A zero playing ID alone cannot distinguish this from a playback object problem.
- **Fix or workaround:** [Arc Beacon](../guides/BSX_ABILITIES.md) tries resident audio first. For selected finite cues, BSX can request the corresponding game bank, retry once and record the result. Release only references acquired by BSX.
- **Check that catches it now:** `bsx_lua_api10` checks input, ownership, retention limits, reset and retry timing. `bsx_lua_abilities` checks the bank pairs, fallback and mute setting. A follow-up run confirmed both banks loaded and both cues played. The tester described falling stones with the Ludvig cue and a late, weak strike with the weather cue. On 2026-12-14 the log placed the weather event in the burst frame. Its bank specified 0.3 seconds of initial delay and −18 dB makeup gain. Arc Beacon now requests `sfx_expl_thunder`, whose two layers have no initial delay. In-game volume and timing need a listening test.
- **Lessons:** Check event registration separately from catalog membership and actual sound output.

### PF-159: Arc Beacon left the client alive at zero server HP

- **Status:** workaround
- **Kind:** contract
- **Reported:** 2026-12-13, a tester found Arc Beacon still could not finish enemies.
- **Builds:** 1.0.0.4014 with experimental Lua API 10.
- **IDs:** 10, 341, 385, 2314, 2346, 5508, 5873, 6182, 6198, 6199, 6206, 6207, 6510, 6511
- **What broke:** Thirteen requests faulted during application. One target went from 63 to 38 to 13 on the client. After the next hit, the server read zero twice while the client still showed 13. Another target stayed at 5 on the client. On 2026-12-14, after the recoil change, the tester reported delayed damage and missing Combat Meter numbers. Nine direct and splash receipts took 0.40 to 1.27 seconds.
- **Root cause:** The queued event drain called the HP path outside the target’s native damage record. The [HP path](../research/COMBAT_MAPPING.md#server-damage-records) can update the stat before using that record for depletion and attribution. The precise faulting instruction was not captured. The workaround waited for periodic updates. The stat recursion guard also suppressed the meter event.
- **Fix or workaround:** Request a zero-elapsed pass on the server drain. Fall back to the periodic pass only before attempting damage. Require the target’s own unused status record and revalidate both actors. Publish the confirmed loss once after readback. Allow the game to finalize the result. If no matching pass arrives within 1.5 seconds, expire the ticket without changing HP. Never retry a partially applied hit.
- **Check that catches it now:** `bsx_lua_api10` covers missing and mismatched frames, occupied records, one-time consumption, expiry and reset. On 2026-12-14 a tester saw enemies stand still before dying. A receipt showed 5 → 0 HP with the dead flag clear 625 ms after contact. The earlier impulse had been requested at contact and the two-second observation window captured no death event. Arc Beacon now requests a short recoil and uses the matching depletion receipt for a finite dynamic ragdoll and a capped chest impulse. `bsx_lua_abilities` replays that delay, checks direct and radial directions, rejects stale or replaced targets and verifies no second push on a later death. The tester confirmed the revised impact. The API tests also cover the requested frame and meter attribution. The follow-up session recorded eight direct and two splash receipts on the requested pass in 0.01 to 0.22 seconds. The offline meter test recorded one outgoing number for a confirmed loss. Check regeneration and floating text in game.
- **Lessons:** Server-thread execution alone does not establish a valid damage context. Zero stored HP does not prove a death.

### PF-160: BSX Lua and CoSave rejected Wine/Proton drive and host mount ancestors

- **Status:** fixed
- **Kind:** contract
- **Reported:** 2026-12-16, by a Linux/Proton contributor testing BSX Lua under GE-Proton and CachyOS Proton.
- **Builds:** All builds running BSX Lua or BSX CoSave under Wine/Proton.
- **IDs:** none
- **What broke:** Every BSX Lua script failed sandbox path validation under Proton (`reparse points are forbidden`), and BSX CoSave's `safe_path()` rejected paths along the same Wine drive and Linux mount ancestors.
- **Root cause:** Proton launches games through Wine's `Z:` drive, where Wine exposes `Z:\` and Linux host mount points (such as `/home` and external Steam libraries) as `IO_REPARSE_TAG_MOUNT_POINT` (`0xA0000003`) entries. Some Proton builds omit `FILE_ATTRIBUTE_REPARSE_POINT` from `GetFileAttributesW` on host mounts while the opened handle still reports the mount-point tag, whereas Wine directory symlinks set `FILE_ATTRIBUTE_REPARSE_POINT` in `GetFileAttributesW` without that handle tag.
- **Fix or workaround:** In `bsx/lua/filesystem.cpp` and `bsx/src/cosave_io.cpp`, detect Wine via `ntdll.dll`'s `wine_get_version` export, check the union of `GetFileInformationByHandle` and `GetFileAttributesW` attributes so Wine directory symlinks stay rejected, and accept `IO_REPARSE_TAG_MOUNT_POINT` (`FileAttributeTagInfo` on the opened handle) only for strict ancestors above the sandbox root (`remaining > 0`, normalizing trailing empty components). The sandbox root itself, every entry below it, Unix directory symlinks, and all native Windows paths keep strict reparse-point and hard-link rejection.
- **Check that catches it now:** `bsx_lua_host` (`filesystem`) and `bsx_cosave` verify that native Windows still rejects `IO_REPARSE_TAG_MOUNT_POINT` ancestors above a script or CoSave root (including paths with trailing separators); GE-Proton and CachyOS Proton runs verify host mount acceptance and symlink ancestor rejection under Wine.
- **Lessons:** When running Win32 sandbox checks under Wine/Proton, inspect both `GetFileAttributesW` and handle `FileAttributeTagInfo`, and scope any host-mount exemption strictly to ancestors above the sandbox root while keeping native Windows behavior unchanged.

### PF-161: First manual load reached save completion without a CoSave queue record

- **Status:** investigating
- **Kind:** contract
- **Reported:** 2026-12-15 by the author of The Unbelievable Tales of Finn the Boastful in [issue 38](https://github.com/cdal-dev/CDAL/issues/38).
- **Builds:** 1.0.0.4014 with CDAL 0.9.2 and BSX 0.7.2. The separate local reproduction used CDAL 0.9.1.
- **IDs:** 41, 181, 373, 374, 440, 2219, 6322
- **What broke:** The first manual title load reached both completion events without a queued local load. Quest reads stayed pending and autosave publication was refused.
- **Root cause:** A manual load can enter the shared implementation directly, bypassing the LoadSlot entry that started the CoSave token. The original reporter's installation has not been isolated.
- **Fix or workaround:** Observe one [verified LoadSlot path](../../bsx/COSAVE.md#native-pipeline-and-refusals). Require the same local queue, accepted return, matching slot, key and generation. Preserve native read witnesses and fingerprints.
- **Check that catches it now:** Replay direct and forwarded paths, a missing queue and a mismatched key. On 2026-12-16 a cold slot 107 load queued once, read the owner data and allowed Lua access at first readiness.
- **Lessons:** Compare the observed load path and its token before attributing a missing slot to file contents.

### PF-162: Lua reported Kliff when a Damiane save showed two different player actors

- **Status:** investigating
- **Kind:** contract
- **Reported:** 2026-12-15 by the Finn author at Stoneward port in [issue 38](https://github.com/cdal-dev/CDAL/issues/38).
- **Builds:** 1.0.0.4014 with BSX 0.7.2 and CDAL 0.9.2. A separate local reset was observed with CDAL 0.9.1.
- **IDs:** 62, 182, 185, 186, 191, 193, 194, 306, 776, 6486
- **What broke:** The primary actor stayed Kliff while input and camera followed Damiane. In a separate load, the game returned control to Kliff before the first readiness callback.
- **Root cause:** Lua used the actor manager's primary actor. Non-save readiness required that actor to equal the controlled actor. The reason for the game's separate change of focus is still unknown. In a subsequent test, the optional recovery plugin failed at startup with `CDAL not initialized`. Linking `cdal_runtime` without defining `CDAL_SHARED` left its C++ feature checks using a separate resolver.
- **Fix or workaround:** Use [verified focused reads](../../bsx/lua/GAME_READS.md#focused-character-observation-gamefocused_player-and-character_changed). Check ownership, field entry and fresh input and camera before allowing a split. Keep [one-shot recovery](../../bsx/EVENTS.md#experimental-character-recovery) experimental and opt-in. Define `CDAL_SHARED` on the plugin and its test target.
- **Check that catches it now:** Replay a stale camera, unrelated requests and the first save callback. On 2026-12-16 the paired test held readiness for 952 ms and delivered one save event for Damiane with matching Lua positions and CoSave ready. A later slot 0 load kept Kliff. Both recovery targets now fail to compile without `CDAL_SHARED`. With that definition restored, a direct title load of slot 107 queued one recovery and delivered Damiane at the first public `WORLD_READY` after a 1,036 ms hold. Lua positions agreed and CoSave was ready. Oongka and the original quest remain unverified.
- **Lessons:** Compare the first public callback against actual control. A later correct actor can hide an earlier incorrect notification.

### PF-163: Auto-repair deleted a neighboring symbol when an opening brace lacked indentation

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-17, during unattended patch day for 1.0.0.4084 when `cdal gen` failed with `ids.lock.json: id 4631 (ActorPossessionData::ReadBinary) was removed`.
- **Builds:** 1.0.0.4084 (affected any build where `apply_safe_repairs` edited a symbol with an unindented opening brace).
- **IDs:** 4631, 4632
- **What broke:** Wave 1 auto-repair replaced `StageChart_Function::ReadBinary` (4632) in `db/symbols/definition_readers.json` and silently deleted the preceding symbol `ActorPossessionData::ReadBinary` (4631), aborting `cdal gen` and halting the patch-day run.
- **Root cause:** Symbol 4632's opening `{` sat at column 0 instead of 4-space indented (along with nine other symbols across six `db/symbols/*.json` files). `repair._replace_symbol()` scanned upward only for `indent + "{"` (`"    {"`), skipped past 4632's unindented `{`, matched 4631's `"    {"`, and overwrote both records with 4632 alone. Its post-edit guard checked only that symbol `sid` matched the new dict and never checked that all other symbols in the file survived.
- **Fix or workaround:** Hardened `repair._replace_symbol()` to match `lines[i].strip() == "{"` when locating the opening brace and to accept the line-edit fast path only when the reparsed JSON equals `{**orig, "symbols": expected}` (falling back to `json.dumps` otherwise). Fixed all ten misindented opening braces across `db/symbols/*.json`.
- **Check that catches it now:** `test_replace_symbol_preserves_neighbors_with_unindented_open_brace` in `python/tests/test_patch_analyze.py` covers both an unindented `{` and a misindented `}`, proving every neighboring symbol remains untouched.
- **Lessons:** A line-level JSON editor must validate the entire parsed document against the expected transformation, not just the single edited entry.

### PF-164: Hub pending notice showed Download status unknown during patch day

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-17, by the maintainer checking the public Hub during the 1.0.0.4084 patch day.
- **Builds:** 1.0.0.4084 (any unmerged game patch while `delivery.apply_to_site()` populated `latest_game.delivery`).
- **IDs:** none
- **What broke:** While patch day was running for 1.0.0.4084, the Hub showed `Data under review` instead of `Updating Now`; once patch day stopped with `state: "failed"`, the Hub flipped to `Download status unknown`.
- **Root cause:** `delivery.project()` set `delivery` to `"unknown"` when `latest not in builds` and `patch_day == "failed"`, and `site_hub._pending_notice()` checked `latest_game.get("delivery")` before `latest_game.get("patch_day")`, making the `Updating Now` and `Ready to Merge` branches unreachable whenever `delivery.apply_to_site()` ran.
- **Fix or workaround:** Updated `delivery.project()` to keep `delivery == "checking"` whenever `patch_day` is `"running"`, `"failed"`, or `"finished"` for an unmerged build, and moved the `patch_day` check ahead of `delivery` in `site_hub._pending_notice()` so active or retrying patch-day runs always show `Updating Now` (`CDAL update in progress`) and never a failure or unknown status.
- **Check that catches it now:** `test_unmerged_patch_day_never_reports_unknown_or_failure_on_hub` in `python/tests/test_delivery.py` and `test_hub_pending_notice_shows_in_progress_when_patch_day_failed` in `python/tests/test_site.py` cover `patch_day` paired with live `delivery` states.
- **Lessons:** Test UI rendering functions with the full post-projection payload that the workflow writes, not only hand-built dicts missing `delivery`.

### PF-165: Task Scheduler job object terminated detached Wave 2 Auto-Repair AI hook

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-17, after unattended Wave 1 patch day for 1.0.0.4084 spawned `tools/auto-repair-ai.ps1` and exited 8 seconds later leaving a 0-byte `auto-repair-ai-1.0.0.4084.log`.
- **Builds:** 1.0.0.4084, 1.0.0.4090 (any Windows unattended run launched from `CDAL patch watch`).
- **IDs:** none
- **What broke:** `patch_day.start_auto_repair_hook()` reported starting `tools/auto-repair-ai.ps1`, but the Wave 2 worker exited before writing its first log line when `CDAL patch watch` finished. On `1.0.0.4090`, even after adding a `CREATE_BREAKAWAY_FROM_JOB` attempt with `PermissionError` fallback to WMI, Windows 11's nested Task Scheduler Job Object accepted `CREATE_BREAKAWAY_FROM_JOB` without raising `PermissionError` and still killed the child 7 seconds later when the task exited.
- **Root cause:** `DETACHED_PROCESS`, `CREATE_NEW_PROCESS_GROUP`, and `CREATE_BREAKAWAY_FROM_JOB` are not reliable under Windows 11 nested Task Scheduler Job Objects: breakaway can succeed silently on an inner job while leaving the process trapped in an outer job that terminates all descendants on task exit.
- **Fix or workaround:** Updated `patch_day.start_auto_repair_hook()` and `launch_progress_window()` to spawn via WMI `Win32_Process.Create` FIRST on Windows (starting under `WmiPrvSE` completely outside every Task Scheduler Job Object while preserving user credentials, `agy`, and `gh` sign-in), falling back to `Popen(..., CREATE_BREAKAWAY_FROM_JOB)` only if WMI fails. The WMI wrapper redirects its own output to `auto-repair-launch-<build>.log` (never `auto-repair-ai-<build>.log`) and explicitly clears unset `CDAL_PREVIEW_DIR` / `CDAL_REPAIR_AUTO_MERGE` / `CDAL_REPAIR_ALL_TIERS` variables.
- **Check that catches it now:** `test_start_auto_repair_hook_passes_automation_flags_and_prefers_wmi_on_windows` in `python/tests/test_patch_day.py` covers WMI-first launch on Windows, `Popen` fallback when WMI fails, separate launch-log redirection, and env-flag scrubbing.
- **Lessons:** On Windows, always escape scheduled-task Job Objects via WMI `Win32_Process.Create` first; never rely on `CREATE_BREAKAWAY_FROM_JOB` throwing `PermissionError` to tell whether a child escaped every outer job.

### PF-166: Enrolled hybrid mod showed working after patch while non-CDAL pinned features went off

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-17, after auditing Crimson FastLoad on `1.0.0.4084` with CDAL `0.9.2` and `cdal-1.0.0.4084.cdal`.
- **Builds:** 1.0.0.4084 (any game patch before an enrolled hybrid mod updates its private build-pinned table).
- **IDs:** 1255
- **What broke:** After Wave 1 and Wave 2 completed for `1.0.0.4084`, `docs/reference/mods.md`, `docs/reference/mods.json`, the Hub's Enrolled Mods tab, and the Discord mod status board all reported Crimson FastLoad as working (`100%` kept after an update, all 11 enrolled features on). In an actual `1.0.0.4084` game run, roughly 17 non-CDAL features backed by FastLoad's private PE-timestamp table (`LoadingClockSpeed`, `LowLighting`, `FastRenderWhileLoading`, `SkipPhaseWaits`, `LobbyTerrainWait`, `SaveTerrainWait`, `PausePass1Terrain`, `AntiLagWhileLoading`, `ReflectionCache`, `StartupTelemetry`, `ServerPoll`, `UpscalerProbeCache`, `TerrainCollisionCache`, extra `StartupPoll` sites, `HoldTime`, `AutoCloseItems`, `ReviveButtonsAfter`, `CutsceneFastForwardSpeed`, `PopupProbe`, and the `ProfileStages` frame probe) disabled themselves with `no addresses for this game build`. Startup covered time regressed from 12.2-15.2 s on `1.0.0.4014` to 20.2 s, and the enrolled feature `Fast rendering during loading` still showed on because CDAL resolved `FrameTimer::FixedStepOverrideEnabled` (1255) alone while the rest of its addresses stayed unpinned.
- **Root cause:** Enrolled status only checks CDAL IDs declared in `db/mods/<key>.json` (plus an optional `site_pack` warning when a mod uses `cdal::Pack` / `cdal_pack_open`). Neither `enroll --source`, `port-scan`, `mods.py`, `site_hub.py`, nor `studio/core` detected or marked an enrolled hybrid mod that keeps a separate build-keyed hardcoded RVA table outside both CDAL and CDAL site packs.
- **Fix or workaround:** Added the optional `pinned_addresses` boolean field to `db/mods/<key>.json`, `mods.py`, `cli.py` (`--pinned-addresses` / `--no-pinned-addresses`), `site.py`, `site_hub.py`, and `studio/core` (`enroll.rs`, `features.rs`, `studio/cli`, `studio/app`), marked `db/mods/crimson-fastload.json` with `"pinned_addresses": true`, and extended `port_scan.py` and `studio/core/src/scan.rs` to detect known game-build PE `TimeDateStamp` hex literals in active code files as `pin` hits (which `enroll --source` and `cdal-studio enroll` also use to set `pinned_addresses` automatically). `docs/reference/mods.md` now marks hybrid mods with `📌` and shows `?` instead of `100%` in *Kept after an update*; `docs/reference/mods.json` and `status.json` carry `pinned_addresses: true`; and the Hub shows an amber **CDAL IDs met (hybrid)** badge and caveat line instead of plain green **Requirements met** ([ENROLLMENT.md](../reference/ENROLLMENT.md#how-the-status-is-worked-out)).
- **Check that catches it now:** `test_pinned_addresses_round_trip_source_detection_and_coverage` in `python/tests/test_enroll_code.py`, `test_pe_timestamp_pin_table_detected_in_code_not_pack_json` in `python/tests/test_tools.py`, `test_pinned_addresses_hybrid_mod_shows_amber_badge_and_note` in `python/tests/test_site.py`, `test_pinned_addresses_code_and_scan_parity` in `python/tests/test_studio_parity.py`, and unit tests in `studio/core/src/enroll.rs` and `studio/core/src/scan.rs`.
- **Lessons:** A green status badge on an enrolled mod only proves its declared CDAL IDs resolved; a hybrid mod that keeps private build-pinned tables alongside CDAL can silently lose major features on patch day and must carry an explicit partial-coverage marker rather than reading `100%` working ([ENROLLMENT.md](../reference/ENROLLMENT.md#how-the-status-is-worked-out)).

### PF-167: MidHook on a call site and earlier chain hooks changed callee return addresses

- **Status:** fixed
- **Kind:** hook
- **Reported:** 2026-12-17, from a live `1.0.0.4084` session with CDAL `0.9.2`, BSX `0.7.2` (`BSX.Overlay`), and Crimson FastLoad.
- **Builds:** 1.0.0.4014, 1.0.0.4084 (any build where `BSX.Overlay` or another mod hooks `FrameGeneration::Configure_Call` or `SaveGame::LoadSlot`).
- **IDs:** 41, 42, 76, 6322
- **What broke:** In `1.0.0.4084`, Crimson FastLoad's `PauseFrameGenerationWhileLoading` suppressed `ffxConfigure` on frame 1 (when `_ReturnAddress()` matched `FrameGeneration::Configure_Call` (76) + 6), then saw `caller_rva=external` on frame 2 onward immediately after `BSX.Overlay` installed its mid hook on ID 76, suppressing 0 of 698 calls during Phase 3 loading. Separately, earlier function hooks in a chain on `SaveGame::LoadSlot` (41) (such as `BSX.CoSave` on its fallback path or `BSX_EVENT_SAVE_LOAD_AFTER`) alter `_ReturnAddress()` for lower-priority detours checking `SaveGame::LoadLatest_LoadSlotCall` (42) + 5.
- **Root cause:** Installing a `MidHook` directly on a `call` instruction (such as `BSX.Overlay` on ID 76 in `bsx/overlay/frame_generation.cpp`) relocates that `call` into CDAL's mid-hook trampoline outside `CrimsonDesert.exe`, so `_ReturnAddress()` inside any hook on the callee points into the trampoline rather than the game image. Similarly, when a higher-priority function hook runs earlier in a CDAL chain on a function such as `SaveGame::LoadSlot` (41) or `LoadingManager::QueueRequestOut` (6322) (note that `BSX`'s `BSX_EVENT_SAVE_LOAD` notify thunk tail-jumps and preserves `[rsp]`), downstream detours receive the earlier hook's return address unless a mid hook at function entry captures the game caller first.
- **Fix or workaround:** Updated `BSX.Overlay` (`bsx/overlay/frame_generation.cpp`, `bsx/overlay/ffx_contract.hpp`) to stop placing a `MidHook` on `FrameGeneration::Configure_Call` (76); it now binds the game's FFX context via a `MidHook` at `ffxConfigure` entry matching `*(uintptr_t*)c.rsp == ID 76 + 6` (`bind_configure_call`) and installs its `ffxConfigure` `FunctionHook` at priority `-1000`, leaving ID 76 untouched and preserving `_ReturnAddress() == ID 76 + 6` for default priority-0 detours in every install order. Also lowered `BSX.CoSave`'s fallback `SaveGame::LoadSlot` (41) hook priority to `-1000` in `bsx/src/cosave_native.cpp` (builds with verified `SaveLoad::RequestLoadSlot` already observe `RequestLoadSlot` instead of 41) and documented the chain/mid-hook return-address rule in [MOD_AUTHORS.md](../guides/MOD_AUTHORS.md#hooking).
- **Check that catches it now:** `bind_configure_call` tests in `bsx/overlay/frame_generation_tests.cpp` and `test_entry_mid_and_low_priority_observer_preserve_return_address` in `tests/cpp/test_hooks.cpp` (verifying both install orders leave the 6-byte `FF 15` indirect call untouched and preserve `_ReturnAddress()` for priority-0 callee detours).
- **Lessons:** Never place a `MidHook` on a shared `call` instruction used as a return-address witness when an entry `MidHook` on the callee can match `*(uintptr_t*)ctx.rsp`, and never assume `_ReturnAddress()` inside a callee detour stays inside `CrimsonDesert.exe` once another mod joins a CDAL chain ahead of it ([MOD_AUTHORS.md](../guides/MOD_AUTHORS.md#hooking)).

### PF-168: Vtable slots can agree on a shifted start

- **Status:** fixed
- **Kind:** value
- **Reported:** 2026-12-17, during an offline review prompted by a mod author's standalone resolver.
- **Builds:** 1.0.0.3999, 1.0.0.4014, 1.0.0.4084
- **IDs:** 62, 65, 82, 683, 1921
- **What broke:** In a controlled slot insertion, both slot signatures of 1921 on 1.0.0.4014 and the surviving slot signature of 683 on 1.0.0.4084 gave an address eight bytes late. The original images gave the stored addresses. On all three images the code-pointer run for 82 began at 62, 155 slots early.
- **Root cause:** A unique pointer locates a function's slot. Subtracting its old position assumes the preceding slots stayed in place. Adjacent tables can also share an uninterrupted run of code pointers.
- **Fix or workaround:** A vtable scan using a matching `find_ptr` needs an agreeing [direct reference](../reference/FORMAT.md#pointer-lookup-op-find_ptr). Cache version 3 discards earlier scan decisions. Stored values keep working. Older scanners can still accept shifted slots.
- **Check that catches it now:** `test_slot_agreement_does_not_establish_a_start`, `test_safety_checks` and the signature audit. Use [vtable-evidence](../maintainers/MAINTAINING.md#both-builds-loaded-once-cdal-diff-query) to inspect adjacent starts.
- **Lessons:** Verify class identity independently. Several slots can move together and one function can assign several tables. Moving the first slots of 65 and 683 one place later in memory shifted every matching slot route by eight bytes on all three builds. The constructor for 65 still identified the original start, so the disagreement blocked the scan. For 683, the scene loader and deleting destructor corroborate the stored address, but the base destructor writes a different table that shares the singleton setter and clearer. That write cannot confirm the derived table during a scan.

### PF-169: Studio Check and port-scan flagged .rc data bins, sysdir DXGI loads, and overlay hook wrappers

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-17, by the author of `N.O.V.A-Bestiary` checking a finished dual-build (`KC_CDAL`) port in CDAL Studio before enrolling it.
- **Builds:** Build-independent static source scan (`port-scan` and CDAL Studio Check).
- **IDs:** none
- **What broke:** Studio Check reported `Partly ported: 2 things left` on a finished `KC_CDAL` port, claiming the mod used `"a program Studio can't name"` and still had hooks outside CDAL. The flagged lines were custom `.bin` asset packs in `res/bestiary.rc` (`pictures.bin`, `allkeys.bin`, `zones.bin`, `itemicons.bin`), a `GetSystemDirectoryW` + `wcscat_s(sys, L"\\dxgi.dll")` + `LoadLibraryW(sys)` system-DLL load in `DlOverlay.cpp`, a cross-file MinHook wrapper (`dl_owned_hook::Arm` in `OwnedHookInstall.h`) called only for Win32/XInput/DXGI/Streamline overlay hooks, and a DXGI factory vtable `VirtualProtect` helper (`PatchVtableSlotUnlocked`), which in turn kept `MH_Initialize()` flagged as well.
- **Root cause:** `.rc` `RCDATA` scanning checked only `ASSET_EXTS` without inspecting existing non-executable resource files on disk; `LoadLibrary` variable tracking checked only `=` initializers and missed `GetSystemDirectory` buffers appended with a literal `SYSTEM_DLLS` filename; `SYSTEM_DLLS` omitted `sl.interposer`; and hook classification inspected only the immediate file/line without tracing wrapper helper parameters to their call sites or recognizing DirectX/DXGI COM vtable targets.
- **Fix or workaround:** Updated `python/cdal_tools/port_scan.py` and `studio/core/src/scan.rs` in parity: added `sl.interposer` to `SYSTEM_DLLS`; verified on-disk `.rc` `RCDATA` files within the scanned folder and skipped non-executable extensions whose header is neither PE (`MZ`) nor a compressed archive (missing files, PE/archive headers, `.asi`/`.dll`/`.exe` extensions, and paths outside the scan root still flag); recognized `GetSystemDirectory[AW]` / `GetSystemWow64Directory[AW]` buffers appended solely with literal `SYSTEM_DLLS` filenames (with no overwrites); extended `GetProcAddress` module tracing to `SYSTEM_DLLS` arrays; and added a cross-file wrapper pass that reclassifies `MH_CreateHook` and `VirtualProtect` helpers to non-game DLL-export or DirectX hooks only when every call site across the scanned source passes a provably non-game Win32/system DLL export or DirectX/DXGI COM vtable target (helpers with zero callers or any non-proven caller stay flagged).
- **Check that catches it now:** `studio::core::scan::tests::rc_non_pe_bin_sysdir_load_and_overlay_hook_wrappers`, `studio::core::check::tests::overlay_wrappers_rc_data_bins_and_sysdir_dxgi_pass_check`, `test_port_scan_rc_non_pe_bin_sysdir_load_and_overlay_wrappers` in `python/tests/test_tools.py`, and `test_overlay_wrappers_rc_non_pe_and_sysdir_parity` in `python/tests/test_studio_parity.py`.
- **Lessons:** Checking the first bytes of on-disk `.rc` assets and requiring every caller of a hook or vtable wrapper to resolve to a non-game system/DirectX target removes overlay false positives without weakening detection of real embedded binaries or unported game hooks.

### PF-170: Native BSX plugins lacked BSX check gating in enrolled mod status

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-17, offline audit of all nine enrolled mods on `1.0.0.4014`.
- **Builds:** Any new build before `bsx_checked` is recorded.
- **IDs:** none
- **What broke:** Custom Mounts Framework (`BSX/plugins/CustomMounts.dll`) depends on BSX `FRAME` and `SAVE` events, which `BSX.asi` keeps disabled on builds without `bsx_checked` (PF-128). Because `mods.status()` only checked `bsx_checked` when `mod.script` was present, native C/C++ BSX plugins without a `script` block would falsely show `Requirements met` on an unchecked build instead of `Awaiting BSX check`.
- **Root cause:** The enrollment schema had no flag distinguishing a native BSX plugin from a standalone `.asi` mod.
- **Fix or workaround:** Added the optional `"bsx_plugin": true` enrollment field (`python/cdal_tools/mods.py`, `python/cdal_tools/cli.py`, `studio/core/src/enroll.rs`, `studio/core/src/features.rs`, `studio/cli/src/main.rs`), auto-detected `bsx_plugin_query`/`bsx_plugin_load` during source scans, gated `bsx_unchecked` on `mod.script is not None or mod.bsx_plugin`, and set `"bsx_plugin": true` in `db/mods/custom-mounts-framework.json`.
- **Check that catches it now:** Unit tests in `python/tests/test_enrolled_pitfalls.py`, `python/tests/test_studio_parity.py`, and `studio/core/src/enroll.rs` verify `bsx_unchecked` and `Awaiting BSX check` for `bsx_plugin` enrollments on unchecked builds.
- **Lessons:** Native BSX plugins share the same `bsx_checked` event gate as BSX Lua scripts and must carry explicit BSX gating in the enrollment schema.

### PF-171: BSX Lua script enrollments omitted runtime IDs outside manifest uses

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-17, offline cross-check of enrolled BSX Lua scripts against `bsx/lua/*.cpp`.
- **Builds:** All builds running BSX Lua API 4 through 9.
- **IDs:** 221, 323, 404, 713, 714, 1044, 1066, 1198, 1601, 1887, 2898, 3356, 3357, 3362, 5844, 6029, 6073, 6136
- **What broke:** Three enrolled BSX Lua mods omitted CDAL IDs actually queried by their C++ runtimes: Crimson Frame missed 11 IDs across `camera_input_runtime.cpp` (404, 1066, 3356, 3357) and `hud_runtime.cpp` (221, 1198, 2898, 3362, 5844, 6029, 6136); Parley - NPC Dialogue Framework missed 5 `game.ui.state` IDs (323, 713, 714, 1601, 1887) plus `CommonTargetActorComponent::UpdateTargetKey` (1044) for `game.world.target`; Havok Physics - Ragdoll - Destruction and Blood Control missed `Unclassified::EffectDisplayParamsConstruct` (6073). All 18 IDs resolved on `1.0.0.4014`, so nothing failed yet, but a break in any of them on a future patch would have been invisible on the status board.
- **Root cause:** `bsx/lua/manifest.cpp` keeps newer capability lists (`hud`, `camera`, `photo`, `blood`, `physics`, `combat`) empty for soft load-time gating, so `enroll --source` only expanded the legacy `uses` lists and missed dynamic runtime IDs unless added manually.
- **Fix or workaround:** Added the missing IDs to `db/mods/crimson-frame.json`, `db/mods/parley.json`, and `db/mods/havok-physics-ragdoll-blood.json`, and added Lua API call scanning (`game.ui.state`, `game.world.target`, `game.input.set_capture`, `game.hud.*`) to both `python/cdal_tools/mods.py` and `studio/core/src/features.rs`.
- **Check that catches it now:** `python/tests/test_enrolled_pitfalls.py` verifies that enrolled in-repo BSX Lua scripts declare every CDAL ID referenced by the C++ runtime files their Lua APIs invoke, and checks `scan_lua_runtime_ids` during script enrollment.
- **Lessons:** Load-time manifest gates can stay permissive, but enrollment must still declare every runtime CDAL ID a script depends on so patch day tracks regressions.

### PF-172: Enrolled ASI mods hid hardcoded build checks and rigid witnesses behind passing CDAL IDs

- **Status:** open
- **Kind:** other mod
- **Reported:** 2026-12-17, offline binary and disassembly audit of published Nexus archives for enrolled mods on `1.0.0.4014`.
- **Builds:** 1.0.0.3999, 1.0.0.4014, 1.0.0.4084, and future game builds until each author removes build-pinned checks.
- **IDs:** 226, 227, 6322, 6323
- **What broke:** Even when every enrolled CDAL ID resolved on `1.0.0.4014`, five enrolled `.asi` mods carried non-CDAL build gates, hardcoded RVA tables, or rigid compiled witnesses: (1) Player Status Modifier (Updated) (`PSM_CDAL` `1.0.229.49`) hardcodes `cdal_build_name() == "1.0.0.3850"` in three enrolled features (Blackstar roof summon, Blackstar town dismount diagnostic, Blackstar village summon), turning all three off on `1.0.0.3999` and `1.0.0.4014`, and hardcodes exact `"1.0.0.3999"`/`"1.0.0.4014"` checks in Oxygen and Unmounted mount Health diagnostic that fail or regress on newer builds; (2) KC - Live Character Editor (Chromatic Edition) checks exact `cdal_build_name() == "1.0.0.4014"` in three of four binaries (camera zoom stride `0x90` vs `0x8C` in `KaehoticCreation.asi`, offset `0x2CC` vs `0x2BC` in `KaehoticCreation.Body.asi`, and a build branch in `KaehoticCreation.Equipment.asi`), causing silent fallback to pre-4014 values on newer builds; (3) Crimson FastLoad `1.2.7` works on `1.0.0.4014` via `6322`/`6323` and `226` (ignoring legacy `227`), while its unported PE-timestamp features are tracked separately under `"pinned_addresses": true` ([PF-166](#pf-166-enrolled-hybrid-mod-showed-working-after-patch-while-non-cdal-pinned-features-went-off)); (4) Super Axiom Force (Updated) (`SAF_CDAL` `2.07.01-r48`) validates roughly 144 rigid byte-sequence witnesses across three compiled build profiles (`3850`, `3999`, `4014`) that disable features on minor codegen drift; (5) KC - Start Menu Changer `v3` core features work on `1.0.0.4014`, while its opt-in `[Debug] Trace=1` diagnostic fails 4 of 7 RTTI lookups (`GameStartInfoManager` and three `TrocTr` classes) stripped in 2.07 (PF-120).
- **Root cause:** CDAL ID enrollment verifies only declared CDAL IDs; exact `cdal_build_name()` branches, PE-timestamp RVA tables, and compiled instruction-byte profiles bypass CDAL's version abstraction.
- **Fix or workaround:** Keep this entry open so `cdal patch-day` flags these five enrolled mods on every new build; notify external authors to replace exact build-name branches with CDAL offset IDs or instruction-level `cdal::hooks::read_original` checks, and enforce the same check during future ports ([PORTING.md](../agents/PORTING.md)).
- **Check that catches it now:** `cdal enrolled-pitfalls` and `cdal patch-day` (`python/cdal_tools/pitfalls.py`) automatically list this open entry in Wave 1 and Wave 2 reports on every game patch.
- **Lessons:** Never branch on `cdal_build_name() == "<build>"` or embed PE-timestamp RVA tables in a CDAL mod; inspect binaries for hidden build checks and witnesses before treating green ID coverage as proof a mod survives the next patch.

### PF-173: Enrolled site-pack mods showed Requirements met when their pack failed completely

- **Status:** open
- **Kind:** other mod
- **Reported:** 2026-12-17, offline audit of Parley - NPC Dialogue Framework `0.6.0` on `1.0.0.4014`.
- **Builds:** 1.0.0.3999, 1.0.0.4014, 1.0.0.4084.
- **IDs:** 336
- **What broke:** All 6 site-pack entries in Parley - NPC Dialogue Framework (`parley-1.0.0.3850.cdal` and `parley-signatures.cdal`) fail to resolve on `1.0.0.3999` and `1.0.0.4014`: two fail because `ClientAiActorComponent` RTTI was stripped (PF-120), four fail their byte patterns, and `Parley.asi`'s built-in fallback RVAs only run when `cdal_build_name() == "1.0.0.3850"`. Only `ClientRequest::Framework` (336) resolves, leaving the native `Parley.asi` layer completely inactive (understood as an incomplete port), yet the Hub displayed a green `Requirements met` badge with only a secondary footnote.
- **Root cause:** CDAL's status board evaluates only declared CDAL IDs, and `_mod_build_label()` rendered the same green `Requirements met` badge for mods carrying unchecked external site packs.
- **Fix or workaround:** Updated `python/cdal_tools/site_hub.py` so enrolled mods with `site_pack` render an amber `IDs met (pack unchecked)` badge instead of green `Requirements met` when CDAL IDs pass, and kept this pitfall open until Parley finishes porting its native layer to 2.07+ builds.
- **Check that catches it now:** `python/tests/test_enrolled_pitfalls.py` verifies the `IDs met (pack unchecked)` badge for site-pack mods, and `cdal patch-day` surfaces this open entry in patch-day reports via `python/cdal_tools/pitfalls.py`.
- **Lessons:** Never show an unqualified green `Requirements met` badge when a mod still depends on an unverified site pack; surface unchecked packs visibly and track incomplete ports as open pitfalls.

### PF-174: Published Nexus archive lagged repository fixes on an enrolled BSX Lua script

- **Status:** fixed
- **Kind:** process
- **Reported:** 2026-12-17, diff of the published Nexus Mods archive for Havok Physics - Ragdoll - Destruction and Blood Control (`1.1.0`) against `bsx/lua/examples/havok_physics_ragdoll_blood/`.
- **Builds:** All builds running BSX Lua API 9.
- **IDs:** none
- **What broke:** The published Nexus Mods archive for Havok Physics - Ragdoll - Destruction and Blood Control (`1.1.0`) still carried `script.json` version `1.0.0` and lacked the PF-144 and PF-146 repository fixes across `main.lua`, `profiles.lua`, all six `ui_*.lua` modules, and all 15 locale files, leaving players on the old `debris_restitution = 0.98` float-endpoint batch rejection and pre-fix Arena return and profile error paths.
- **Root cause:** Repository fixes and `db/mods/havok-physics-ragdoll-blood.json` were updated without bumping `script.json` and republishing the Nexus archive.
- **Fix or workaround:** Bumped `bsx/lua/examples/havok_physics_ragdoll_blood/script.json` and `db/mods/havok-physics-ragdoll-blood.json` to `1.2.0`, packaged all 29 script/locale/notice files, uploaded `1.2.0` (Nexus file `27869`, archiving `1.1.0`), and posted the `1.2.0` changelog on Nexus Mods.
- **Check that catches it now:** `python/tests/test_enrolled_pitfalls.py` verifies in-repo BSX Lua script enrollment coverage, and `cdal enrolled-pitfalls` surfaces active enrolled-mod pitfalls on every patch day.
- **Lessons:** Whenever an enrolled in-repo mod receives bug fixes, bump `script.json` version, update `db/mods/<key>.json`, and publish the matching Nexus archive together.

### PF-175: Patch day did not cross-check enrolled mods against open pitfalls

- **Status:** fixed
- **Kind:** process
- **Reported:** 2026-12-17, maintainer review after auditing enrolled mods on `1.0.0.4014`.
- **Builds:** All builds handled by `cdal patch-day`.
- **IDs:** none
- **What broke:** Patch day logged enrolled-mod ID transitions (`enrolled_transitions`) and printed a generic footer note to read `docs/pitfalls/README.md`, but never matched active pitfall entries against enrolled mods by name or shared IDs. Known mod-specific risks (hardcoded build checks, unchecked site packs, stale releases, or fragile witnesses) could go unreviewed during Wave 1 and Wave 2.
- **Root cause:** `patch_day.py` had no parser connecting `docs/pitfalls/README.md` entries to `db/mods/*.json`.
- **Fix or workaround:** Added `python/cdal_tools/pitfalls.py`, the `cdal enrolled-pitfalls` command, and automatic **Enrolled-mod pitfalls to review** sections in `dumps/report-<build>.md`, Wave 1 PR descriptions (`wave1_body`), and Wave 2 PR descriptions (`wave2_body`), plus updated `docs/maintainers/MAINTAINING.md`, `docs/agents/MAINTAINER_NOTES.md`, and `docs/agents/PORTING.md`.
- **Check that catches it now:** `python/tests/test_enrolled_pitfalls.py` and `python/tests/test_pitfalls.py` verify that active pitfalls naming an enrolled mod or sharing one of its CDAL IDs appear in `enrolled_pitfalls()`, `wave1_body()`, and `wave2_body()`.
- **Lessons:** Record every discovered issue on an enrolled or newly ported mod in `docs/pitfalls/README.md` and let patch day surface every active match automatically on every game update.

### PF-176: Patch Day v2 Wave 1 PR bodies omitted the Steam build ID while api.steamcmd.net lag caused out-of-order Discord patch posts

- **Status:** fixed
- **Kind:** process
- **Reported:** 2026-12-17, `#mod-status` on Discord after `1.0.0.4084` (game `2.07.02`, Steam build `27464221`) finished before `2.07.03` (Steam build `27471346` / `27471360`).
- **Builds:** 1.0.0.4084 and later builds handled by `cdal patch-day`.
- **IDs:** none
- **What broke:** When `api.steamcmd.net` lagged behind and never reported Steam build `27464221`, Crimson Bot missed `1.0.0.4084` as a patch post, emitted standalone `Update for game build 1.0.0.4084` summaries instead, left `#mod-status` action buttons above new posts until the next run, and then reported `Steam build 27311695 -> 27471346` with `Patch Notes Version 2.07.02` attached to `27471346` (which was `2.07.03`). In CDAL itself, `wave1_body()` in `python/cdal_tools/patch_day.py` also omitted ``Steam build `<id>` `` from Wave 1 pull request descriptions (unlike the v1 resolve report), so downstream PR matchers read `steam: null` and risked matching a newer Steam update to an earlier `build/<exe>` PR inside the 12-hour slack window.
- **Root cause:** `wave1_body()` did not take or print `self.steam_build`, while `crimson-discord` relied solely on `api.steamcmd.net` for public Steam builds, allowed unclaimed pre-update patch notes belonging to an older `mods.json` `game_version` to bind permanently, and ran `ensureControls` before `updateBoard`.
- **Fix or workaround:** Added optional `steam_build` to `wave1_body()` in `python/cdal_tools/patch_day.py` and passed `steam_build=self.steam_build` from `PatchDay.run()` so Wave 1 PR descriptions include ``Steam build `<id>`.``. Paired with fixes in `crimson-discord` to advance from CDAL main when `api.steamcmd.net` lags, exclude pre-update patch notes whose version belongs to an older build in `mods.json`, recheck tentative pre-update notes, guard `findPull` with `mods.json`, and run `ensureControls` after `updateBoard`.
- **Check that catches it now:** `test_the_build_body_is_compact_tiered_and_closes_the_issue` in `python/tests/test_patch_day.py` verifies ``Steam build `<id>`.`` appears in `wave1_body()`, and regression tests in `crimson-discord/worker/test/bot.test.js` replay the lagged Steam build, wrong patch notes, PR binding, self-healing, and button ordering cases.
- **Lessons:** Keep the Steam build ID in every automated build PR format that downstream tools parse, and treat third-party Steam mirrors as potentially stale relative to CDAL's own validated `main` data.

### PF-177: Wave 2 auto-merge stalled on generated-file conflicts and Markdown-link hygiene false positives

- **Status:** fixed
- **Kind:** tool
- **Reported:** 2026-12-17, when Wave 2 Phase 1 (`PR #748`) for `1.0.0.4090` failed to auto-merge twice (first on a `docs/reference/mods.md` conflict with `#743`, then on `test_markdown_links_point_to_files_that_exist` in `docs/reference/ids.md`), followed by `PR #749` tripping the same check on inline backtick code `` `[addr](val)` `` in `CHANGELOG.md`.
- **Builds:** 1.0.0.4090 (any Wave 2 PR or Markdown doc referencing assembly `[addr](val)` notation).
- **IDs:** 6330
- **What broke:** Two separate CI/merge snags paused automated delivery: (1) `sync_with_main()` in `tools/auto-repair-ai.py` ran `git merge --no-edit origin/main` and aborted on a conflict solely inside generated `docs/reference/mods.md`, leaving `#748` open and halting later Wave 2 phases; (2) ID `6330`'s AI-authored description note wrote `[0x11564152](0x5641D69B)` without a space, which passed Wave 2's local gate (`GATE_TESTS` omitted `tests/test_repo_hygiene.py`) and then failed GitHub CI on `docs/reference/ids.md: 0x5641D69B`. Additionally, `test_markdown_links_point_to_files_that_exist()` in `python/tests/test_repo_hygiene.py` stripped fenced code blocks but not inline backtick spans, causing literal backticked examples like `` `[addr](val)` `` in `CHANGELOG.md` to fail CI as broken links.
- **Root cause:** `sync_with_main()` treated generated-file conflicts the same as hand-edited source conflicts instead of taking `origin/main` and regenerating via `cdal gen`; `normalize_proposal()` did not sanitize assembly `[...](...)` text or em-dashes; `GATE_TESTS` omitted `tests/test_repo_hygiene.py`; and `test_repo_hygiene.py` forgot inline-code stripping that `test_no_draft_markers()` already performed.
- **Fix or workaround:** Updated `sync_with_main()` in `tools/auto-repair-ai.py` to auto-resolve conflicts strictly limited to generated paths (`docs/reference/*` excluding `FORMAT.md`/`ENROLLMENT.md`, `include/cdal/*`, `bsx/lua/ids.lua`, `bsx/overlay/locale_tables.inc`) before running `cdal gen` and `cdal validate --check-generated` (still aborting on any non-generated conflict), made `auto_merge_pr()` re-sync and retry once if `origin/main` advances during CI, added `_sanitize_note()` in `normalize_proposal()` and `tests/test_repo_hygiene.py` to `GATE_TESTS`, and updated `test_markdown_links_point_to_files_that_exist()` in `python/tests/test_repo_hygiene.py` to strip inline backtick code spans.
- **Check that catches it now:** `test_sync_with_main_auto_resolves_generated_file_conflicts` and `test_apply_proposal_supports_drop_signatures_and_protects_game_code` in `python/tests/test_auto_repair_ai.py`, `test_markdown_link_scanner_ignores_inline_code_spans` in `python/tests/test_repo_hygiene.py`, and Wave 2's local `GATE_TESTS` now running `tests/test_repo_hygiene.py`.
- **Lessons:** Never stall unattended auto-merge on files that `cdal gen` immediately overwrites, keep Wave 2's local gate aligned with CI's hygiene checks, and strip inline code spans consistently across Markdown linters.

### PF-178: The 4090 patch reports omitted the enrolled mod pitfall review

- **Status:** open
- **Kind:** process
- **Reported:** 2026-12-17, comparison of the two patch descriptions with the review generator.
- **Builds:** 1.0.0.4090, Steam build 27471360.
- **IDs:** none
- **What broke:** The Wave 1 and initial Wave 2 descriptions lacked the enrolled-mod pitfall section. Wave 1 also omitted the Steam build ID. The quarantine table itself did flag ID 6222 and the change to partial coverage for Custom Mounts Framework.
- **Root cause:** The Wave 1 commit was based on `0a9a6d06c`, before the reporting changes for PF-175 and PF-176. Merging onto a newer base did not regenerate the descriptions.
- **Fix or workaround:** Before merging, compare the proposed text with the review generated from the target branch. Refresh both descriptions if the report generator or register changed during the run. Keep the existing audit and quarantine results.
- **Check that catches it now:** Compare both descriptions against `cdal enrolled-pitfalls` and the Steam build recorded in the database. A replay at `bf96cb96e` found 11 active matches and emitted the review in both bodies. The generator tests alone cannot establish what was posted.
- **Lessons:** Record the generator revision and inspect the submitted text as well as the database changes.

### PF-179: A BSX program update replaced the experimental Lua host while retaining API 10 scripts

- **Status:** open
- **Kind:** tool
- **Reported:** 2026-12-17, overlay and startup logs after a program update followed by a data refresh.
- **Builds:** 1.0.0.4090 with CDAL 0.9.2 and BSX 0.7.2.
- **IDs:** none
- **What broke:** The program update installed the BSX 0.7.2 release loader and Lua host over a private build. All three of `action_inspector`, `arc_beacon` and `companion_inspector` request Lua API 10. The released host rejected them at manifest validation with `expected integer 1..9`. Traveling Party separately reported an unavailable world or roster provider.
- **Root cause:** The program package owns the loader and Lua DLL. Custom scripts remain installed. The BSX plugin API, the Lua manifest API and game database checks are separate. A data-only refresh cannot change the manifest parser.
- **Fix or workaround:** Check the loaded host against every manifest before diagnosing script logic. Verify the service provider separately. Lowering `lua_api` cannot add the missing functions. Use compatible script versions or a validated matching host. Keep a backup of private components before a program update.
- **Check that catches it now:** The loader and Lua DLL matched the published CDAL 0.9.2 BSX archive byte for byte. The updater backup contained the previous private pair. The installed 4090 database matched the verified data ZIP. Compare the startup summary and the three manifests with the exact release files. Check for unsupported loader settings and services as well as script errors. The host tests now distinguish a future API request from malformed JSON numbers and verify that the script stays off.
- **Lessons:** Check the host capability and plugin pairing before replacing experimental binaries, even if the displayed BSX version is unchanged.

### PF-180: Private companion controls and focus recovery need checks beyond BSX sign-off

- **Status:** investigating
- **Kind:** contract
- **Reported:** 2026-12-17, startup log and offline review of the private controls and recovery plugin.
- **Builds:** 1.0.0.4090 compared with 1.0.0.4014.
- **IDs:** 131, 134, 180, 181, 6222
- **What broke:** On 1.0.0.4090 the release loader warned that `CoSaveTrace` and `SplitActorWorldReady` were unknown. The recovery plugin passed its ID check and then rejected the transfer ABI or layout. The installed plugin only accepted 1.0.0.4014. The F10 plugin loading and CoSave becoming ready do not establish automatic focus recovery.
- **Root cause:** The previous private walk checked for 4014, the installed Traveling Party pack had exact tables only for 3999 and 4014, and the controls require ID 6222. Wave 1 quarantined that ID. Custom Mounts Framework reported its Summon placement feature off for the same missing ID. The standard BSX event checks do not cover the private actor layouts, transfer call or site pack.
- **Fix or workaround:** Verify ID 6222 in delivered data and replay the private pack and layout checks on the target build before enabling the walk. The optional recovery build now admits 4090 after an offline comparison of the transfer request, loader callbacks, actor scopes and title witness. The exact-match check and feature requirements remain in place. Test the matching loader, Lua host and recovery plugin together on a spare save and check the first public world-ready observation.
- **Check that catches it now:** Inspect the final feature status after `require`, the exact pack match and the loaded database. Wave 2 restored 6222. Check the delivery record and installed bytes separately. Replaying the 4014 pack on 4090 found 34 unchanged bodies and flagged five sites for independent review. The private 4090 reference passed all 39 offline site checks. The focus replay compared 458 instructions in the transfer routine after accounting for relocated targets. It also checked the save witness at ID 181 and the loader callbacks for the target row, reply and restart fields. Confirm the roster and a real release back to work separately.
- **Lessons:** Passing a shared ID check cannot establish a private call contract. Do not copy old build tables or relax a guard to make a test load.

### PF-181: AI chart row numbers changed while the event keys stayed the same

- **Status:** investigating
- **Kind:** contract
- **Reported:** 2026-12-17, offline replay of private companion observations against the game archives after patch day.
- **Builds:** 1.0.0.4090 compared with the chart used for 1.0.0.4014.
- **IDs:** none
- **What broke:** The program and node counts matched, yet the chart digest and several bindings changed. Both OnSummonMercenaryEnd bindings moved from program 2133 to 2131. The wait decision moved from 757 to 758. A trace matching the old parent rows could miss role and leader observations.
- **Root cause:** The serialized chart can reorder programs, predicates and value rows without changing the executable contracts or event keys. The formation conjunction moved from 597 to 608, its negated role from 235 to 234, and the outer alternative for group 317 from 377 to 376.
- **Fix or workaround:** Match the chart digest and resolve events by profile, package, state and event key before interpreting a program index. Check each predicate and its operands. Keep the two sets of trace labels separate. Unknown charts require a fresh review.
- **Check that catches it now:** Replay both summon-end bindings and the two exit routes. Compare wait, position, movement level and resident schedule records. The private 4090 replay found the same position action and walk and jog keys. Verify that only the appropriate parent rows increment the trace counters.
- **Lessons:** An executable check cannot validate separately shipped AI data. A missing counter alone cannot prove rejection, dismissal or an interrupted order.

### PF-182: An incremental MSVC build reused an old Lua host after include changes

- **Status:** workaround
- **Kind:** tool
- **Reported:** 2026-12-17, private companion package verification after a game update.
- **Builds:** 1.0.0.4090 test build, Visual Studio 2022 Release x64.
- **IDs:** none
- **What broke:** MSBuild reported success and the existing tests passed after changes to included companion files. The staged Lua DLL still lacked the new build name and trace labels. Its output timestamp predated those edits. The packaging check stopped before installation.
- **Root cause:** The incremental build reused earlier outputs. MSBuild warned with MSB8029 that intermediate or output paths under the temporary directory can interfere with incremental builds. The exact dependency tracking failure was not isolated.
- **Fix or workaround:** Rebuild affected libraries, modules and test executables from clean inputs. In disposable build directories, explicitly rebuild each affected target when project references are disabled.
- **Check that catches it now:** Before packaging, check that the compiled host and tests contain the new build-specific behavior, verify the expected imports, run the rebuilt tests and compare the packaged hashes with the checked outputs.
- **Lessons:** A passing test run can describe the previous build. Confirm which binaries ran before treating it as evidence for a new patch.
