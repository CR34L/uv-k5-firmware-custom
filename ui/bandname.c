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

#ifdef ENABLE_BAND_NAMES

#include <stddef.h>
#include "misc.h"
#include "ui/bandname.h"
#ifdef ENABLE_BAND_SCAN
    #include "app/chFrScanner.h"
    #include "frequencies.h"
    #include "settings.h"
#endif

// Band edges in 10 Hz units (like VFO frequencies): lower edge = first
// channel, upper edge exclusive. step = channel spacing in 10 Hz units
// (833 = 8.33 kHz airband grid), used by ENABLE_BAND_SCAN. Names are at most
// 4 characters (the space left of the big frequency digits).
#define KHZ(khz) ((uint32_t)(khz) * 100u)

typedef struct {
    uint32_t lower;
    uint32_t upper;
    uint16_t step;
    char     name[5];
} BandName_t;

static const BandName_t BandNames[] = {
    { KHZ(  18070), KHZ(  18170),   500, "17m"  },
    { KHZ(  21000), KHZ(  21450),   500, "15m"  },
    { KHZ(  24890), KHZ(  24990),   500, "12m"  },
    { KHZ(  26565), KHZ(  27415),  1000, "11m"  },  // CB, 80 channels
    { KHZ(  28000), KHZ(  29700),  1000, "10m"  },
    { KHZ(  50000), KHZ(  52000),  1000, "6m"   },
    { KHZ(  70000), KHZ(  70500),  1250, "4m"   },
    { KHZ(  84015), KHZ(  87275),   500, "BOS"  },  // German public safety, 4 m (5 kHz grid)
    { KHZ(  87500), KHZ( 108000), 10000, "BC"   },  // FM broadcast
    { KHZ( 108000), KHZ( 118000),  5000, "NAV"  },  // VOR/ILS
    { KHZ( 118000), KHZ( 137000),   833, "AIR"  },  // airband voice, 8.33 kHz
    { KHZ( 137000), KHZ( 138000),   500, "SAT"  },  // weather satellites
    { KHZ( 144000), KHZ( 146000),  1250, "2m"   },
    { KHZ( 149025), KHZ( 149100),  1250, "FRN"  },  // Freenet, 6 channels
    { KHZ( 156000), KHZ( 162050),  2500, "SEA"  },  // marine VHF
    { KHZ( 165210), KHZ( 174000),  2000, "BOS"  },  // German public safety, 2 m
    { KHZ( 225000), KHZ( 350000),  2500, "MIL"  },  // military airband, split at the
    { KHZ( 350000), KHZ( 380000),  2500, "MIL"  },  // firmware band edge (VFO slot)
    { KHZ( 380000), KHZ( 400000),  2500, "TETR" },  // TETRA
    { KHZ( 430000), KHZ( 440000),  1250, "70cm" },
    { 44600625u,    KHZ( 446200),  1250, "PMR"  },  // PMR446, 16 channels
    { KHZ( 863000), KHZ( 870000),  2500, "SRD"  },  // short range devices
    { KHZ(1240000), KHZ(1300000),  2500, "23cm" },
};

static const BandName_t *FindBand(uint32_t frequency)
{
    for (uint8_t i = 0; i < ARRAY_SIZE(BandNames); i++)
        if (frequency >= BandNames[i].lower && frequency < BandNames[i].upper)
            return &BandNames[i];

    return NULL;
}

#ifdef ENABLE_SPECTRUM_BAND_HOP
bool BANDNAME_Limits(uint32_t frequency, uint32_t *lower, uint32_t *upper)
{
    const BandName_t *band = FindBand(frequency);
    if (!band)
        return false;
    *lower = band->lower;
    *upper = band->upper;
    return true;
}
#endif

const char *BANDNAME_Get(uint32_t frequency)
{
    const BandName_t *band = FindBand(frequency);
    return band ? band->name : NULL;
}

#ifdef ENABLE_BAND_KEY
uint32_t BANDNAME_NextStart(uint32_t frequency)
{
    for (uint8_t i = 0; i < ARRAY_SIZE(BandNames); i++)
        if (BandNames[i].lower > frequency)
            return BandNames[i].lower;

    return BandNames[0].lower;
}
#endif

#ifdef ENABLE_BAND_SCAN
// Offset of channel n from the band's lower edge. The 8.33 kHz grid repeats
// every 3 channels (25 kHz), so it is computed per 25 kHz block to avoid drift.
static uint32_t ChannelOffset(uint16_t step, uint32_t n)
{
    if (step == 833)
        return n / 3 * 2500 + n % 3 * 833;
    return n * step;
}

static uint32_t ChannelIndex(uint16_t step, uint32_t offset)
{
    if (step == 833) {
        const uint32_t sub = (offset % 2500) / 833;  // 2499 would give 3
        return offset / 2500 * 3 + (sub > 2 ? 2 : sub);
    }
    return offset / step;
}

bool BANDNAME_ScanNext(uint32_t *frequency, int8_t direction)
{
    const BandName_t *band = FindBand(*frequency);
    if (!band)
        return false;

    const uint32_t offset = *frequency - band->lower;
    const uint32_t last   = ChannelIndex(band->step, band->upper - 1 - band->lower);
    int32_t n = ChannelIndex(band->step, offset);   // channel at or below the frequency

    if (direction > 0 || ChannelOffset(band->step, n) == offset)
        n += direction;                              // off-grid going down: take the floor channel

    if (n > (int32_t)last)
        n = 0;                                       // top reached: start again at the bottom
    else if (n < 0)
        n = last;                                    // bottom reached (scanning down): from the top

    *frequency = band->lower + ChannelOffset(band->step, n);
    return true;
}

static bool SetStep(VFO_Info_t *pInfo, uint16_t step)
{
    for (uint8_t i = 0; i < STEP_N_ELEM; i++) {
        if (gStepFrequencyTable[i] == step) {
            pInfo->STEP_SETTING  = i;
            pInfo->StepFrequency = step;
            return true;
        }
    }
    return false;
}

#define BAND_POWERON 0xFD  // after power on: set the band's step
#define BAND_KEEP    0xFE  // after a channel copy: keep the channel's step once
#define BAND_NONE    0xFF  // in no named band

static uint8_t sLastBand[2] = {BAND_POWERON, BAND_POWERON};

void BANDNAME_ApplyStep(VFO_Info_t *pInfo)
{
    if (!IS_FREQ_CHANNEL(pInfo->CHANNEL_SAVE) || gScanStateDir != SCAN_OFF)
        return;

    const uint8_t vfo = (pInfo == &gEeprom.VfoInfo[1]) ? 1 : 0;
    const BandName_t *band = FindBand(pInfo->FrequencyReverse ? pInfo->freq_config_TX.Frequency
                                                              : pInfo->freq_config_RX.Frequency);
    const uint8_t index = band ? (uint8_t)(band - BandNames) : BAND_NONE;
    const uint8_t last  = sLastBand[vfo];

    sLastBand[vfo] = index;

    // on power on and on a band change; a step chosen by hand stays until then
    if (!band || last == index || last == BAND_KEEP || pInfo->StepFrequency == band->step)
        return;

    if (SetStep(pInfo, band->step))  // persist, otherwise the next reload brings the old step back
        SETTINGS_SaveChannel(pInfo->CHANNEL_SAVE, vfo, pInfo, 1);
}

void BANDNAME_SetStepFor(VFO_Info_t *pInfo, uint32_t frequency)
{
    const BandName_t *band = FindBand(frequency);

    if (band && band != FindBand(pInfo->freq_config_RX.Frequency))
        SetStep(pInfo, band->step);
}

void BANDNAME_ForgetStep(const VFO_Info_t *pInfo)
{
    sLastBand[(pInfo == &gEeprom.VfoInfo[1]) ? 1 : 0] = BAND_KEEP;
}
#endif

#endif
