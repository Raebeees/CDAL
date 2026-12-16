// Native completion-event adapter; called by the ASI's existing event installer and FRAME hook.
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <cstdint>
#include <string>

namespace bsx {
class Loader;
std::string enable_completion(std::uint32_t event, Loader& loader);
void completion_frame(std::uint64_t frame);
// CompletionTrace=1 in bsx.ini: log bounded change-driven completion diagnostics.
void set_completion_trace(bool on);
// Read once from [BSX] WorldReady before any plugin/early event is installed.
void set_world_ready(bool on);
// Opt-in test gate ([BSX] SplitActorWorldReady=1): allow non-save WORLD_READY
// when primary local actor and focused controlled actor are proven to share the
// same live ClientUserActor owner. Defaults off to preserve prior behavior.
void set_split_actor_world_ready(bool on);
} // namespace bsx
