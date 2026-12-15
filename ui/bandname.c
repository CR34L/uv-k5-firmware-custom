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

// Edges in 25 kHz units (fits uint16_t up to 1638 MHz), rounded outwards,
// lower edge inclusive, upper edge exclusive. Names are at most 4 characters
// (the space left of the big frequency digits).
#define BN(khz) ((uint16_t)((khz) / 25))

typedef struct {
    uint16_t lower;
    uint16_t upper;
    char     name[5];
} BandName_t;

static const BandName_t BandNames[] = {
    { BN(  18050), BN(  18175), "17m"  },
    { BN(  21000), BN(  21450), "15m"  },
    { BN(  24875), BN(  25000), "12m"  },
    { BN(  26550), BN(  27425), "11m"  },  // CB
    { BN(  28000), BN(  29700), "10m"  },
    { BN(  50000), BN(  52000), "6m"   },
    { BN(  70000), BN(  70500), "4m"   },
    { BN(  84000), BN(  87275), "BOS"  },  // German public safety, 4 m
    { BN(  87500), BN( 108000), "BC"   },  // FM broadcast
    { BN( 108000), BN( 118000), "NAV"  },  // VOR/ILS
    { BN( 118000), BN( 137000), "AIR"  },  // airband voice
    { BN( 137000), BN( 138000), "SAT"  },  // weather satellites
    { BN( 144000), BN( 146000), "2m"   },
    { BN( 149025), BN( 149125), "FRN"  },  // Freenet
    { BN( 156000), BN( 162025), "SEA"  },  // marine VHF
    { BN( 165200), BN( 174000), "BOS"  },  // German public safety, 2 m
    { BN( 225000), BN( 380000), "MIL"  },  // military airband
    { BN( 380000), BN( 400000), "TETR" },  // TETRA
    { BN( 430000), BN( 440000), "70cm" },
    { BN( 446000), BN( 446200), "PMR"  },  // PMR446
    { BN( 863000), BN( 870000), "SRD"  },  // short range devices
    { BN(1240000), BN(1300000), "23cm" },
};

const char *BANDNAME_Get(uint32_t frequency)
{
    const uint16_t f = frequency / 2500;  // 10 Hz -> 25 kHz units

    for (uint8_t i = 0; i < ARRAY_SIZE(BandNames); i++)
        if (f >= BandNames[i].lower && f < BandNames[i].upper)
            return BandNames[i].name;

    return NULL;
}

uint32_t BANDNAME_NextStart(uint32_t frequency)
{
    const uint16_t f = frequency / 2500;

    for (uint8_t i = 0; i < ARRAY_SIZE(BandNames); i++)
        if (BandNames[i].lower > f)
            return BandNames[i].lower * 2500u;

    return BandNames[0].lower * 2500u;
}

#endif
