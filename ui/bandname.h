/* Copyright 2026 CR34L
 * https://github.com/CR34L
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef UI_BANDNAME_H
#define UI_BANDNAME_H

#ifdef ENABLE_BAND_NAMES

#include <stdbool.h>
#include <stdint.h>

// Short band name ("2m", "70cm", "AIR", ...) for a frequency in 10 Hz units,
// or NULL if the frequency is in no known band (caller shows "F<n>").
const char *BANDNAME_Get(uint32_t frequency);

// Lower edge (10 Hz units) of the next band in the table above the frequency,
// wrapping to the first band (F+1 in VFO mode with ENABLE_BAND_KEY).
uint32_t BANDNAME_NextStart(uint32_t frequency);

// Next channel of a frequency scan inside the named band of *frequency, at the
// band's channel spacing; past the band edge it wraps to the other edge.
// Returns false (nothing changed) outside the named bands.
bool BANDNAME_ScanNext(uint32_t *frequency, int8_t direction);

#ifdef ENABLE_SPECTRUM_BAND_HOP
// Edges (10 Hz units) of the named band of frequency; false outside the named bands.
bool BANDNAME_Limits(uint32_t frequency, uint32_t *lower, uint32_t *upper);
#endif

#ifdef ENABLE_BAND_SCAN
#include "radio.h"
// On a change into another named band, set the VFO step to the band's channel
// spacing (called from RADIO_ApplyOffset); Forget keeps the current step once.
void BANDNAME_ApplyStep(VFO_Info_t *pInfo);
void BANDNAME_ForgetStep(const VFO_Info_t *pInfo);
// Before moving the VFO to frequency (F+1, frequency entry): if that is in
// another named band, take its step now, so the frequency isn't rounded to
// the old step (which could put it outside the band).
void BANDNAME_SetStepFor(VFO_Info_t *pInfo, uint32_t frequency);
#endif

#endif

#endif
