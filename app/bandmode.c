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

#ifdef ENABLE_AUTO_MODE

#include "app/bandmode.h"
#include "app/chFrScanner.h"
#include "misc.h"
#include "settings.h"

bool gSetting_AutoMode = true;

// Band plan edges in 25 kHz units (fits uint16_t up to 1638 MHz),
// lower edge inclusive, upper edge exclusive. Anything else is FM.
#define BM(khz) ((uint16_t)((khz) / 25))

typedef struct {
    uint16_t lower;
    uint16_t upper;
    uint8_t  modulation;
} BandMode_t;

static const BandMode_t BandModes[] = {
    { BM( 28300), BM( 29000), MODULATION_USB },  // 10 m SSB
    { BM( 29000), BM( 29200), MODULATION_AM  },  // 10 m AM
    { BM( 50000), BM( 50500), MODULATION_USB },  // 6 m SSB/CW
    { BM(108000), BM(137000), MODULATION_AM  },  // airband
    { BM(144000), BM(144400), MODULATION_USB },  // 2 m SSB/CW
    { BM(432000), BM(432400), MODULATION_USB },  // 70 cm SSB/CW
};

#define SEG_NONE    0xFF  // outside the table (FM)
#define SEG_UNKNOWN 0xFE  // after a channel copy: keep the channel's mode and filter
#define SEG_POWERON 0xFD  // not seen yet since power-on: keep the stored mode, AM gets the narrow filter

static uint8_t sLastSegment[2]  = { SEG_POWERON, SEG_POWERON };
static uint8_t sScanBackup[2]   = { 0xFF, 0xFF };  // modulation before a frequency scan, 0xFF = none

static uint8_t VfoIndex(const VFO_Info_t *pInfo)
{
    return (pInfo == &gEeprom.VfoInfo[1]) ? 1 : 0;
}

void BANDMODE_Forget(const VFO_Info_t *pInfo)
{
    sLastSegment[VfoIndex(pInfo)] = SEG_UNKNOWN;
}

void BANDMODE_Apply(VFO_Info_t *pInfo)
{
    if (!IS_FREQ_CHANNEL(pInfo->CHANNEL_SAVE))
        return;

    const uint8_t  vfo = VfoIndex(pInfo);
    // the frequency actually received (FrequencyReverse swaps RX and TX), 10 Hz -> 25 kHz units
    const uint16_t f   = (pInfo->FrequencyReverse ? pInfo->freq_config_TX.Frequency
                                                  : pInfo->freq_config_RX.Frequency) / 2500;

    uint8_t          segment    = SEG_NONE;
    ModulationMode_t modulation = MODULATION_FM;

    for (uint8_t i = 0; i < ARRAY_SIZE(BandModes); i++) {
        if (f >= BandModes[i].lower && f < BandModes[i].upper) {
            segment    = i;
            modulation = BandModes[i].modulation;
            break;
        }
    }

    const uint8_t last = sLastSegment[vfo];

    if (gScanStateDir != SCAN_OFF) {
        // Scanning: RAM only, segment memory untouched; outside the starting
        // segment listen with the band plan mode, inside it with the user's mode.
        if (sScanBackup[vfo] == 0xFF)
            sScanBackup[vfo] = pInfo->Modulation;
        if (gSetting_AutoMode)
            pInfo->Modulation = (segment == last || last == SEG_UNKNOWN || last == SEG_POWERON) ? sScanBackup[vfo] : modulation;
        return;
    }

    if (sScanBackup[vfo] != 0xFF) {  // scan just stopped: back to the mode from before the scan
        pInfo->Modulation = sScanBackup[vfo];
        sScanBackup[vfo]  = 0xFF;
    }

    sLastSegment[vfo] = segment;  // tracked even when off, so switching it on changes nothing by itself

    if (!gSetting_AutoMode || last == segment || last == SEG_UNKNOWN)
        return;

    if (last == SEG_POWERON) {  // keep the stored mode; in AM use the narrow filter, as on a band change
        if (modulation != MODULATION_AM || pInfo->Modulation != MODULATION_AM ||
            pInfo->CHANNEL_BANDWIDTH == BANDWIDTH_NARROW)
            return;
        pInfo->CHANNEL_BANDWIDTH = BANDWIDTH_NARROW;
        SETTINGS_SaveChannel(pInfo->CHANNEL_SAVE, vfo, pInfo, 1);
        return;
    }

    // AM (airband) with the narrow filter; back to wide when leaving an AM segment,
    // a narrow filter chosen by hand for FM stays
    uint8_t bandwidth = pInfo->CHANNEL_BANDWIDTH;
    if (modulation == MODULATION_AM)
        bandwidth = BANDWIDTH_NARROW;
    else if (last != SEG_NONE && BandModes[last].modulation == MODULATION_AM)
        bandwidth = BANDWIDTH_WIDE;

    if (pInfo->Modulation == modulation && pInfo->CHANNEL_BANDWIDTH == bandwidth)
        return;

    pInfo->Modulation        = modulation;
    pInfo->CHANNEL_BANDWIDTH = bandwidth;

    // Persist right away, otherwise the next reload from EEPROM brings the old mode back.
    SETTINGS_SaveChannel(pInfo->CHANNEL_SAVE, vfo, pInfo, 1);
}

#endif
