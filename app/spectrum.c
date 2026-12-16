/* Copyright 2023 fagci
 * https://github.com/fagci
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 *     Unless required by applicable law or agreed to in writing, software
 *     distributed under the License is distributed on an "AS IS" BASIS,
 *     WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *     See the License for the specific language governing permissions and
 *     limitations under the License.
 */
#include "app/spectrum.h"
#include "am_fix.h"
#include "audio.h"
#include "misc.h"

#ifdef ENABLE_SCAN_RANGES
#include "chFrScanner.h"
#endif

#include "driver/backlight.h"
#ifdef ENABLE_SPECTRUM_BAND_HOP
    #include "ui/bandname.h"
#endif
#include "frequencies.h"
#include "ui/helper.h"
#include "ui/main.h"

#ifdef ENABLE_FEAT_F4HWN_SCREENSHOT
#include "screenshot.h"
#endif

#ifdef ENABLE_FEAT_F4HWN_SPECTRUM
#include "driver/eeprom.h"
#endif

struct FrequencyBandInfo
{
    uint32_t lower;
    uint32_t upper;
    uint32_t middle;
};

#define F_MIN frequencyBandTable[0].lower
#define F_MAX frequencyBandTable[BAND_N_ELEM - 1].upper

const uint16_t RSSI_MAX_VALUE = 65535;

static uint32_t initialFreq;
static char String[32];

bool isInitialized = false;
bool isListening = true;
bool monitorMode = false;
bool redrawStatus = true;
bool redrawScreen = false;
bool newScanStart = true;
bool preventKeypress = true;
#ifdef ENABLE_SPECTRUM_CLEAN_UI
static char    infoText[16];  // a setting just changed, shown for a moment in the frequency line
static uint8_t infoT;         // 500 ms ticks left
#endif
#ifdef ENABLE_SPECTRUM_TAKE_PEAK
static uint32_t foundFreq;  // last frequency a signal was heard on, taken into the VFO on exit
#endif
#ifdef ENABLE_SPECTRUM_ACTIVITY
    #if !defined(ENABLE_SPECTRUM_TAKE_PEAK) || !defined(ENABLE_SCAN_RANGES)
        #error "ENABLE_SPECTRUM_ACTIVITY needs ENABLE_SPECTRUM_TAKE_PEAK and ENABLE_SCAN_RANGES"
    #endif
// Activity list: frequencies a signal was found on, most recent first. Kept in RAM
// until power off; the time runs while the spectrum is open (500 ms ticks).
#define ACT_N 16
typedef struct {
    uint32_t f;
    uint32_t t;      // actTime of the last hit
    uint8_t  count;
} Activity_t;
static Activity_t act[ACT_N];
static uint8_t    actN;
static uint32_t   actTime;
static bool       actOpen;
static uint8_t    actSel;
#endif
#ifdef ENABLE_SPECTRUM_AUTO_LEVEL
static bool autoTriggerPending;  // set the trigger level from the noise after the next sweep
#endif
bool audioState = true;
bool lockAGC = false;

State currentState = SPECTRUM, previousState = SPECTRUM;

PeakInfo peak;
ScanInfo scanInfo;
KeyboardState kbd = {KEY_INVALID, KEY_INVALID, 0};

#ifdef ENABLE_SCAN_RANGES
static uint16_t blacklistFreqs[15];
static uint8_t blacklistFreqsIdx;
#endif

const char *bwOptions[] = {"25", "12.5", "6.25"};
#ifdef ENABLE_LSB
const uint8_t modulationTypeTuneSteps[MODULATION_UKNOWN] = {
    [MODULATION_FM] = 100, [MODULATION_AM] = 50, [MODULATION_USB] = 10, [MODULATION_LSB] = 10};
#else
const uint8_t modulationTypeTuneSteps[] = {100, 50, 10};
#endif
const uint8_t modTypeReg47Values[] = {1, 7, 5};

SpectrumSettings settings = {.stepsCount = STEPS_64,
                             .scanStepIndex = S_STEP_25_0kHz,
                             .frequencyChangeStep = 80000,
                             .scanDelay = 3200,
                             .rssiTriggerLevel = 150,
                             .backlightState = true,
                             .bw = BK4819_FILTER_BW_WIDE,
                             .listenBw = BK4819_FILTER_BW_WIDE,
                             .modulationType = false,
                             .dbMin = -130,
                             .dbMax = -50};

uint32_t fMeasure = 0;
uint32_t currentFreq, tempFreq;
uint16_t rssiHistory[128];
int vfo;
uint8_t freqInputIndex = 0;
uint8_t freqInputDotIndex = 0;
KEY_Code_t freqInputArr[10];
char freqInputString[11];

uint8_t menuState = 0;
uint16_t listenT = 0;

RegisterSpec registerSpecs[] = {
    {},
    {"LNAs", BK4819_REG_13, 8, 0b11, 1},
    {"LNA", BK4819_REG_13, 5, 0b111, 1},
    {"VGA", BK4819_REG_13, 0, 0b111, 1},
    {"BPF", BK4819_REG_3D, 0, 0xFFFF, 0x2aaa},
    // {"MIX", 0x13, 3, 0b11, 1}, // TODO: hidden
};

#ifdef ENABLE_FEAT_F4HWN_SPECTRUM
const int8_t LNAsOptions[] = {-19, -16, -11, 0};
const int8_t LNAOptions[] = {-24, -19, -14, -9, -6, -4, -2, 0};
const int8_t VGAOptions[] = {-33, -27, -21, -15, -9, -6, -3, 0};
const char *BPFOptions[] = {"8.46", "7.25", "6.35", "5.64", "5.08", "4.62", "4.23"};
#endif

uint16_t statuslineUpdateTimer = 0;

#ifdef ENABLE_FEAT_F4HWN_SPECTRUM
static void LoadSettings()
{
    uint8_t Data[8] = {0};
    // 1FF0..0x1FF7
    EEPROM_ReadBuffer(0x1FF0, Data, 8);

    settings.scanStepIndex = ((Data[3] & 0xF0) >> 4);

    if (settings.scanStepIndex > 14)
    {
        settings.scanStepIndex = S_STEP_25_0kHz;
    }

    settings.stepsCount = ((Data[3] & 0x0F) & 0b1100) >> 2;

    if (settings.stepsCount > 3)
    {
        settings.stepsCount = STEPS_64;
    }

    settings.listenBw = ((Data[3] & 0x0F) & 0b0011);

    if (settings.listenBw > 2)
    {
        settings.listenBw = BK4819_FILTER_BW_WIDE;
    }
}

static void SaveSettings()
{
    uint8_t Data[8] = {0};
    // 1FF0..0x1FF7
    EEPROM_ReadBuffer(0x1FF0, Data, 8);

    Data[3] = (settings.scanStepIndex << 4) | (settings.stepsCount << 2) | settings.listenBw;

    EEPROM_WriteBuffer(0x1FF0, Data);
}
#endif

static uint8_t DBm2S(int dbm)
{
    uint8_t i = 0;
    dbm *= -1;
    for (i = 0; i < ARRAY_SIZE(U8RssiMap); i++)
    {
        if (dbm >= U8RssiMap[i])
        {
            return i;
        }
    }
    return i;
}

static int Rssi2DBm(uint16_t rssi)
{
    return (rssi / 2) - 160 + dBmCorrTable[gRxVfo->Band];
}

static uint16_t GetRegMenuValue(uint8_t st)
{
    RegisterSpec s = registerSpecs[st];
    return (BK4819_ReadRegister(s.num) >> s.offset) & s.mask;
}

void LockAGC()
{
    RADIO_SetupAGC(settings.modulationType == MODULATION_AM, lockAGC);
    lockAGC = true;
}

static void SetRegMenuValue(uint8_t st, bool add)
{
    uint16_t v = GetRegMenuValue(st);
    RegisterSpec s = registerSpecs[st];

    if (s.num == BK4819_REG_13)
        LockAGC();

    uint16_t reg = BK4819_ReadRegister(s.num);
    if (add && v <= s.mask - s.inc)
    {
        v += s.inc;
    }
    else if (!add && v >= 0 + s.inc)
    {
        v -= s.inc;
    }
    // TODO: use max value for bits count in max value, or reset by additional
    // mask in spec
    reg &= ~(s.mask << s.offset);
    BK4819_WriteRegister(s.num, reg | (v << s.offset));
    redrawScreen = true;
}

// GUI functions

#ifndef ENABLE_FEAT_F4HWN
static void PutPixel(uint8_t x, uint8_t y, bool fill)
{
    UI_DrawPixelBuffer(gFrameBuffer, x, y, fill);
}
static void PutPixelStatus(uint8_t x, uint8_t y, bool fill)
{
    UI_DrawPixelBuffer(&gStatusLine, x, y, fill);
}
#endif

static void DrawVLine(int sy, int ey, int nx, bool fill)
{
    for (int i = sy; i <= ey; i++)
    {
        if (i < 56 && nx < 128)
        {
            PutPixel(nx, i, fill);
        }
    }
}

#ifndef ENABLE_FEAT_F4HWN
static void GUI_DisplaySmallest(const char *pString, uint8_t x, uint8_t y,
                                bool statusbar, bool fill)
{
    uint8_t c;
    uint8_t pixels;
    const uint8_t *p = (const uint8_t *)pString;

    while ((c = *p++) && c != '\0')
    {
        c -= 0x20;
        for (int i = 0; i < 3; ++i)
        {
            pixels = gFont3x5[c][i];
            for (int j = 0; j < 6; ++j)
            {
                if (pixels & 1)
                {
                    if (statusbar)
                        PutPixelStatus(x + i, y + j, fill);
                    else
                        PutPixel(x + i, y + j, fill);
                }
                pixels >>= 1;
            }
        }
        x += 4;
    }
}
#endif

// Utility functions

KEY_Code_t GetKey()
{
    KEY_Code_t btn = KEYBOARD_Poll();
    if (btn == KEY_INVALID && !GPIO_CheckBit(&GPIOC->DATA, GPIOC_PIN_PTT))
    {
        btn = KEY_PTT;
    }
    return btn;
}

static int clamp(int v, int min, int max)
{
    return v <= min ? min : (v >= max ? max : v);
}

static uint8_t my_abs(signed v) { return v > 0 ? v : -v; }

void SetState(State state)
{
    previousState = currentState;
    currentState = state;
    redrawScreen = true;
    redrawStatus = true;
}

// Radio functions

static void ToggleAFBit(bool on)
{
    uint16_t reg = BK4819_ReadRegister(BK4819_REG_47);
    reg &= ~(1 << 8);
    if (on)
        reg |= on << 8;
    BK4819_WriteRegister(BK4819_REG_47, reg);
}

static const BK4819_REGISTER_t registers_to_save[] = {
    BK4819_REG_30,
    BK4819_REG_37,
    BK4819_REG_3D,
    BK4819_REG_43,
    BK4819_REG_47,
    BK4819_REG_48,
    BK4819_REG_7E,
};

static uint16_t registers_stack[sizeof(registers_to_save)];

static void BackupRegisters()
{
    for (uint32_t i = 0; i < ARRAY_SIZE(registers_to_save); i++)
    {
        registers_stack[i] = BK4819_ReadRegister(registers_to_save[i]);
    }
}

static void RestoreRegisters()
{

    for (uint32_t i = 0; i < ARRAY_SIZE(registers_to_save); i++)
    {
        BK4819_WriteRegister(registers_to_save[i], registers_stack[i]);
    }

#ifdef ENABLE_FEAT_F4HWN
    gVfoConfigureMode = VFO_CONFIGURE;
#endif
}

static void ToggleAFDAC(bool on)
{
    uint32_t Reg = BK4819_ReadRegister(BK4819_REG_30);
    Reg &= ~(1 << 9);
    if (on)
        Reg |= (1 << 9);
    BK4819_WriteRegister(BK4819_REG_30, Reg);
}

static void SetF(uint32_t f)
{
    fMeasure = f;

    BK4819_SetFrequency(fMeasure);
    BK4819_PickRXFilterPathBasedOnFrequency(fMeasure);
    uint16_t reg = BK4819_ReadRegister(BK4819_REG_30);
    BK4819_WriteRegister(BK4819_REG_30, 0);
    BK4819_WriteRegister(BK4819_REG_30, reg);
}

// Spectrum related

bool IsPeakOverLevel() { return peak.rssi >= settings.rssiTriggerLevel; }

static void ResetPeak()
{
    peak.t = 0;
    peak.rssi = 0;
}

#ifdef ENABLE_FEAT_F4HWN_SPECTRUM
    static void setTailFoundInterrupt()
    {
        BK4819_WriteRegister(BK4819_REG_3F, BK4819_REG_02_CxCSS_TAIL | BK4819_REG_02_SQUELCH_FOUND);
    }

    static bool checkIfTailFound()
    {
      uint16_t interrupt_status_bits;
      // if interrupt waiting to be handled
      if(BK4819_ReadRegister(BK4819_REG_0C) & 1u) {
        // reset the interrupt
        BK4819_WriteRegister(BK4819_REG_02, 0);
        // fetch the interrupt status bits
        interrupt_status_bits = BK4819_ReadRegister(BK4819_REG_02);
        // if tail found interrupt
        if (interrupt_status_bits & BK4819_REG_02_CxCSS_TAIL)
        {
            listenT = 0;
            // disable interrupts
            BK4819_WriteRegister(BK4819_REG_3F, 0);
            // reset the interrupt
            BK4819_WriteRegister(BK4819_REG_02, 0);
            return true;
        }
      }
      return false;
    }
#endif

bool IsCenterMode() { return settings.scanStepIndex < S_STEP_2_5kHz; }
// scan step in 0.01khz
uint16_t GetScanStep() { return scanStepValues[settings.scanStepIndex]; }

uint16_t GetStepsCount()
{
#ifdef ENABLE_SCAN_RANGES
    if (gScanRangeStart)
    {
        uint32_t range = gScanRangeStop - gScanRangeStart;
        uint16_t step = GetScanStep();
        return (range / step) + 1;  // +1 to include up limit
    }
#endif
    return 128 >> settings.stepsCount;
}

#ifdef ENABLE_SCAN_RANGES
static uint16_t GetStepsCountDisplay()
{
    if (gScanRangeStart)
    {
        return (gScanRangeStop - gScanRangeStart) / GetScanStep();
    }
    return GetStepsCount();
}
#endif

uint32_t GetBW() { return GetStepsCount() * GetScanStep(); }
uint32_t GetFStart()
{
    return IsCenterMode() ? currentFreq - (GetBW() >> 1) : currentFreq;
}

uint32_t GetFEnd()
{
#ifdef ENABLE_SCAN_RANGES
    if (gScanRangeStart)
    {
        return gScanRangeStop;
    }
#endif
    return currentFreq + GetBW();
}

static void TuneToPeak()
{
    scanInfo.f = peak.f;
    scanInfo.rssi = peak.rssi;
    scanInfo.i = peak.i;
    SetF(scanInfo.f);
}

static void DeInitSpectrum()
{
    SetF(initialFreq);
    RestoreRegisters();
    isInitialized = false;
}

uint8_t GetBWRegValueForScan()
{
    return scanStepBWRegValues[settings.scanStepIndex];
}

uint16_t GetRssi()
{
    // SYSTICK_DelayUs(800);
    // testing autodelay based on Glitch value
    while ((BK4819_ReadRegister(0x63) & 0b11111111) >= 255)
    {
        SYSTICK_DelayUs(100);
    }
    uint16_t rssi = BK4819_GetRSSI();
#ifdef ENABLE_AM_FIX
    if (settings.modulationType == MODULATION_AM && gSetting_AM_fix)
        rssi += AM_fix_get_gain_diff() * 2;
#endif
    return rssi;
}

static void ToggleAudio(bool on)
{
    if (on == audioState)
    {
        return;
    }
    audioState = on;
    if (on)
    {
        AUDIO_AudioPathOn();
    }
    else
    {
        AUDIO_AudioPathOff();
    }
}

static void ToggleRX(bool on)
{
    #ifdef ENABLE_FEAT_F4HWN_SPECTRUM
    if (isListening == on) {
        return;
    }
    #endif
    isListening = on;

    RADIO_SetupAGC(settings.modulationType == MODULATION_AM, lockAGC);
    BK4819_ToggleGpioOut(BK4819_GPIO6_PIN2_GREEN, on);

    ToggleAudio(on);
    ToggleAFDAC(on);
    ToggleAFBit(on);

    if (on)
    {
    #ifdef ENABLE_FEAT_F4HWN_SPECTRUM
        listenT = 100;
        BK4819_WriteRegister(0x43, listenBWRegValues[settings.listenBw]);
        setTailFoundInterrupt();
    #else
        listenT = 1000;
        BK4819_WriteRegister(0x43, listenBWRegValues[settings.listenBw]);
    #endif
    }
    else
    {
        BK4819_WriteRegister(0x43, GetBWRegValueForScan());
    }
}

// Scan info

static void ResetScanStats()
{
    scanInfo.rssi = 0;
    scanInfo.rssiMax = 0;
    scanInfo.iPeak = 0;
    scanInfo.fPeak = 0;
}

static void InitScan()
{
    ResetScanStats();
    scanInfo.i = 0;
    scanInfo.f = GetFStart();

    scanInfo.scanStep = GetScanStep();
    scanInfo.measurementsCount = GetStepsCount();
}

static void ResetBlacklist()
{
    for (int i = 0; i < 128; ++i)
    {
        if (rssiHistory[i] == RSSI_MAX_VALUE)
            rssiHistory[i] = 0;
    }
#ifdef ENABLE_SCAN_RANGES
    memset(blacklistFreqs, 0, sizeof(blacklistFreqs));
    blacklistFreqsIdx = 0;
#endif
}

static void RelaunchScan()
{
    InitScan();
    ResetPeak();
    ToggleRX(false);
#ifdef SPECTRUM_AUTOMATIC_SQUELCH
    settings.rssiTriggerLevel = RSSI_MAX_VALUE;
#endif
    preventKeypress = true;
    scanInfo.rssiMin = RSSI_MAX_VALUE;
}

static void UpdateScanInfo()
{
    if (scanInfo.rssi > scanInfo.rssiMax)
    {
        scanInfo.rssiMax = scanInfo.rssi;
        scanInfo.fPeak = scanInfo.f;
        scanInfo.iPeak = scanInfo.i;
    }

    if (scanInfo.rssi < scanInfo.rssiMin)
    {
        scanInfo.rssiMin = scanInfo.rssi;
        settings.dbMin = Rssi2DBm(scanInfo.rssiMin);
        redrawStatus = true;
    }
}

static void AutoTriggerLevel()
{
    if (settings.rssiTriggerLevel == RSSI_MAX_VALUE)
    {
        settings.rssiTriggerLevel = clamp(scanInfo.rssiMax + 8, 0, RSSI_MAX_VALUE);
    }
}

static void UpdatePeakInfoForce()
{
    peak.t = 0;
    peak.rssi = scanInfo.rssiMax;
    peak.f = scanInfo.fPeak;
    peak.i = scanInfo.iPeak;
    AutoTriggerLevel();
}

static void UpdatePeakInfo()
{
    if (peak.f == 0 || peak.t >= 1024 || peak.rssi < scanInfo.rssiMax)
        UpdatePeakInfoForce();
}

static void SetRssiHistory(uint16_t idx, uint16_t rssi)
{
#ifdef ENABLE_SCAN_RANGES
    if (scanInfo.measurementsCount > 128)
    {
        uint8_t i = (uint32_t)ARRAY_SIZE(rssiHistory) * 1000 / scanInfo.measurementsCount * idx / 1000;
        if (rssiHistory[i] < rssi || isListening)
            rssiHistory[i] = rssi;
        rssiHistory[(i + 1) % 128] = 0;
        return;
    }
#endif
    rssiHistory[idx] = rssi;
}

static void Measure()
{
    uint16_t rssi = scanInfo.rssi = GetRssi();
    SetRssiHistory(scanInfo.i, rssi);
}

// Update things by keypress

static uint16_t dbm2rssi(int dBm)
{
    return (dBm + 160 - dBmCorrTable[gRxVfo->Band]) * 2;
}

static void ClampRssiTriggerLevel()
{
    settings.rssiTriggerLevel =
        clamp(settings.rssiTriggerLevel, dbm2rssi(settings.dbMin),
              dbm2rssi(settings.dbMax));
}

static void UpdateRssiTriggerLevel(bool inc)
{
    if (inc)
        settings.rssiTriggerLevel += 2;
    else
        settings.rssiTriggerLevel -= 2;

    ClampRssiTriggerLevel();

    redrawScreen = true;
    redrawStatus = true;
}

static void UpdateDBMax(bool inc)
{
    if (inc && settings.dbMax < 10)
    {
        settings.dbMax += 1;
    }
    else if (!inc && settings.dbMax > settings.dbMin)
    {
        settings.dbMax -= 1;
    }
    else
    {
        return;
    }

    ClampRssiTriggerLevel();
    redrawStatus = true;
    redrawScreen = true;
    SYSTEM_DelayMs(20);
}

static void UpdateScanStep(bool inc)
{
    if (inc)
    {
        settings.scanStepIndex = settings.scanStepIndex != S_STEP_100_0kHz ? settings.scanStepIndex + 1 : 0;
    }
    else
    {
        settings.scanStepIndex = settings.scanStepIndex != 0 ? settings.scanStepIndex - 1 : S_STEP_100_0kHz;
    }

    settings.frequencyChangeStep = GetBW() >> 1;
    RelaunchScan();
    ResetBlacklist();
    redrawScreen = true;
}

static void UpdateCurrentFreq(bool inc)
{
    if (inc && currentFreq < F_MAX)
    {
        currentFreq += settings.frequencyChangeStep;
    }
    else if (!inc && currentFreq > F_MIN)
    {
        currentFreq -= settings.frequencyChangeStep;
    }
    else
    {
        return;
    }
    RelaunchScan();
    ResetBlacklist();
    redrawScreen = true;
}

static void UpdateCurrentFreqStill(bool inc)
{
    uint8_t offset = modulationTypeTuneSteps[settings.modulationType];
    uint32_t f = fMeasure;
    if (inc && f < F_MAX)
    {
        f += offset;
    }
    else if (!inc && f > F_MIN)
    {
        f -= offset;
    }
    SetF(f);
    redrawScreen = true;
}

static void UpdateFreqChangeStep(bool inc)
{
    uint16_t diff = GetScanStep() * 4;
    if (inc && settings.frequencyChangeStep < 200000)
    {
        settings.frequencyChangeStep += diff;
    }
    else if (!inc && settings.frequencyChangeStep > 10000)
    {
        settings.frequencyChangeStep -= diff;
    }
    SYSTEM_DelayMs(100);
    redrawScreen = true;
}

static void ToggleModulation()
{
    if (settings.modulationType < MODULATION_UKNOWN - 1)
    {
        settings.modulationType++;
    }
    else
    {
        settings.modulationType = MODULATION_FM;
    }
    RADIO_SetModulation(settings.modulationType);

    RelaunchScan();
    redrawScreen = true;
}

static void ToggleListeningBW()
{
    if (settings.listenBw == BK4819_FILTER_BW_NARROWER)
    {
        settings.listenBw = BK4819_FILTER_BW_WIDE;
    }
    else
    {
        settings.listenBw++;
    }
    redrawScreen = true;
}

#ifndef ENABLE_SPECTRUM_MOD_KEY
static void ToggleBacklight()
{
    settings.backlightState = !settings.backlightState;
    if (settings.backlightState)
    {
        BACKLIGHT_TurnOn();
    }
    else
    {
        BACKLIGHT_TurnOff();
    }
}
#endif

static void ToggleStepsCount()
{
    if (settings.stepsCount == STEPS_128)
    {
        settings.stepsCount = STEPS_16;
    }
    else
    {
        settings.stepsCount--;
    }
    settings.frequencyChangeStep = GetBW() >> 1;
    RelaunchScan();
    ResetBlacklist();
    redrawScreen = true;
}

static void ResetFreqInput()
{
    tempFreq = 0;
    for (int i = 0; i < 10; ++i)
    {
        freqInputString[i] = '-';
    }
}

static void FreqInput()
{
    freqInputIndex = 0;
    freqInputDotIndex = 0;
    ResetFreqInput();
    SetState(FREQ_INPUT);
}

static void UpdateFreqInput(KEY_Code_t key)
{
    if (key != KEY_EXIT && freqInputIndex >= 10)
    {
        return;
    }
    if (key == KEY_STAR)
    {
        if (freqInputIndex == 0 || freqInputDotIndex)
        {
            return;
        }
        freqInputDotIndex = freqInputIndex;
    }
    if (key == KEY_EXIT)
    {
        freqInputIndex--;
        if (freqInputDotIndex == freqInputIndex)
            freqInputDotIndex = 0;
    }
    else
    {
        freqInputArr[freqInputIndex++] = key;
    }

    ResetFreqInput();

#ifdef ENABLE_SPECTRUM_FREQ_CENTER
    // without '*' the first 3 digits are MHz, as in the VFO: 135000 -> 135.000
    uint8_t dotIndex = freqInputDotIndex ? freqInputDotIndex
                                         : (freqInputIndex > 3 ? 3 : freqInputIndex);
#else
    uint8_t dotIndex =
        freqInputDotIndex == 0 ? freqInputIndex : freqInputDotIndex;
#endif

    KEY_Code_t digitKey;
    for (int i = 0; i < 10; ++i)
    {
        if (i < freqInputIndex)
        {
            digitKey = freqInputArr[i];
            freqInputString[i] = digitKey <= KEY_9 ? '0' + digitKey - KEY_0 : '.';
        }
        else
        {
            freqInputString[i] = '-';
        }
    }

    uint32_t base = 100000; // 1MHz in BK units
    for (int i = dotIndex - 1; i >= 0; --i)
    {
        tempFreq += (freqInputArr[i] - KEY_0) * base;
        base *= 10;
    }

    base = 10000; // 0.1MHz in BK units
    if (dotIndex < freqInputIndex)
    {
        for (int i = dotIndex + 1; i < freqInputIndex; ++i)
        {
            tempFreq += (freqInputArr[i] - KEY_0) * base;
            base /= 10;
        }
    }
    redrawScreen = true;
}

static void Blacklist()
{
#ifdef ENABLE_SCAN_RANGES
    blacklistFreqs[blacklistFreqsIdx++ % ARRAY_SIZE(blacklistFreqs)] = peak.i;
#endif

    SetRssiHistory(peak.i, RSSI_MAX_VALUE);
    ResetPeak();
    ToggleRX(false);
    ResetScanStats();
}

#ifdef ENABLE_SCAN_RANGES
static bool IsBlacklisted(uint16_t idx)
{
    if (blacklistFreqsIdx)
        for (uint8_t i = 0; i < ARRAY_SIZE(blacklistFreqs); i++)
            if (blacklistFreqs[i] == idx)
                return true;
    return false;
}
#endif

// Draw things

// applied x2 to prevent initial rounding
uint8_t Rssi2PX(uint16_t rssi, uint8_t pxMin, uint8_t pxMax)
{
    const int DB_MIN = settings.dbMin << 1;
    const int DB_MAX = settings.dbMax << 1;
    const int DB_RANGE = DB_MAX - DB_MIN;

    const uint8_t PX_RANGE = pxMax - pxMin;

    int dbm = clamp(Rssi2DBm(rssi) << 1, DB_MIN, DB_MAX);

    return ((dbm - DB_MIN) * PX_RANGE + DB_RANGE / 2) / DB_RANGE + pxMin;
}

uint8_t Rssi2Y(uint16_t rssi)
{
    return DrawingEndY - Rssi2PX(rssi, 0, DrawingEndY);
}

#ifdef ENABLE_FEAT_F4HWN
    static void DrawSpectrum()
    {
        uint16_t steps = GetStepsCount();
        // max bars at 128 to correctly draw larger numbers of samples
        uint8_t bars = (steps > 128) ? 128 : steps;

        uint8_t ox = 0;
        for (uint8_t i = 0; i < bars; ++i)
        {
            uint16_t rssi = rssiHistory[(bars>128) ? i >> settings.stepsCount : i];
            
#ifdef ENABLE_SCAN_RANGES
            uint8_t x;
            if (gScanRangeStart && bars > 1)
            {
                // Total width units = (bars - 1) full bars + 2 half bars = bars
                // First bar: half width, middle bars: full width, last bar: half width
                // Scale: 128 pixels / (bars - 1) = pixels per full bar
                uint16_t fullWidth = 128 * 2 / (bars - 1);  // x2 for precision
                
                if (i == 0)
                {
                    x = fullWidth / 4;  // half of half (because fullWidth is x2)
                }
                else
                {
                    // Position = half + (i-1) full bars + current bar
                    x = fullWidth / 4 + (uint16_t)i * fullWidth / 2;
                    if (i == bars - 1) x = 128;  // Last bar ends at screen edge
                }
            }
            else
#endif
            {
                uint8_t shift_graph = 64 / steps + 1;
                x = i * 128 / bars + shift_graph;
            }

            if (rssi != RSSI_MAX_VALUE)
            {
                for (uint8_t xx = ox; xx < x; xx++)
                {
                    DrawVLine(Rssi2Y(rssi), DrawingEndY, xx, true);
                }
            }
            ox = x;
        }
    }
#else
    static void DrawSpectrum()
    {
        for (uint8_t x = 0; x < 128; ++x)
        {
            uint16_t rssi = rssiHistory[x >> settings.stepsCount];
            if (rssi != RSSI_MAX_VALUE)
            {
                DrawVLine(Rssi2Y(rssi), DrawingEndY, x, true);
            }
        }
    }
#endif

#ifdef ENABLE_SPECTRUM_DIRECT_ENTRY
static bool fKeyArmed;  // F pressed: the next key is a function
#ifdef ENABLE_SPECTRUM_BAND_HOP
    #if !defined(ENABLE_BAND_NAMES) || !defined(ENABLE_SPECTRUM_CLEAN_UI)
        #error "ENABLE_SPECTRUM_BAND_HOP needs ENABLE_BAND_NAMES and ENABLE_SPECTRUM_CLEAN_UI"
    #endif
// Band hop: after every sweep without a signal the window moves on by its own
// width, like pressing the arrow key, and wraps from the band end to its start.
static bool     hopOn;
static uint32_t hopLo, hopHi;
static uint8_t  starState;  // F + *: 1 = held, short or long not known yet; 2 = long done, wait for release
#endif
#endif

#ifdef ENABLE_SPECTRUM_BAND_HOP
// "2m Scan 80%" readable at the top left while the band scan runs; the percentage
// is how much of the band the windows have covered so far in this round
static void DrawHopLabel(void)
{
    if (hopOn) {
        uint32_t end = GetFStart() + GetBW();  // GetFEnd() is off in center mode
        if (end > hopHi)
            end = hopHi;
        const uint32_t done = end > hopLo ? end - hopLo : 0;
        sprintf(String, "%s Scan %u%%", BANDNAME_Get(hopLo), (unsigned)(done * 100 / (hopHi - hopLo)));
        UI_PrintStringSmallBufferNormal(String, gStatusLine);
    }
}
#endif

static void DrawStatus()
{
#ifdef SPECTRUM_EXTRA_VALUES
    sprintf(String, "%d/%d P:%d T:%d", settings.dbMin, settings.dbMax,
            Rssi2DBm(peak.rssi), Rssi2DBm(settings.rssiTriggerLevel));
#else
    sprintf(String, "%d/%d", settings.dbMin, settings.dbMax);
#endif
#ifndef ENABLE_SPECTRUM_CLEAN_UI  // nobody reads the dB range
    GUI_DisplaySmallest(String, 0, 1, true, true);
#endif

#if defined(ENABLE_SPECTRUM_SDR_LABELS) && !defined(ENABLE_SPECTRUM_CLEAN_UI)
    // the arrow-key step, moved up from the frequency line
    sprintf(String, "\x7F%u.%02uk", settings.frequencyChangeStep / 100, settings.frequencyChangeStep % 100);
    GUI_DisplaySmallest(String, 64, 1, true, true);
#endif
#ifdef ENABLE_SPECTRUM_MONITOR_KEY
    if (monitorMode)
        GUI_DisplaySmallest("M", 98, 1, true, true);  // squelch off
#endif
#ifdef ENABLE_SPECTRUM_BAND_HOP
    DrawHopLabel();
#endif
#ifdef ENABLE_SPECTRUM_DIRECT_ENTRY
    if (fKeyArmed)
    #ifdef ENABLE_SPECTRUM_SDR_LABELS
        GUI_DisplaySmallest("F", 104, 1, true, true);
    #else
        GUI_DisplaySmallest("F", 60, 1, true, true);
    #endif
#endif

    BOARD_ADC_GetBatteryInfo(&gBatteryVoltages[gBatteryCheckCounter++ % 4],
                             &gBatteryCurrent);

    uint16_t voltage = (gBatteryVoltages[0] + gBatteryVoltages[1] +
                        gBatteryVoltages[2] + gBatteryVoltages[3]) /
                       4 * 760 / gBatteryCalibration[3];

    unsigned perc = BATTERY_VoltsToPercent(voltage);

    // sprintf(String, "%d %d", voltage, perc);
    // GUI_DisplaySmallest(String, 48, 1, true, true);

    gStatusLine[116] = 0b00011100;
    gStatusLine[117] = 0b00111110;
    for (int i = 118; i <= 126; i++)
    {
        gStatusLine[i] = 0b00100010;
    }

    for (unsigned i = 127; i >= 118; i--)
    {
        if (127 - i <= (perc + 5) * 9 / 100)
        {
            gStatusLine[i] = 0b00111110;
        }
    }
}

#ifdef ENABLE_FEAT_F4HWN_SPECTRUM
static void ShowChannelName(uint32_t f)
{
    static uint32_t channelF = 0;
    static char channelName[12]; 

    if (isListening)
    {
        if (f != channelF) {
            channelF = f;
            unsigned int i;
            memset(channelName, 0, sizeof(channelName));
            for (i = 0; IS_MR_CHANNEL(i); i++)
            {
                if (RADIO_CheckValidChannel(i, false, 0))
                {
                    if (SETTINGS_FetchChannelFrequency(i) == channelF)
                    {
                        SETTINGS_FetchChannelName(channelName, i);
                        break;
                    }
                }
            }
        }
        if (channelName[0] != 0) {
            UI_PrintStringSmallBufferNormal(channelName, gStatusLine + 36);
        }
    }
    else
    {
        memset(&gStatusLine[36], 0, 100 - 28);
    }
#ifdef ENABLE_SPECTRUM_BAND_HOP
    DrawHopLabel();  // the line above cleared part of it
#endif
    ST7565_BlitStatusLine();
}
#endif

#if defined(ENABLE_SPECTRUM_CLEAN_UI) || defined(ENABLE_SPECTRUM_ACTIVITY)
// "26.455", "145.5125", "118.00833": no trailing zeros, at least kHz
static void FormatFreq(char *s, uint32_t f)
{
    sprintf(s, "%u.%05u", f / 100000, f % 100000);
    for (char *e = s + strlen(s) - 1; *e == '0' && e[-3] != '.'; e--)
        *e = '\0';
}
#endif

static void DrawF(uint32_t f)
{
#ifdef ENABLE_SPECTRUM_CLEAN_UI
    // big digits without trailing zeros (at least kHz): 26.455, 145.5125, 118.00833
    FormatFreq(String, f);
    UI_PrintString(String, 0, 0, 0, 8);

    // modulation as an inverted badge, top right
    const char   *mod = gModulationStr[settings.modulationType];
    const uint8_t x   = 126 - strlen(mod) * 4;
    GUI_DisplaySmallest(mod, x, 1, false, true);
    for (uint8_t i = x - 2; i < 128; i++)
        gFrameBuffer[0][i] ^= 0x7F;
#else
    sprintf(String, "%u.%05u", f / 100000, f % 100000);
    UI_PrintStringSmallNormal(String, 8, 127, 0);

    sprintf(String, "%3s", gModulationStr[settings.modulationType]);
    GUI_DisplaySmallest(String, 116, 1, false, true);
    sprintf(String, "%4sk", bwOptions[settings.listenBw]);
    GUI_DisplaySmallest(String, 108, 7, false, true);
#endif

#ifdef ENABLE_FEAT_F4HWN_SPECTRUM
    ShowChannelName(f);
#endif
}

static void DrawNums()
{

#ifdef ENABLE_SPECTRUM_CLEAN_UI
    if (0)  // points and scan step: only shown for a moment when changed
#else
    if (currentState == SPECTRUM)
#endif
    {
#ifdef ENABLE_SCAN_RANGES
        if (gScanRangeStart)
        {
            sprintf(String, "%ux", GetStepsCountDisplay());
        }
        else
#endif
        {
            sprintf(String, "%ux", GetStepsCount());
        }
        GUI_DisplaySmallest(String, 0, 1, false, true);
        sprintf(String, "%u.%02uk", GetScanStep() / 100, GetScanStep() % 100);
        GUI_DisplaySmallest(String, 0, 7, false, true);
    }

#ifdef ENABLE_SPECTRUM_SDR_LABELS
    {   // as on an SDR: lower edge left, center in the middle, upper edge right (all modes)
        const uint32_t fStart = GetFStart();
        // GetFEnd() is start + BW only outside center mode (upstream never showed it there)
        const uint32_t fEnd   = IsCenterMode() ? fStart + GetBW() : GetFEnd();
        const uint32_t fMid   = fStart + (fEnd - fStart) / 2;

        sprintf(String, "%u.%03u", fStart / 100000, fStart % 100000 / 100);
        GUI_DisplaySmallest(String, 0, 49, false, true);

#ifdef ENABLE_SPECTRUM_CLEAN_UI
        if (infoT)
            strcpy(String, infoText);
        else
#endif
        sprintf(String, "%u.%05u", fMid / 100000, fMid % 100000);
        GUI_DisplaySmallest(String, 64 - strlen(String) * 2, 49, false, true);

        sprintf(String, "%u.%03u", fEnd / 100000, fEnd % 100000 / 100);
        GUI_DisplaySmallest(String, 128 - strlen(String) * 4, 49, false, true);
    }
#else
    if (IsCenterMode())
    {
        sprintf(String, "%u.%05u \x7F%u.%02uk", currentFreq / 100000,
                currentFreq % 100000, settings.frequencyChangeStep / 100,
                settings.frequencyChangeStep % 100);
        GUI_DisplaySmallest(String, 36, 49, false, true);
    }
    else
    {
        sprintf(String, "%u.%05u", GetFStart() / 100000, GetFStart() % 100000);
        GUI_DisplaySmallest(String, 0, 49, false, true);

        sprintf(String, "\x7F%u.%02uk", settings.frequencyChangeStep / 100,
                settings.frequencyChangeStep % 100);
        GUI_DisplaySmallest(String, 48, 49, false, true);

        sprintf(String, "%u.%05u", GetFEnd() / 100000, GetFEnd() % 100000);
        GUI_DisplaySmallest(String, 93, 49, false, true);
    }
#endif
}

static void DrawRssiTriggerLevel()
{
    if (settings.rssiTriggerLevel == RSSI_MAX_VALUE || monitorMode)
        return;
    uint8_t y = Rssi2Y(settings.rssiTriggerLevel);
    for (uint8_t x = 0; x < 128; x += 2)
    {
        PutPixel(x, y, true);
    }
}

static void DrawTicks()
{
    uint32_t f = GetFStart();
    uint32_t span = GetFEnd() - GetFStart();
    uint32_t step = span / 128;
    for (uint8_t i = 0; i < 128; i += (1 << settings.stepsCount))
    {
        f = GetFStart() + span * i / 128;
        uint8_t barValue = 0b00000001;
        (f % 10000) < step && (barValue |= 0b00000010);
        (f % 50000) < step && (barValue |= 0b00000100);
        (f % 100000) < step && (barValue |= 0b00011000);

        gFrameBuffer[5][i] |= barValue;
    }

    // center
    if (IsCenterMode())
    {
        memset(gFrameBuffer[5] + 62, 0x80, 5);
        gFrameBuffer[5][64] = 0xff;
    }
    else
    {
        memset(gFrameBuffer[5] + 1, 0x80, 3);
        memset(gFrameBuffer[5] + 124, 0x80, 3);

        gFrameBuffer[5][0] = 0xff;
        gFrameBuffer[5][127] = 0xff;
    }
}

static void DrawArrow(uint8_t x)
{
    for (signed i = -2; i <= 2; ++i)
    {
        signed v = x + i;
        if (!(v & 128))
        {
            gFrameBuffer[5][v] |= (0b01111000 << my_abs(i)) & 0b01111000;
        }
    }
}

#ifdef ENABLE_SPECTRUM_PTT_TX
static void LeaveToTransmit(void);
#endif
#ifdef ENABLE_SPECTRUM_TAKE_PEAK
// a signal was found on f while sweeping
static void Found(uint32_t f)
{
    foundFreq = f;
#ifdef ENABLE_SPECTRUM_ACTIVITY
    // the same channel again (within one scan step)? else a new entry, the oldest drops out
    uint8_t   i;
    Activity_t a = {f, actTime, 1};
    for (i = 0; i < actN; i++) {
        if ((act[i].f > f ? act[i].f - f : f - act[i].f) < GetScanStep()) {
            a.count = act[i].count < 99 ? act[i].count + 1 : 99;
            break;
        }
    }
    if (i == actN && actN < ACT_N)
        actN++;
    if (i == ACT_N)
        i = ACT_N - 1;
    memmove(&act[1], &act[0], i * sizeof(act[0]));  // most recent first
    act[0] = a;
#endif
}
#endif


#ifdef ENABLE_SPECTRUM_ACTIVITY
static void RenderActivity(void)
{
    sprintf(String, "ACTIVITY %u", actN);
    UI_PrintStringSmallNormal(String, 0, 127, 0);
    if (!actN) {
        UI_PrintStringSmallNormal("NOTHING YET", 0, 127, 3);
        return;
    }
    const uint8_t top = actSel > 5 ? actSel - 5 : 0;
    for (uint8_t r = 0; r < 6 && top + r < actN; r++) {
        const Activity_t *a   = &act[top + r];
        const uint32_t    age = (actTime - a->t) / 2;  // seconds
        char f[12], t[6];
        FormatFreq(f, a->f);
        if (age < 60)
            sprintf(t, "%us", age);
        else if (age < 3600)
            sprintf(t, "%um", age / 60);
        else
            sprintf(t, "%uh", age / 3600);
        sprintf(String, "%-9s%3ux%4s", f, a->count, t);
        UI_PrintStringSmallNormal(String, 0, 0, r + 1);
        if (top + r == actSel)
            for (uint8_t x = 0; x < 128; x++)
                gFrameBuffer[r + 1][x] ^= 0xFF;
    }
}

// keys while the list is open; the scan keeps running behind it
static void OnKeyDownActivity(uint8_t key)
{
    switch (key) {
    case KEY_UP:
        if (actSel)
            actSel--;
        break;
    case KEY_DOWN:
        if (actSel + 1 < actN)
            actSel++;
        break;
    case KEY_MENU:  // spectrum centered on the entry, arrow on it, EXIT/PTT take it
        if (actN) {
            const uint32_t f    = act[actSel].f;
            const uint32_t half = (GetStepsCount() / 2) * GetScanStep();
            currentFreq = (!IsCenterMode() && f - F_MIN >= half) ? f - half : f;
            foundFreq   = f;
        #ifdef ENABLE_SPECTRUM_AUTO_LEVEL
            autoTriggerPending = true;
        #endif
            ResetBlacklist();
            RelaunchScan();
        }
        // fall through
    case KEY_EXIT:
        actOpen = false;
        break;
    case KEY_PTT:  // talk on the selected entry
        if (actN) {
            foundFreq = act[actSel].f;
            actOpen   = false;
            LeaveToTransmit();
        }
        break;
    default:
        break;
    }
    redrawScreen = true;
}
#endif

#ifdef ENABLE_SPECTRUM_PTT_TX
    #ifndef ENABLE_SPECTRUM_TAKE_PEAK
        #error "ENABLE_SPECTRUM_PTT_TX needs ENABLE_SPECTRUM_TAKE_PEAK"
    #endif
// PTT = talk: leave the spectrum like EXIT; the VFO takes the shown frequency
// (app/main.c) and the main loop sees the still held PTT and transmits there.
static void LeaveToTransmit(void)
{
#ifdef ENABLE_FEAT_F4HWN_SPECTRUM
    SaveSettings();
#endif
#ifdef ENABLE_FEAT_F4HWN_RESUME_STATE
    gEeprom.CURRENT_STATE = 0;
    SETTINGS_WriteCurrentState();
#endif
    DeInitSpectrum();
}
#endif

static void OnKeyDown(uint8_t key)
{
#ifdef ENABLE_SPECTRUM_ACTIVITY
    if (actOpen) {
        OnKeyDownActivity(key);
        return;
    }
    if (key == KEY_MENU && !fKeyArmed) {  // MENU: open the activity list
        actOpen      = true;
        actSel       = 0;
        redrawScreen = true;
        return;
    }
#endif
#ifdef ENABLE_SPECTRUM_BAND_HOP
    if (starState && key == KEY_STAR) {  // F + * held
        if (starState == 1 && kbd.counter >= 16) {
            starState = 2;
            hopOn = !hopOn && BANDNAME_Limits(GetFStart() + (GetBW() >> 1), &hopLo, &hopHi);
    #ifdef ENABLE_SCAN_RANGES
            if (hopOn)
                gScanRangeStart = 0;  // a scan range would pin the window
    #endif
            strcpy(infoText, hopOn ? "BAND SCAN ON" : "BAND SCAN OFF");
            infoT        = 4;
            redrawStatus = true;
            redrawScreen = true;
        }
        return;
    }
#endif
#ifdef ENABLE_SPECTRUM_DIRECT_ENTRY
    // Digits enter the frequency directly; functions need F first (F + digit = the
    // digit's function, F + * = trigger level down, F + F cancels).
#ifdef ENABLE_SPECTRUM_PTT_TX
    if (key == KEY_PTT && !fKeyArmed) {  // talk on the shown frequency; F + PTT = still view
        LeaveToTransmit();
        return;
    }
#endif
    if (key == KEY_F && kbd.counter >= 16) {  // F held: trigger level down, repeating
        fKeyArmed    = false;
        redrawStatus = true;
        UpdateRssiTriggerLevel(false);
        return;
    }
    if (!fKeyArmed) {
        if (key <= KEY_9) {
    #ifdef ENABLE_SCAN_RANGES
            gScanRangeStart = 0;  // a scan range would pin the display
    #endif
            FreqInput();
            UpdateFreqInput(key);
            return;
        }
        if (key == KEY_F) {
            fKeyArmed    = true;
            redrawStatus = true;
            return;
        }
    }
    else {
        fKeyArmed    = false;
        redrawStatus = true;
        if (key == KEY_F)
            return;
    #ifdef ENABLE_SPECTRUM_BAND_HOP
        if (key == KEY_STAR) {  // short: trigger level down on release, long: band hop
            starState = 1;
            return;
        }
    #else
        if (key == KEY_STAR)
            key = KEY_F;  // the old F function: trigger level down
    #endif
    #ifdef ENABLE_SPECTRUM_MONITOR_KEY
        if (key == KEY_SIDE1) {
            Blacklist();  // F + side key 1: blacklist, also while a signal is heard
            return;
        }
    #endif
    }
#endif
    switch (key)
    {
    case KEY_3:
        UpdateDBMax(true);
        break;
    case KEY_9:
        UpdateDBMax(false);
        break;
    case KEY_1:
        UpdateScanStep(true);
        break;
    case KEY_7:
        UpdateScanStep(false);
        break;
    case KEY_2:
        UpdateFreqChangeStep(true);
        break;
    case KEY_8:
        UpdateFreqChangeStep(false);
        break;
    case KEY_UP:
#ifdef ENABLE_SCAN_RANGES
        if (!gScanRangeStart)
#endif
            UpdateCurrentFreq(true);
        break;
    case KEY_DOWN:
#ifdef ENABLE_SCAN_RANGES
        if (!gScanRangeStart)
#endif
            UpdateCurrentFreq(false);
        break;
    case KEY_SIDE1:
#ifdef ENABLE_SPECTRUM_MONITOR_KEY
        // while a signal is heard (or monitoring): squelch off/on on this frequency;
        // the scan settings (trigger level etc.) are untouched, the scan just resumes
        if (isListening || monitorMode) {
            monitorMode  = !monitorMode;
            redrawStatus = true;
            break;
        }
#endif
        Blacklist();
        break;
    case KEY_STAR:
        UpdateRssiTriggerLevel(true);
        break;
    case KEY_F:
        UpdateRssiTriggerLevel(false);
        break;
    case KEY_5:
#ifdef ENABLE_SPECTRUM_FREQ_CENTER
        // a scan range would block the input: drop it, the entered frequency becomes the center
        gScanRangeStart = 0;
#elif defined(ENABLE_SCAN_RANGES)
        if (!gScanRangeStart)
#endif
            FreqInput();
        break;
    case KEY_0:
        ToggleModulation();
        break;
    case KEY_6:
        ToggleListeningBW();
        break;
    case KEY_4:
#ifdef ENABLE_SCAN_RANGES
        if (!gScanRangeStart)
#endif
            ToggleStepsCount();
        break;
    case KEY_SIDE2:
#ifdef ENABLE_SPECTRUM_MOD_KEY
        ToggleModulation();  // FM -> AM -> USB -> LSB; the light just stays on
#else
        ToggleBacklight();
#endif
        break;
    case KEY_PTT:
        SetState(STILL);
        TuneToPeak();
        break;
    case KEY_MENU:
        break;
    case KEY_EXIT:
        if (menuState)
        {
            menuState = 0;
            break;
        }
#ifdef ENABLE_FEAT_F4HWN_SPECTRUM
        SaveSettings();
#endif
#ifdef ENABLE_FEAT_F4HWN_RESUME_STATE
        gEeprom.CURRENT_STATE = 0;
        SETTINGS_WriteCurrentState();
#endif
        DeInitSpectrum();
        break;
    default:
        break;
    }
#ifdef ENABLE_SPECTRUM_CLEAN_UI
    switch (key)
    {   // a setting changed: show its new value in plain text for a moment
    case KEY_1:
    case KEY_7:
        sprintf(infoText, "STEP %u.%02uk", GetScanStep() / 100, GetScanStep() % 100);
        break;
    case KEY_2:
    case KEY_8:
        sprintf(infoText, "TUNE %u.%02uk", settings.frequencyChangeStep / 100, settings.frequencyChangeStep % 100);
        break;
    case KEY_3:
    case KEY_9:
        sprintf(infoText, "TOP %d dBm", settings.dbMax);
        break;
    case KEY_4:
        sprintf(infoText, "%u POINTS", GetStepsCount());
        break;
    case KEY_6:
        sprintf(infoText, "FILTER %sk", bwOptions[settings.listenBw]);
        break;
    default:
        return;
    }
    infoT        = 4;
    redrawScreen = true;
#endif
}

static void OnKeyDownFreqInput(uint8_t key)
{
    switch (key)
    {
    case KEY_0:
    case KEY_1:
    case KEY_2:
    case KEY_3:
    case KEY_4:
    case KEY_5:
    case KEY_6:
    case KEY_7:
    case KEY_8:
    case KEY_9:
    case KEY_STAR:
        UpdateFreqInput(key);
        break;
    case KEY_EXIT:
        if (freqInputIndex == 0)
        {
            SetState(previousState);
            break;
        }
        UpdateFreqInput(key);
        break;
    case KEY_MENU:
        if (tempFreq < F_MIN || tempFreq > F_MAX)
        {
            break;
        }
        SetState(previousState);
        currentFreq = tempFreq;
        if (currentState == SPECTRUM)
        {
#ifdef ENABLE_SPECTRUM_AUTO_LEVEL
            autoTriggerPending = true;  // new place, new noise: level again
#endif
#ifdef ENABLE_SPECTRUM_FREQ_CENTER
            {   // the entered frequency is the center of the display, as at start
                const uint32_t half = (GetStepsCount() / 2) * GetScanStep();
                if (!IsCenterMode() && tempFreq - F_MIN >= half)  // center mode: already the center
                    currentFreq = tempFreq - half;
            }
#endif
            ResetBlacklist();
            RelaunchScan();
        }
        else
        {
            SetF(currentFreq);
        }
        break;
    default:
        break;
    }
}

void OnKeyDownStill(KEY_Code_t key)
{
    switch (key)
    {
    case KEY_3:
        UpdateDBMax(true);
        break;
    case KEY_9:
        UpdateDBMax(false);
        break;
    case KEY_UP:
        if (menuState)
        {
            SetRegMenuValue(menuState, true);
            break;
        }
        UpdateCurrentFreqStill(true);
        break;
    case KEY_DOWN:
        if (menuState)
        {
            SetRegMenuValue(menuState, false);
            break;
        }
        UpdateCurrentFreqStill(false);
        break;
    case KEY_STAR:
        UpdateRssiTriggerLevel(true);
        break;
    case KEY_F:
        UpdateRssiTriggerLevel(false);
        break;
    case KEY_5:
        FreqInput();
        break;
    case KEY_0:
        ToggleModulation();
        break;
    case KEY_6:
        ToggleListeningBW();
        break;
    case KEY_SIDE1:
        monitorMode = !monitorMode;
        break;
    case KEY_SIDE2:
#ifdef ENABLE_SPECTRUM_MOD_KEY
        ToggleModulation();  // FM -> AM -> USB -> LSB; the light just stays on
#else
        ToggleBacklight();
#endif
        break;
    case KEY_PTT:
#ifdef ENABLE_SPECTRUM_PTT_TX
        foundFreq = fMeasure;  // talk on the frequency of the still view
        LeaveToTransmit();
        break;
#endif
        // TODO: start transmit
        /* BK4819_ToggleGpioOut(BK4819_GPIO6_PIN2_GREEN, false);
        BK4819_ToggleGpioOut(BK4819_GPIO5_PIN1_RED, true); */
        break;
    case KEY_MENU:
        if (menuState == ARRAY_SIZE(registerSpecs) - 1)
        {
            menuState = 1;
        }
        else
        {
            menuState++;
        }
        redrawScreen = true;
        break;
    case KEY_EXIT:
        if (!menuState)
        {
            SetState(SPECTRUM);
            lockAGC = false;
            monitorMode = false;
            RelaunchScan();
            break;
        }
        menuState = 0;
        break;
    default:
        break;
    }
}

static void RenderFreqInput() { UI_PrintString(freqInputString, 2, 127, 0, 8); }

static void RenderStatus()
{
    memset(gStatusLine, 0, sizeof(gStatusLine));
    DrawStatus();
    ST7565_BlitStatusLine();
}

static void RenderSpectrum()
{
    DrawTicks();
#ifdef ENABLE_SPECTRUM_TAKE_PEAK
    // arrow and top frequency show where PTT would transmit after EXIT: the last
    // signal heard, else the VFO frequency; noise peaks don't move them
    const uint32_t f      = foundFreq ? foundFreq : gTxVfo->pRX->Frequency;
    const uint32_t fStart = GetFStart();
    const uint32_t idx    = (f - fStart) / GetScanStep();
    if (f >= fStart && idx < GetStepsCount())
        DrawArrow(128u * idx / GetStepsCount());
#else
    DrawArrow(128u * peak.i / GetStepsCount());
#endif
    DrawSpectrum();
    DrawRssiTriggerLevel();
#ifdef ENABLE_SPECTRUM_TAKE_PEAK
    DrawF(f);
#else
    DrawF(peak.f);
#endif
    DrawNums();
}

static void RenderStill()
{
    DrawF(fMeasure);

    const uint8_t METER_PAD_LEFT = 3;

    memset(&gFrameBuffer[2][METER_PAD_LEFT], 0b00010000, 121);

    for (int i = 0; i < 121; i += 5)
    {
        gFrameBuffer[2][i + METER_PAD_LEFT] = 0b00110000;
    }

    for (int i = 0; i < 121; i += 10)
    {
        gFrameBuffer[2][i + METER_PAD_LEFT] = 0b01110000;
    }

    uint8_t x = Rssi2PX(scanInfo.rssi, 0, 121);
    for (int i = 0; i < x; ++i)
    {
        if (i % 5)
        {
            gFrameBuffer[2][i + METER_PAD_LEFT] |= 0b00000111;
        }
    }

    int dbm = Rssi2DBm(scanInfo.rssi);
    uint8_t s = DBm2S(dbm);
    sprintf(String, "S: %u", s);
    GUI_DisplaySmallest(String, 4, 25, false, true);
    sprintf(String, "%d dBm", dbm);
    GUI_DisplaySmallest(String, 28, 25, false, true);

    if (!monitorMode)
    {
        uint8_t x = Rssi2PX(settings.rssiTriggerLevel, 0, 121);
        gFrameBuffer[2][METER_PAD_LEFT + x] = 0b11111111;
    }

    const uint8_t PAD_LEFT = 4;
    const uint8_t CELL_WIDTH = 30;
    uint8_t offset = PAD_LEFT;
    uint8_t row = 4;

    for (int i = 0, idx = 1; idx <= 4; ++i, ++idx)
    {
        if (idx == 5)
        {
            row += 2;
            i = 0;
        }
        offset = PAD_LEFT + i * CELL_WIDTH;
        if (menuState == idx)
        {
            for (int j = 0; j < CELL_WIDTH; ++j)
            {
                gFrameBuffer[row][j + offset] = 0xFF;
                gFrameBuffer[row + 1][j + offset] = 0xFF;
            }
        }
        sprintf(String, "%s", registerSpecs[idx].name);
        GUI_DisplaySmallest(String, offset + 2, row * 8 + 2, false,
                            menuState != idx);

#ifdef ENABLE_FEAT_F4HWN_SPECTRUM
        if(idx == 1)
        {
            sprintf(String, "%ddB", LNAsOptions[GetRegMenuValue(idx)]);
        }
        else if(idx == 2)
        {
            sprintf(String, "%ddB", LNAOptions[GetRegMenuValue(idx)]);
        }
        else if(idx == 3)
        {
            sprintf(String, "%ddB", VGAOptions[GetRegMenuValue(idx)]);
        }
        else if(idx == 4)
        {
            sprintf(String, "%skHz", BPFOptions[(GetRegMenuValue(idx) / 0x2aaa)]);
        }
#else
        sprintf(String, "%u", GetRegMenuValue(idx));
#endif
        GUI_DisplaySmallest(String, offset + 2, (row + 1) * 8 + 1, false,
                            menuState != idx);
    }
}

static void Render()
{
    UI_DisplayClear();

    switch (currentState)
    {
    case SPECTRUM:
#ifdef ENABLE_SPECTRUM_ACTIVITY
        if (actOpen) {
            RenderActivity();
            break;
        }
#endif
        RenderSpectrum();
        break;
    case FREQ_INPUT:
        RenderFreqInput();
        break;
    case STILL:
        RenderStill();
        break;
    }

    ST7565_BlitFullScreen();
}

bool HandleUserInput()
{
    kbd.prev = kbd.current;
    kbd.current = GetKey();

    if (kbd.current != KEY_INVALID && kbd.current == kbd.prev)
    {
        if (kbd.counter < 16)
            kbd.counter++;
        else
            kbd.counter -= 3;
        SYSTEM_DelayMs(20);
    }
    else
    {
        kbd.counter = 0;
    }

#ifdef ENABLE_SPECTRUM_BAND_HOP
    if (starState && kbd.current != KEY_STAR) {  // F + * released
        if (starState == 1 && currentState == SPECTRUM)
            UpdateRssiTriggerLevel(false);  // short press: the old F + * function
        starState = 0;
    }
#endif

    if (kbd.counter == 3 || kbd.counter == 16)
    {
        switch (currentState)
        {
        case SPECTRUM:
            OnKeyDown(kbd.current);
            break;
        case FREQ_INPUT:
            OnKeyDownFreqInput(kbd.current);
            break;
        case STILL:
            OnKeyDownStill(kbd.current);
            break;
        }
    }

    return true;
}

static void Scan()
{
    if (rssiHistory[scanInfo.i] != RSSI_MAX_VALUE
#ifdef ENABLE_SCAN_RANGES
        && !IsBlacklisted(scanInfo.i)
#endif
    )
    {
        SetF(scanInfo.f);
        Measure();
        UpdateScanInfo();
    }
}

static void NextScanStep()
{
    ++peak.t;
    ++scanInfo.i;
    scanInfo.f += scanInfo.scanStep;
}

static void UpdateScan()
{
    Scan();

    if (scanInfo.i < scanInfo.measurementsCount)
    {
        NextScanStep();
        return;
    }

    if (! (scanInfo.measurementsCount >> 7)) // if (scanInfo.measurementsCount < 128)
        memset(&rssiHistory[scanInfo.measurementsCount], 0,
               sizeof(rssiHistory) - scanInfo.measurementsCount * sizeof(rssiHistory[0]));

    redrawScreen = true;
    preventKeypress = false;

#ifdef ENABLE_SPECTRUM_AUTO_LEVEL
    if (autoTriggerPending)
    {   // trigger level from the noise of this band: mean of the first sweep + 8 dB
        uint32_t sum = 0;
        uint8_t  cnt = 0;
        const uint8_t n = scanInfo.measurementsCount > 128 ? 128 : scanInfo.measurementsCount;

        autoTriggerPending = false;
        for (uint8_t i = 0; i < n; i++)
        {
            if (rssiHistory[i] && rssiHistory[i] != RSSI_MAX_VALUE)
            {
                sum += rssiHistory[i];
                cnt++;
            }
        }
        if (cnt)
            settings.rssiTriggerLevel = clamp(sum / cnt + 16, 0, RSSI_MAX_VALUE - 1);  // 0.5 dB units
        redrawStatus = true;
    }
#endif

#ifdef ENABLE_SPECTRUM_TAKE_PEAK
    UpdatePeakInfoForce();  // show this sweep's strongest signal, not one held from before
#else
    UpdatePeakInfo();
#endif
    if (IsPeakOverLevel())
    {
        ToggleRX(true);
        TuneToPeak();
#ifdef ENABLE_SPECTRUM_TAKE_PEAK
        Found(peak.f);
#endif
        return;
    }

#ifdef ENABLE_SPECTRUM_BAND_HOP
    if (hopOn) {  // nothing here: next window of the band
        uint32_t s = GetFStart() + GetBW();
        if (s < hopLo || s >= hopHi)
            s = hopLo;
        currentFreq = IsCenterMode() ? s + (GetBW() >> 1) : s;
        ResetBlacklist();
        RelaunchScan();
        return;
    }
#endif
    newScanStart = true;
}

static void UpdateStill()
{
    Measure();
    redrawScreen = true;
    preventKeypress = false;

    peak.rssi = scanInfo.rssi;
    AutoTriggerLevel();

    if (IsPeakOverLevel() || monitorMode) {
        ToggleRX(true);
#ifdef ENABLE_SPECTRUM_TAKE_PEAK
        if (IsPeakOverLevel())
            foundFreq = fMeasure;
#endif
    }
}

static void UpdateListening()
{
    preventKeypress = false;
    #ifdef ENABLE_FEAT_F4HWN_SPECTRUM
    bool tailFound = checkIfTailFound();
    if (tailFound)
    #else
    if (currentState == STILL)
    #endif
    {
        listenT = 0;
    }
    if (listenT)
    {
        listenT--;
        SYSTEM_DelayMs(1);
        return;
    }

    if (currentState == SPECTRUM)
    {
        BK4819_WriteRegister(0x43, GetBWRegValueForScan());
        Measure();
        BK4819_WriteRegister(0x43, listenBWRegValues[settings.listenBw]);
    }
    else
    {
        Measure();
    }

    peak.rssi = scanInfo.rssi;
    redrawScreen = true;

    #ifdef ENABLE_FEAT_F4HWN_SPECTRUM
        if ((IsPeakOverLevel() && !tailFound) || monitorMode)
        {
            listenT = 100;
            return;
        }
    #else
        if (IsPeakOverLevel() || monitorMode)
        {
            listenT = 1000;
            return;
        }
    #endif

    ToggleRX(false);
    ResetScanStats();
}

static void Tick()
{
#ifdef ENABLE_AM_FIX
    if (gNextTimeslice)
    {
        gNextTimeslice = false;
        if (settings.modulationType == MODULATION_AM && !lockAGC)
        {
            AM_fix_10ms(vfo); // allow AM_Fix to apply its AGC action
        }
    }
#endif

#ifdef ENABLE_SCAN_RANGES
    if (gNextTimeslice_500ms)
    {
        gNextTimeslice_500ms = false;
    #ifdef ENABLE_SPECTRUM_CLEAN_UI
        if (infoT && !--infoT)
            redrawScreen = true;
    #endif
    #ifdef ENABLE_SPECTRUM_ACTIVITY
        actTime++;
        if (actOpen)
            redrawScreen = true;  // ages tick on
    #endif

        // if a lot of steps then it takes long time
        // we don't want to wait for whole scan
        // listening has it's own timer
        if (GetStepsCount() > 128 && !isListening)
        {
            UpdatePeakInfo();
            if (IsPeakOverLevel())
            {
                ToggleRX(true);
                TuneToPeak();
#ifdef ENABLE_SPECTRUM_TAKE_PEAK
                Found(peak.f);
#endif
                return;
            }
            redrawScreen = true;
            preventKeypress = false;
        }
    }
#endif

#ifndef ENABLE_SPECTRUM_FAST_KEYS
    // Upstream reads the keys only between two full sweeps, and a press needs 3 reads
    // in a row: up/down etc. took several sweeps (seconds). With the flag they are read
    // at every measuring point (in every state, so the frequency input entered during a
    // relaunched sweep can't lock up); a key relaunches the sweep and redraws at once.
    if (!preventKeypress)
#endif
    {
        HandleUserInput();
    }
    if (newScanStart)
    {
        InitScan();
        newScanStart = false;
    }
    if (isListening && currentState != FREQ_INPUT)
    {
        UpdateListening();
    }
    else
    {
        if (currentState == SPECTRUM)
        {
            UpdateScan();
        }
        else if (currentState == STILL)
        {
            UpdateStill();
        }
    }
    if (redrawStatus || ++statuslineUpdateTimer > 4096)
    {
        RenderStatus();
        redrawStatus = false;
        statuslineUpdateTimer = 0;
    }
    if (redrawScreen)
    {
        Render();
        // For screenshot
        #ifdef ENABLE_FEAT_F4HWN_SCREENSHOT
            getScreenShot(false);
        #endif
        redrawScreen = false;
    }
}

#ifdef ENABLE_SPECTRUM_TAKE_PEAK
uint32_t SPECTRUM_TakeFoundFrequency(void)
{
    const uint32_t f = foundFreq;
    foundFreq = 0;
    return f;
}
#endif

void APP_RunSpectrum()
{
    // TX here coz it always? set to active VFO
    vfo = gEeprom.TX_VFO;
#ifdef ENABLE_FEAT_F4HWN_SPECTRUM
    LoadSettings();
#endif
#ifdef ENABLE_SPECTRUM_MONITOR_KEY
    monitorMode = false;  // each spectrum session starts with the squelch on
#endif
#ifdef ENABLE_SPECTRUM_TAKE_PEAK
    foundFreq = 0;  // nothing heard yet in this session
#endif
#ifdef ENABLE_SPECTRUM_ACTIVITY
    actOpen = false;  // the list itself is kept
#endif
#ifdef ENABLE_SPECTRUM_BAND_HOP
    hopOn = false;
#endif
#ifdef ENABLE_SPECTRUM_AUTO_LEVEL
    // open with the VFO step (it follows the band raster) and 128 points, not with
    // whatever step was saved last time (could be 0.01 kHz: a 1.3 kHz wide view)
    for (uint8_t i = 0; i < ARRAY_SIZE(scanStepValues); i++)
    {
        if (scanStepValues[i] >= gTxVfo->StepFrequency)
        {
            settings.scanStepIndex = i;
            break;
        }
    }
    settings.stepsCount = STEPS_128;
    autoTriggerPending  = true;
#endif
    // set the current frequency in the middle of the display
#ifdef ENABLE_SCAN_RANGES
    if (gScanRangeStart)
    {
        currentFreq = initialFreq = gScanRangeStart;
#ifndef ENABLE_SPECTRUM_AUTO_LEVEL
        for (uint8_t i = 0; i < ARRAY_SIZE(scanStepValues); i++)
        {
            if (scanStepValues[i] >= gTxVfo->StepFrequency)
            {
                settings.scanStepIndex = i;
                break;
            }
        }
        settings.stepsCount = STEPS_128;
#endif
        #ifdef ENABLE_FEAT_F4HWN_RESUME_STATE
            gEeprom.CURRENT_STATE = 5;
        #endif
    }
    else {
#endif
        currentFreq = initialFreq = gTxVfo->pRX->Frequency -
                                    ((GetStepsCount() / 2) * GetScanStep());
        #ifdef ENABLE_FEAT_F4HWN_RESUME_STATE
            gEeprom.CURRENT_STATE = 4;
        #endif
    }

    #ifdef ENABLE_FEAT_F4HWN_RESUME_STATE
        SETTINGS_WriteCurrentState();
    #endif

    BackupRegisters();

    isListening = true; // to turn off RX later
    redrawStatus = true;
    redrawScreen = true;
    newScanStart = true;

    ToggleRX(true), ToggleRX(false); // hack to prevent noise when squelch off
    RADIO_SetModulation(settings.modulationType = gTxVfo->Modulation);

#ifdef ENABLE_FEAT_F4HWN_SPECTRUM
    #ifdef ENABLE_SPECTRUM_AUTO_LEVEL
    // listen with the VFO's filter: AutoMd sets narrow on AIR, wide AM only adds noise
    settings.listenBw = gTxVfo->CHANNEL_BANDWIDTH == BANDWIDTH_NARROW ? BK4819_FILTER_BW_NARROW : BK4819_FILTER_BW_WIDE;
    #endif
    BK4819_SetFilterBandwidth(settings.listenBw, false);
#else
    BK4819_SetFilterBandwidth(settings.listenBw = BK4819_FILTER_BW_WIDE, false);
#endif

    RelaunchScan();

    memset(rssiHistory, 0, sizeof(rssiHistory));

    isInitialized = true;

    while (isInitialized)
    {
        Tick();
    }
}
