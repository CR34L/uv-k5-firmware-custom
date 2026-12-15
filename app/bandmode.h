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

#ifndef APP_BANDMODE_H
#define APP_BANDMODE_H

#ifdef ENABLE_AUTO_MODE

#ifndef ENABLE_FEAT_F4HWN
    #error "ENABLE_AUTO_MODE stores its setting in the F4HWN settings path and needs ENABLE_FEAT_F4HWN"
#endif

#include <stdbool.h>
#include "radio.h"

// Auto mode: in VFO mode, set the modulation from a small band plan whenever
// the frequency moves into another band plan segment. Inside a segment the
// user's manual choice is kept. Stored in EEPROM 0x0F41 (unused by F4HWN and
// CHIRP): 0xFF = on (default), 0xFE = off.
extern bool gSetting_AutoMode;

void BANDMODE_Apply(VFO_Info_t *pInfo);
void BANDMODE_Forget(const VFO_Info_t *pInfo);  // next Apply only records the segment

#endif

#endif
