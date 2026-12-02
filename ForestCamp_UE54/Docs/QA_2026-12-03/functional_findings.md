Fresh rerun results are in ../QA_2026-12-03.md. This file preserves the independent code reviewer's findings and its distinction between reviewed prior evidence and newly executed tests.

# Functional QA audit — 2026-12-03

Read-only review of the canonical `Plugins/ForestCampInteraction/Source/ForestCampInteraction` code and existing test artifacts. No gameplay, UI, asset, map, or engine-process changes were made for this audit. Paths below are relative to the project root unless stated otherwise. `C/` means the canonical plugin source directory above.

## Findings

### P2 — Split hand OSC messages can override an explicit tracking-loss message

- Code: `C/Private/ForestCampInteraction.cpp:479–488`, with gate handling at `181–188`.
- `/position`, `/grip`, and `/tracked` are explicitly documented as supported in `Unreal/ForestCamp_UE54/시작하기_마우스인터랙션.txt:83–90`.
- Every incoming route starts with `Tracked=true`. Therefore a `/position` or `/grip` message that omits tracking replaces the state established by `/tracked 0`. An open `/grip 0` is then treated as a **tracked** open hand and clears the action gate. This is a deterministic code-path finding; it has not been reproduced in a new engine run during this read-only audit.

Minimal reproduction, with hand OSC enabled and the cursor over an eligible target:

```text
/forest/hand/left          0.5 0.5 0.3 0 1  # initial valid/open sample
/forest/hand/left/tracked  0                # correctly marks lost and gates actions
/forest/hand/left/position 0.5 0.5 0.3      # currently marks tracked again
/forest/hand/left/grip     0                # currently clears the release gate
/forest/hand/left/grip     1                # can start an action, despite no tracked=1 recovery
```

Continue the split stream within the 0.65-second timeout to sustain a hold. Packet ordering matters when the sender keeps transmitting stale position/grip while tracking is lost. A tracker that stops sending all packets on loss remains protected by the timeout.

Current handoff-safe format: send `x, y, depth, closed, tracked` together in **every** `/forest/hand/left` and `/forest/hand/right` packet, as already specified in `Lake_낚시_승훈인계.txt:124–128` and recommended in `시작하기_마우스인터랙션.txt:88`. A complete packet with `tracked=0` does not take the problematic path. The existing real-UDP hand test uses this five-value format (`C/Private/ForestCampSelfTest.cpp:87–92`).

Impact before hardware handoff: keep the five-value hand contract; do not rely on split tracking semantics until a dedicated regression and correction are scheduled. Arduino gyro uses the separate four-value `/forest/rod/rotation pitch roll yaw tracked` route and is not affected by this split-hand issue. Current feature freeze is respected; no fix was applied.

### P2, conditional on Shipping packaging — Rest tackle identification depends on actor labels

- Code: `C/Private/ForestCampLakeFishing.cpp:55–64` compares `GetActorNameOrLabel()` to `SM_FishingLine_Hanging_Rest` and `IA_Fishing_TerminalRig` to hide the authored rest line/terminal rig and copy the line material.
- Imported object identity differs from its label: `source/runtime_actor_scan.json` records `IA_Fishing_TerminalRig` as `L_Lake:PersistentLevel.Actor_127`.
- Local UE 5.4 source confirms labels are available in Editor/Development; ordinary Shipping builds fall back to object names (`Engine/Source/Runtime/Engine/Classes/GameFramework/Actor.h:68,1084` and `Private/Actor.cpp:846–859`). Development cooking serializes labels, so this is **not a failure of the currently tested Editor/Development workflow**.
- In a Shipping configuration without actor labels, the old hanging tackle would remain visible during fishing and the runtime line would miss its intended material assignment. Before Shipping delivery, use serialized actor references or runtime tags and verify a cooked build. No packaging run or code change was performed here.

### P3 — Older start guide understates the now-completed Lake scope

`Unreal/ForestCamp_UE54/시작하기_마우스인터랙션.txt:111–112` still lists rod gyro/fish as future work. The newer `Lake_낚시_승훈인계.txt` and `Lake_구현결과.txt` accurately describe the implemented prototype. Treat the Lake handoff as authoritative; reconcile the older paragraph when documentation is next updated. No UI change is needed.

## Verified existing evidence

The following are pre-existing successful reports reviewed during this audit, not newly executed tests. The main agent is responsible for fresh reruns.

| Report in `Unreal/ForestCamp_UE54/Saved/ForestCamp/` | Checks | Result |
|---|---:|---|
| `interaction_selftest.json` | 82 | Pass, zero failures |
| `night_clock_selftest.json` | 16 | Pass, zero failures |
| `return_selftest.json` | 90 | Pass, zero failures; final `L_BaseCamp`, fuel 3, Violet |
| `lake_fishing_selftest.json` | 87 | Pass, zero failures; final `L_Lake`, stored 3, released 1 |

The immutable `source/base_lake_selection_completion.json` records exit-code-zero runs for Base82, natural-return80, rendered-return90 at 1280×960, and rendered-Lake87. The corresponding Base, return, and Lake logs contain no `Error:`, fatal, assertion, or ensure-condition lines. Existing engine/asset-version/config warnings remain. A Base fast test also logged one character-movement simulation-step warning; it is not evidence of a reproduced falling-through-floor regression.

Reviewed coverage:

- Base: six assigned original pickup meshes; standing interaction rejection; chair selection and fresh-open gate; fixed seated camera/framing and item reach; three real wood drops; all three powder colors; simultaneous hands; loss cancellation; real local UDP hand input; reset; Base→Lake→Base→Hill→Base with fire persistence.
- Latest sign fixes: full projected arrow bounds plus previous center tolerance; fresh sign grip takes precedence over a pickup near the lagging 3D hand; two actual Base→Lake trips from the natural seated view/default depth; entry return from Lake; same-hand hold ownership; tracking interruption/reconnect gates; return selection pauses Wait/Bite boundaries; debug target outlines remain off.
- Lake: fresh lift after bite; timeout/invalid input cannot auto-catch after reconnection; stable posture branches; invalid overlapping posture ranges blocked; fresh hand pickup and same-hand fish ownership; loss recovery; three storage gesture configurations; cooler opening/closing; release/store counting; STOP cleanup; independent local UDP gyro input; Base fire preserved.
- Fish school: one instance component with twelve fish; no collision/overlap/shadow; five simulated seconds of actual Tick motion with full mesh bounds contained; pause/resume and seed reproducibility.
- Night: 22:00→02:00 mapping over 28,800 seconds, midnight crossing, end clamp, invalid-duration fallback, and persistence through three levels. This is **not an eight-hour endurance run**.

## Limits and remaining checks

- No new P1 gameplay regression was found in the latest selection/return changes. `CanTravelTo` keeps Base/Hill seated-only and grants Lake only the intended EntryView/Wait/Bite return states. `SaveFireState` writes only in Base. Hand identity and fresh-open gates remain intact for complete input samples.
- Actual webcam/TouchDesigner and Arduino hardware, packet loss/reordering under a real LAN, simultaneous real hand+gyro sources, port-in-use failure, and a complete eight-hour soak are not certified by the loopback tests.
- Shipping cooking/launch and gameplay in that configuration have not been validated.
- Stored/released fish counts and Home-key gyro zero are director-local (`C/Public/ForestCampInteraction.h:159,169–170`). They survive STOP within the same Lake world but reset on leaving and reloading Lake; only input mode and Base fire are stored in `UFCSessionState` (`:58–71`). This is a current scope behavior, not a confirmed requirement regression. If one calibration/count must span the entire exhibition, add an explicit session-persistence requirement and round-trip test before hardware handoff.
- Outside-fire normal release and maximum-fuel saturation are not explicit named assertions in the original82 report, although their guard/clamp code is present. Current coverage should not be described as exhaustive boundary testing.
- Current OSC-friendly operator values and hand markers are intentionally retained. `bShowInteractionDebug=false` suppresses interaction bounds/drop-ring overlays, not the input panel. No recommendation to remove that UI.
- Functional code already uses one instanced fish component, batched transform updates, no fish collision/shadows, a no-tick cooler, and a 10 Hz night director. No performance gain is claimed from this read-only audit. Existing level-change logs warn that short map names trigger package lookup; this is a future profiling candidate, not a reason to alter the working travel feature during the freeze.
