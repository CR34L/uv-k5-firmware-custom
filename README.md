# Fork notes (CR34L)

This is a fork of [F4HWN's firmware](https://github.com/armel/uv-k5-firmware-custom) for the Quansheng UV-K5 / K5(8) / K6 (DP32G030 MCU, **not** UV-K5 V3 / UV-K1).

Changes in this fork, all behind `ENABLE_*` flags so the upstream editions build unchanged:

- **`ENABLE_NO_TX_LOCK`** – removes the F-Lock band plans and the hidden 350 MHz band switch. TX is only limited by what the BK4819 can do (band table range and chip gap). The stored EEPROM bytes are left untouched, so CHIRP and upstream firmware still read them as before. The per-channel menu item TXLock is gone too, it had nothing left to lock.
- **`ENABLE_FORK_FIXES`** – small fixes needed once features are switched off: the hidden menu cursor is looked up
  instead of hard-coded, EEPROM bits of compiled-out settings (sleep time, mic bar) are written back unchanged, and
  side-key menus show NONE for actions that are compiled out.
- **`ENABLE_LSB`** – adds LSB as a modulation (cycled after USB, stored per channel as value 3, shown as "LSB").
  The BK4819 has no real sideband selection: its "USB" demodulator passes both sidebands, so LSB uses the same chip
  setup as USB. CHIRP shows such channels as "UNSUPPORTED BY CHIRP"; upstream firmware loads them as FM.
- **`ENABLE_AUTO_MODE`** – menu `AutoMd` (default ON): in VFO mode the modulation follows a small band plan
  (10 m SSB/AM, 6 m SSB, airband AM, 2 m and 70 cm SSB, everything else FM, CB stays FM). It only switches when the
  frequency enters another band plan segment, so a manual choice inside a segment is kept. Memory channels are never
  changed. Setting stored in EEPROM 0x0F41 (unused by F4HWN and CHIRP).
  Entering an AM segment (airband, 10 m AM) also sets the narrow filter (N), leaving it sets wide (W) again; a narrow
  filter chosen by hand for FM is kept. At power on the stored mode is kept, but AM in an AM segment gets N.
- **`ENABLE_TX_FM_ANY_MODE`** – PTT also works while receiving in AM/USB/LSB: the BK4819 can only transmit FM, so the
  chip is switched to FM for TX and back to the selected mode for RX (no more "TX DISABLE" in non-FM modes). Note that
  the other station hears FM, not AM/SSB.
- **`ENABLE_BAND_NAMES`** – in VFO mode the band number ("F3") is replaced by the band the frequency is in:
  amateur bands 17m, 15m, 12m, 10m, 6m, 4m, 2m, 70cm, 23cm; 11m (CB), BOS (German public safety, 4 m and 2 m),
  BC (FM broadcast), NAV (VOR/ILS), AIR (airband), SAT (weather satellites), FRN (Freenet), SEA (marine VHF),
  MIL (military airband), TETR (TETRA), PMR (PMR446), SRD (868 MHz). Elsewhere the band number stays.
- **`ENABLE_BAND_KEY`** – F+1 in VFO mode steps through the named bands above (to the lower edge of the next band,
  wrapping from 23cm to 17m) instead of the firmware's band slots F1–F7. In channel mode F+1 still copies the channel
  to the VFO.
- **`ENABLE_BAND_SCAN`** – a frequency scan started inside a named band stays in that band and steps at its channel
  spacing (e.g. 11m 10 kHz, 2m/70cm 12.5 kHz, AIR 8.33 kHz, BC 100 kHz); at the top of the band it starts again at
  the bottom. At power on and on a change into another band (F+1, frequency entry, end of a scan) the VFO step is set to
  the band's channel spacing too, so the step shown, the arrow keys and the scan agree; a step chosen by hand stays
  until the band changes or the radio is switched off. A scan range (F + hold 5) still takes precedence; outside the named bands the scan works as upstream.
- **`ENABLE_SCAN_RESUME_SECONDS`** – menu `ScnRev`: CARRIER steps in whole seconds (1–20 s) instead of 250 ms, so
  e.g. 10 s is 10 clicks instead of 40. STOP and TIMEOUT (5 s steps) are unchanged; the stored values stay the same.
- **`ENABLE_SPECTRUM_FREQ_CENTER`** – spectrum: key 5 always opens the frequency input (an active scan range no longer
  blocks it, it is dropped), and the entered frequency becomes the center of the display instead of its left edge.
  Without `*` the first 3 digits are MHz, as in the VFO (135000 = 135.000 MHz; use `*` for 1 GHz and up: 1240*).
- **`ENABLE_SPECTRUM_DIRECT_ENTRY`** – spectrum: digits enter the center frequency directly (confirm with MENU);
  the functions moved behind F: F + digit = the digit's old function, `*` = trigger level up, F + `*` = trigger level
  down, F + F cancels. An "F" in the status line shows that F is armed.
- **`ENABLE_SPECTRUM_SDR_LABELS`** – spectrum: the frequency line shows, as on an SDR, the lower edge (left), the
  center (middle) and the upper edge (right) in every mode; the arrow-key step moved to the status line.
- **`ENABLE_SPECTRUM_FAST_KEYS`** – spectrum: keys are read at every measuring point instead of only between full
  sweeps, so up/down and the other keys react at once (upstream needed several sweeps, i.e. seconds).
- **`ENABLE_SPECTRUM_AUTO_LEVEL`** (also: the spectrum opens with the VFO's filter, narrow on AIR) – spectrum: opens with the VFO step (which follows the band raster) and 128 points
  instead of the step saved last time, and after opening or entering a frequency sets the trigger level from the noise
  of the first sweep (mean + 8 dB); `*` / F + `*` still adjust it. Holding `*` raises the trigger level, holding F
  lowers it (repeating); a short F is still the function key.
- **`ENABLE_SPECTRUM_TAKE_PEAK`** – spectrum: on EXIT the VFO takes the frequency of the last signal that crossed the
  trigger level, so PTT transmits right there (without such a signal the VFO keeps its frequency). The arrow and the
  frequency at the top show exactly that frequency (last signal heard, else the VFO), so noise doesn't move them.
- **`ENABLE_SPECTRUM_MONITOR_KEY`** – spectrum: while a signal is heard, side key 1 (below PTT) turns the squelch off and
  stays on that frequency ("M" in the status line), so pauses and weak replies are heard too; side key 1 again resumes
  the scan with unchanged settings. Without a signal side key 1 still blacklists; F + side key 1 always does.
- **`ENABLE_SPECTRUM_CLEAN_UI`** – spectrum screen tidied up: big frequency digits without trailing zeros, the
  modulation as an inverted badge, no dB range, point count, scan step or filter labels. A setting changed with F +
  digit is shown in plain text for about 2 s in the frequency line ("STEP 10.00k", "FILTER 12.5k", ...).
- **`ENABLE_SPECTRUM_PTT_TX`** – PTT in the spectrum (and in its still view) means talk: the spectrum is left, the VFO
  takes the shown frequency and the held PTT transmits right there. The upstream PTT function (still view) is F + PTT.
- **`ENABLE_SPECTRUM_ACTIVITY`** – spectrum activity list: every signal the sweep stops on is logged (up to 16
  frequencies, most recent first, with hit count and time since the last hit; kept until power off, the time runs while
  the spectrum is open). MENU opens the list while the scan goes on; UP/DOWN select, MENU centers the spectrum on the
  entry (EXIT then takes it into the VFO), PTT transmits on it, EXIT closes the list.
- **`ENABLE_NO_KEYLOCK`** – no keypad lock: holding F no longer locks, the auto lock and the menu items KeyLck and
  SetLck are gone, as is the side key action "LOCK KEYPAD"; a lock stored by older firmware is ignored.
- **`ENABLE_SPECTRUM_MOD_KEY`** – spectrum: side key 2 switches the modulation (FM → AM → USB → LSB) instead of
  toggling the backlight, which simply stays on. F + 0 still works too.
- **`ENABLE_SPECTRUM_BAND_HOP`** – spectrum band scan: F, then hold * (SCAN) switches it on or off ("2m Scan 80%" etc. in
  the status line: band name and how much of the band this round has covered). After every sweep without a signal the window moves on by its own width, as if the arrow key were pressed,
  and from the band end it wraps to the band start; a signal stops it there as usual. Works inside the named bands.
  F + * pressed briefly still lowers the trigger level.
- Build edition **`cr34l`**: `./compile-with-docker.sh cr34l` → `compiled-firmware/f4hwn.cr34l.packed.bin`.
  It drops features not needed here (FM broadcast, NOAA, alarm, RescueOps, voice, AirCopy, game, regional band
  plans, DTMF calling, power-on password, REGA, 1750 Hz tone, small bold font, auto power-off, mic bar)
  and adds the spectrum analyzer. Without Docker:

  ```sh
  make -s ENABLE_NO_TX_LOCK=1 ENABLE_FORK_FIXES=1 ENABLE_LSB=1 ENABLE_AUTO_MODE=1 ENABLE_TX_FM_ANY_MODE=1 ENABLE_BAND_NAMES=1 ENABLE_BAND_KEY=1 ENABLE_BAND_SCAN=1 ENABLE_SCAN_RESUME_SECONDS=1 ENABLE_SPECTRUM_FREQ_CENTER=1 ENABLE_SPECTRUM_DIRECT_ENTRY=1 ENABLE_SPECTRUM_SDR_LABELS=1 ENABLE_SPECTRUM_FAST_KEYS=1 ENABLE_SPECTRUM_AUTO_LEVEL=1 ENABLE_SPECTRUM_TAKE_PEAK=1 ENABLE_SPECTRUM_MONITOR_KEY=1 ENABLE_SPECTRUM_CLEAN_UI=1 ENABLE_SPECTRUM_PTT_TX=1 ENABLE_SPECTRUM_ACTIVITY=1 ENABLE_NO_KEYLOCK=1 ENABLE_SPECTRUM_MOD_KEY=1 ENABLE_SPECTRUM_BAND_HOP=1 ENABLE_FMRADIO=0 ENABLE_NOAA=0 ENABLE_ALARM=0 \
       ENABLE_FEAT_F4HWN_RESCUE_OPS=0 ENABLE_VOICE=0 ENABLE_AIRCOPY=0 ENABLE_FEAT_F4HWN_GAME=0 \
       ENABLE_FEAT_F4HWN_PMR=0 ENABLE_FEAT_F4HWN_GMRS_FRS_MURS=0 ENABLE_FEAT_F4HWN_CA=0 \
       ENABLE_DTMF_CALLING=0 ENABLE_PWRON_PASSWORD=0 ENABLE_REGA=0 ENABLE_TX1750=0 \
       ENABLE_SMALL_BOLD=0 ENABLE_FEAT_F4HWN_SLEEP=0 ENABLE_AUDIO_BAR=0 \
       ENABLE_SPECTRUM=1 ENABLE_FEAT_F4HWN_SPECTRUM=1 ENABLE_SCAN_RANGES=1 ENABLE_WIDE_RX=1 \
       ENABLE_AM_FIX=1 ENABLE_UART=1 ENABLE_VOX=1 ENABLE_FLASHLIGHT=1 ENABLE_RSSI_BAR=1 \
       ENABLE_FEAT_F4HWN_SCREENSHOT=0 EDITION_STRING=CR34L TARGET=f4hwn.cr34l
  ```

> [!CAUTION]
> Removing the TX lock does **not** make transmitting legal. You are responsible for only transmitting on frequencies you are licensed for, with appropriate power and emission. Outside 2 m / 70 cm the radio's PA delivers only milliwatts and may produce spurious emissions. Test TX on a dummy load.
>
> Back up your EEPROM (incl. calibration) with [k5prog](https://github.com/sq5bpf/k5prog) before flashing.

# Stats

![Alt](https://repobeats.axiom.co/api/embed/947813147857755cef60a960d13734044b3b2c22.svg "Repobeats analytics image")

# Open re-implementation of the Quansheng UV-K5/K6/5R v2.1.27 firmware

This repository is a fork of [Egzumer custom firmware](https://github.com/egzumer/uv-k5-firmware-custom), who was a merge of [OneOfEleven custom firmware](https://github.com/OneOfEleven/uv-k5-firmware-custom) with [fagci spectrum analizer](https://github.com/fagci/uv-k5-firmware-fagci-mod/tree/refactor) plus my few changes.

All is a cloned and customized version of DualTachyon's open firmware found [here](https://github.com/DualTachyon/uv-k5-firmware) ... a cool achievement !

> [!NOTE]
> EN - About Chirp, as many others firmwares, you need to use a dedicated driver available on [this repository](https://github.com/armel/uv-k5-chirp-driver). 
>
> _FR - A propos de Chirp, comme beaucoup d'autres firmwares, vous devez utiliser un pilote dédié disponible sur [ce dépôt](https://github.com/armel/uv-k5-chirp-driver)._

> [!WARNING]
> EN - THIS FIRMWARE HAS NO REAL BRAIN. PLEASE USE YOUR OWN. Use this firmware at your own risk (entirely). There is absolutely no guarantee that it will work in any way shape or form on your radio(s), it may even brick your radio(s), in which case, you'd need to buy another radio.
Anyway, have fun.
>
> _FR - CE FIRMWARE N'A PAS DE VÉRITABLE CERVEAU. VEUILLEZ UTILISER LE VÔTRE. Utilisez ce firmware à vos risques et périls. Il n'y a absolument aucune garantie qu'il fonctionnera d'une manière ou d'une autre sur votre (vos) radio(s), il peut même bousiller votre (vos) radio(s), dans ce cas, vous devrez acheter une autre radio. Quoi qu'il en soit, amusez-vous bien._

> [!CAUTION]
> EN - I recommend to backup your eeprom with [k5prog](https://github.com/sq5bpf/k5prog) before playing with alternative firmwares. It's a good reflex to have. 
>
> _FR - Je recommande de sauvegarder votre eeprom avec [k5prog](https://github.com/sq5bpf/k5prog) avant de jouer avec des firmwares alternatifs. C'est un bon réflexe à avoir._

# Donations

Special thanks to Jean-Cyrille F6IWW (2 times), Fabrice 14RC123, David F4BPP, Olivier 14RC206, Frédéric F4ESO, Stéphane F5LGW, Jorge Ornelas (4 times), Laurent F4AXK, Christophe Morel, Clayton W0LED, Pierre Antoine F6FWB, Jean-Claude 14FRS3306, Thierry F4GVO, Eric F1NOU, PricelessToolkit, Ady M6NYJ, Tom McGovern (4 times), Joseph Roth, Pierre-Yves Colin, Frank DJ7FG, Marcel Testaz, Brian Frobisher, Yannick F4JFO, Paolo Bussola, Dirk DL8DF, Levente Szőke (2 times), Bernard-Michel Herrera, Jérôme Saintespes, Paul Davies, RS (3 times), Johan F4WAT, Robert Wörle, Rafael Sundorf, Paul Harker, Peter Fintl, Pascal F4ICR (2 times), Mike DL2MF, Eric KI1C (2 times), Phil G0ELM, Jérôme Lambert, Meinhard Frank Günther, Eliot Vedel, Alfonso EA7KDF, Jean-François F1EVM, Robert DC1RDB, Ian KE2CHJ, Daryl VK3AWA, Roberto Brunelli, Robert Boardman, Stephen Oliver, Nicolas F4INE and William Bruno for their [donations](https://www.paypal.com/paypalme/F4HWN). That’s so kind of them. Thanks so much 🙏🏻

## Table of Contents

* [My Features](#main-features)
* [Main Features from Egzumer](#main-features-from-egzumer)
* [Manual](#manual)
* [Radio Performance](#radio-performance)
* [Compiler](#compiler)
* [Building](#building)
* [Credits](#credits)
* [Other sources of information](#other-sources-of-information)
* [License](#license)
* [Example changes/updates](#example-changesupdates)

## Main features and improvements from F4HWN:

* several firmware versions:
    * Bandscope (with spectrum analyzer made by Fagci),
    * Broadcast (with commercial FM radio support),
    * Basic (with spectrum analyzer and commercial FM radios support, but without certain functions such as Vox, Aircopy, etc.),
    * RescueOps (specifically designed for first responders: firefighters, sea rescue, mountain rescue),
    * Game (with a small breakout game),
* improve default power settings level: 
    * Low1 to Low5 (<~20mW, ~125mW, ~250mW, ~500mW, ~1W), 
    * Mid ~2W, 
    * High ~5W,
    * User (see SetPwr),
* improve S-Meter (IARU Region 1 Technical Recommendation R.1 for VHF/UHF - [read more](https://hamwaves.com/decibel/en/)),
   * S-Meter (S0/S9) Level EEPROM settings that were introduced in the Egzumer firmware are now ignored and replaced by hardcoded values to comply with the IARU Recommendation.     
* improve bandscope (Spectrum Analyser):
    * add channel name,
    * add save of some spectrum parameters,
* improve UI: 
    * menu index is always visible, even if a menu is selected,
    * s-meter new design (Classic or Tiny), 
    * MAIN ONLY screen mode, 
    * DUAL and CROSS screen mode, 
    * RX blink on VFO RX, 
    * RX LED blink, 
    * Squelch level and Monitor,
    * Step value,
    * CTCSS or DCS value,
    * KeyLock message,
    * last RX,
    * move BatTxt menu from 34/63 to 30/63 (just after BatSave menu 29/63),
    * rename BackLt to BLTime,
    * rename BltTRX to BLTxRx,
    * improve memory channel input,
    * improve keyboard frequency input,
    * add percent and gauge to Air Copy,
    * improve audio bar,
    * and more...
* new menu entries and changes:
    * add SetPwr menu to set User power (<20mW, 125mW, 250mW, 500mW, 1W, 2W or 5W),
    * add SetPTT menu to set PTT mode (Classic or OnePush),
    * add SetTOT menu to set TOT alert (Off, Sound, Visual, All),
    * add SetCtr menu to set contrast (0 to 15),
    * add SetInv menu to set screen in invert mode (Off or On),
    * add SetEOT menu to set EOT (End Of Transmission) alert (Off, Sound, Visual, All),
    * add SetMet menu to set s-meter style (Classic or Tiny),
    * add SetLck menu to set what is locked (Keys or Keys + PTT),
    * add SetGUI menu to set font size on the VFO baseline (Classic or Tiny),
    * add TXLock menu to open TX on channel,
    * add SetTmr menu to set RX and TX timers (Off or On),
    * add SetOff menu to set the delay before the transceiver goes into deep sleep (Off or 1 minute to 2 hours),
    * add SetNFM menu to set Narrow width (12.5kHz or 6.25kHz),
    * rename BatVol menu (52/63) to SysInf, which displays the firmware version in addition to the battery status,
    * improve PonMsg menu,
    * improve BackLt menu,
    * improve TxTOut menu,
    * improve ScnRev menu (CARRIER from 250ms to 20s, STOP, TIMEOUT from 5s to 2m)
    * improve KeyLck menu (OFF, delay from 15s to 10m)
    * add HAM CA F Lock band (for Canadian zone),
    * add PMR 446 F Lock band,
    * add FRS/GMRS/MURS F Lock band,
    * remove blink and SOS functionality, 
    * remove AM Fix menu (AM Fix is ENABLED by default),
    * add support of 3500mAh battery,
* improve status bar:
    * add SetPtt mode in status bar,
    * change font and bitmaps,
    * move USB icon to left of battery information,
    * add RX and TX timers,
* improve lists and scan lists options:
    * add new list 3,
    * add new list 0 (channel without list...),
    * add new scan lists options,
        * scan list 0 (all channels without list),
        * scan list 1,
        * scan list 2,
        * scan list 3,
        * scan lists [1, 2, 3],
        * scan all (all channels with or without list),
    * add scan list shortcuts,
* add resume mode on startup (scan, bandscope and broadcast FM),
* new actions:
    * RX MODE,
    * MAIN ONLY,
    * PTT, 
    * WIDE NARROW,
    * 1750Hz,
    * MUTE,
    * POWER HIGH (RescueOps),
    * REMOVE OFFSET (RescueOps),
* new key combinations:
    * add the F + UP or F + DOWN key combination to dynamically change the Squelch level,
    * add the F + F1 or F + F2 key combination to dynamically change the Step,
    * add F + 8 to quickly switch backlight between BLMin and BLMax on demand (this bypass BackLt strategy),
    * add F + 9 to return to BackLt strategy,
    * add long press on MENU, in * SCAN mode, to temporarily exclude a memory channel,
    * add short press on [0, 1, 2, 3, 4 or 5], in * SCAN mode, to dynamically change scan list.
* many fix:
    * squelch, 
    * s-meter,
    * DTMF overlaying, 
    * scan list 2 ignored, 
    * scan range limit,
    * clean display on startup,
    * no more PWM noise,
    * and more...
* enabled AIR COPY
* disabled ENABLE_DTMF_CALLING,
* disabled SCRAMBLER,
* remove 200Tx, 350Tx and 500Tx,
* unlock TX on all bands needs only to be repeat 3 times,
* code refactoring and many memory optimization,
* displays the live screen of the Quansheng K5 on your computer via a USB-to-Serial cable,
* and more...

## Main features from Egzumer:
* many of OneOfEleven mods:
   * AM fix, huge improvement in reception quality
   * long press buttons functions replicating F+ action
   * fast scanning
   * channel name editing in the menu
   * channel name + frequency display option
   * shortcut for scan-list assignment (long press `5 NOAA`)
   * scan-list toggle (long press `* Scan` while scanning)
   * configurable button function selectable from menu
   * battery percentage/voltage on status bar, selectable from menu
   * longer backlight times
   * mic bar
   * RSSI s-meter
   * more frequency steps
   * squelch more sensitive
* fagci spectrum analyzer (**F+5** to turn on)
* some other mods introduced by me:
   * SSB demodulation (adopted from fagci)
   * backlight dimming
   * battery voltage calibration from menu
   * better battery percentage calculation, selectable for 1600mAh or 2200mAh
   * more configurable button functions
   * long press MENU as another configurable button
   * better DCS/CTCSS scanning in the menu (`* SCAN` while in RX DCS/CTCSS menu item)
   * Piotr022 style s-meter
   * restore initial freq/channel when scanning stopped with EXIT, remember last found transmission with MENU button
   * reordered and renamed menu entries
   * LCD interference crash fix
   * many others...

 ## Manual

Up to date manual is available in the [Wiki section](https://github.com/armel/uv-k5-firmware-custom/wiki)

## Radio performance

Please note that the Quansheng UV-Kx radios are not professional quality transceivers, their
performance is strictly limited. The RX front end has no track-tuned band pass filtering
at all, and so are wide band/wide open to any and all signals over a large frequency range.

Using the radio in high intensity RF environments will most likely make reception anything but
easy (AM mode will suffer far more than FM ever will), the receiver simply doesn't have a
great dynamic range, which results in distorted AM audio with stronger RX'ed signals.
There is nothing more anyone can do in firmware/software to improve that, once the RX gain
adjustment I do (AM fix) reaches the hardwares limit, your AM RX audio will be all but
non-existent (just like Quansheng's firmware).
On the other hand, FM RX audio will/should be fine.

But, they are nice toys for the price, fun to play with.

## Compiler

arm-none-eabi GCC version 10.3.1 is recommended, which is the current version on Ubuntu 22.04.03 LTS.
Other versions may generate a flash file that is too big.
You can get an appropriate version from: https://developer.arm.com/downloads/-/gnu-rm

clang may be used but isn't fully supported. Resulting binaries may also be bigger.
You can get it from: https://releases.llvm.org/download.html

## Building

### Github Codespace build method

This is the least demanding option as you don't have to install enything on your computer. All you need is Github account.

1. Go to https://github.com/armel/uv-k5-firmware-custom
1. Click green `Code` button
1. Change tab from `Local` to `Codespace`
1. Click green `Create codespace on main` button

<img src="images/Code_Space_1.png" width=700 />

5. Open `Makefile`, edit build options and save changes
1. If necessary, open `compile-with-docker.sh`, edit build versions and save changes
1. Run in terminal window
    - `./compile-with-docker.sh bandscope` to compile bandscope version
    - `./compile-with-docker.sh broadcast` to compile broadcast version
    - `./compile-with-docker.sh voxless` to compile voxless version
    - `./compile-with-docker.sh all` to compile all versions 
    - `./compile-with-docker.sh custom` to compile only with Makefile build options   
1. Open folder `compiled-firmware`
1. Right click `firmware.packed.bin`
1. Click `Download`, now you should have a firmware on your computer that you can proceed to flash on your radio. You can use [online flasher](https://egzumer.github.io/uvtools)

<img src="images/Code_Space_2.png" width=700 />

### Docker build method

If you have docker installed you can use [compile-with-docker.bat](./compile-with-docker.bat) (Windows) or [compile-with-docker.sh](./compile-with-docker.sh) (Linux/Mac), the output files are created in `compiled-firmware` folder. This method gives significantly smaller binaries, I've seen differences up to 1kb, so it can fit more functionalities this way. The challenge can be (or not) installing docker itself. 

> [!TIP]
> On Linux/Mac, you may need to uncomment and customize the DOCKER_NETWORK environment variable at the beginning of the [compile-with-docker.sh](./compile-with-docker.sh) script. Note: this can introduce security risks by removing network isolation. However, if you encounter issues and are using a specific network environment (with a proxy or a firewall), this may help.

### Windows environment build method

1. Open windows command line and run:
    ```
    winget install -e -h git.git Python.Python.3.8 GnuWin32.Make
    winget install -e -h Arm.GnuArmEmbeddedToolchain -v "10 2021.10"
    ```
2. Close command line, open a new one and run:
    ```
    pip install --user --upgrade pip
    pip install crcmod
    mkdir c:\projects & cd /D c:/projects
    git clone https://github.com/armel/uv-k5-firmware-custom.git
    ```
3. From now on you can build the firmware by going to `c:\projects\uv-k5-firmware-custom` and running `win_make.bat` or by running a command line:
    ```
    cd /D c:\projects\uv-k5-firmware-custom
    win_make.bat
    ```
4. To reset the repository and pull new changes run (!!! it will delete all your changes !!!):
    ```
    cd /D c:\projects\uv-k5-firmware-custom
    git reset --hard & git clean -fd & git pull
    ```

I've left some notes in the win_make.bat file to maybe help with stuff.

## Credits

Many thanks to various people:

* [Egzumer](https://github.com/egzumer)
* [OneOfEleven](https://github.com/OneOfEleven)
* [DualTachyon](https://github.com/DualTachyon)
* [Mikhail](https://github.com/fagci)
* [Andrej](https://github.com/Tunas1337)
* [Manuel](https://github.com/manujedi)
* @wagner
* @Lohtse Shar
* [@Matoz](https://github.com/spm81)
* @Davide
* @Ismo OH2FTG
* [OneOfEleven](https://github.com/OneOfEleven)
* @d1ced95
* and others I forget

## Other sources of information

[ludwich66 - Quansheng UV-K5 Wiki](https://github.com/ludwich66/Quansheng_UV-K5_Wiki/wiki)<br>
[amnemonic - tools and sources of information](https://github.com/amnemonic/Quansheng_UV-K5_Firmware)

## License

Copyright 2023 Dual Tachyon
https://github.com/DualTachyon

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.

## Example changes/updates

Here are a few photos.

|![Main Only and Dual RX Respond](https://github.com/armel/uv-k5-firmware-custom-feat-F4HWN/blob/main/photos/IMG_3291.png)|
|:--:|
| Main Only and Dual RX Respond |


|![Main Only and Dual RX Respond (invert mode)](https://github.com/armel/uv-k5-firmware-custom-feat-F4HWN/blob/main/photos/IMG_3290.png)|
|:--:|
| Main Only and Dual RX Respond (invert mode) |


|![Some new menu entries](https://github.com/armel/uv-k5-firmware-custom-feat-F4HWN/blob/main/photos/IMG_3292.png)|
|:--:|
| Some new menu entries |


|![Main Only and Spectrum Analyzer](https://github.com/armel/uv-k5-firmware-custom-feat-F4HWN/blob/main/photos/IMG_3293.png)|
|:--:|
| Main Only and Spectrum Analyzer |
