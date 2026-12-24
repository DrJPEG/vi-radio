/* VI-Radio version scheme (lean-core rewrite):
 *   VI_RADIO_VERSION: minor bumped at each completed phase gate
 *     P0/P1 -> 0.3.0, P2 -> 0.4.0, P3 -> 0.5.0, P4 -> 0.6.0, P5 -> 0.7.0, then 1.0.0
 *   Suffix -dev for in-progress builds; -beta reserved for the pre-release just before 1.0.
 *   Unproven/P5 work uses the next minor (0.7.0) while 0.6.0 remains the verified P4 baseline.
 *   Last shipped release was v0.2.0-beta.
 *   Current values (v1.0 work in progress): VI_RADIO_VERSION "0.8.0-dev", VI_RADIO_STEP "v1.0 work (0.8.0-dev)"
 *   0.7.0-dev is the last verified baseline (its source is tagged v0.7.0-dev-verified).
 */
#pragma once
#define VI_RADIO_VERSION "0.8.0-dev"
#define VI_RADIO_STEP    "v1.0 work (0.8.0-dev)"
