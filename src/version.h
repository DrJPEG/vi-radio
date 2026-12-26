/* VI-Radio version scheme (lean-core rewrite):
 *   VI_RADIO_VERSION: minor bumped at each completed phase gate
 *     P0/P1 -> 0.3.0, P2 -> 0.4.0, P3 -> 0.5.0, P4 -> 0.6.0, P5 -> 0.7.0, then 1.0.0
 *   Suffix -dev for in-progress builds; -beta reserved for the pre-release just before 1.0.
 *   Unproven/P5 work uses the next minor (0.7.0) while 0.6.0 remains the verified P4 baseline.
 *   Last shipped release was v0.2.0-beta.
 *   Shipped history stays as-is: 0.x and 1.0.0 remain the released versions.
 *   The dual-version line (game 01.002.001 + 01.003.001, PLAN.md §20) is v1.1.0:
 *     one feature codebase with per-version hook/site bindings; the same ELF
 *     detects the game version at startup and runs the matching core.
 *   Current values (v1.1.0-dev): VI_RADIO_VERSION "1.1.0-dev",
 *   VI_RADIO_STEP "I.2b dual-version skeleton".
 */
#pragma once
#define VI_RADIO_VERSION "1.1.0-dev"
#define VI_RADIO_STEP    "I.2b dual-version skeleton"
