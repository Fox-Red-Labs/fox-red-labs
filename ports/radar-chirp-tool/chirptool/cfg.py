# SPDX-License-Identifier: BSD-3-Clause
"""Parser and field table for the demo CLI commands that set the chirp and the frame.

Source tags used in every field definition (full list in SOURCES):
  S1  mmw_cli.c    (mmWave L SDK 05.05.04.02, examples/mmw_demo/motion_and_presence_detection/source/mmw_cli.c)
  S2  dfp_sensor.h (same SDK, firmware/mmwave_dfp/common/dfp_sensor.h: the front-end structures and their documented ranges)
  S3  dpc.c        (same SDK, examples/mmw_demo/motion_and_presence_detection/source/dpc/dpc.c)
  T1  SWRA553A     Programming Chirp Parameters in TI Radar Devices, rev. Feb 2020
  T2  SWRA754      xWRL6432 Low Power Radar - Power Optimization Techniques, Apr 2023
  L1  docs/research/radar-demos-ti-side-2026-11-03.md section 3 (this repo; quotes TI's OOB demo page for the 05.04 trackingCfg form)
"""

SOURCES = {
    "S1": "mmWave L SDK 05.05.04.02, examples/mmw_demo/motion_and_presence_detection/source/mmw_cli.c",
    "S2": "mmWave L SDK 05.05.04.02, firmware/mmwave_dfp/common/dfp_sensor.h (documented field ranges)",
    "S3": "mmWave L SDK 05.05.04.02, examples/mmw_demo/motion_and_presence_detection/source/dpc/dpc.c",
    "T1": "TI SWRA553A, Programming Chirp Parameters in TI Radar Devices (Feb 2020)",
    "T2": "TI SWRA754, xWRL6432 Low Power Radar - Power Optimization Techniques (Apr 2023)",
    "L1": "this repo, docs/research/radar-demos-ti-side-2026-11-03.md section 3 (quotes TI's OOB demo page)",
}


class Field:
    def __init__(self, name, unit, meaning, lo=None, hi=None, source="", integer=True, choices=None):
        self.name, self.unit, self.meaning = name, unit, meaning
        self.lo, self.hi, self.source = lo, hi, source
        self.integer, self.choices = integer, choices


F = Field
FIELDS = {
    "channelCfg": [
        F("rxChannelEn", "bit mask", "receivers on: bit0 RX0, bit1 RX1, bit2 RX2 (the device has 3)", 0, 7, "S1 CLI_MMWaveChannelCfg; S2 channel mask"),
        F("txChannelEn", "bit mask", "transmitters on: bit0 TX0, bit1 TX1 (the device has 2)", 0, 3, "S1 CLI_MMWaveChannelCfg; S2 h_ChirpTxEnSel 0..3"),
        F("miscCtrl", "-", "miscellaneous channel control, not used by the arithmetic", None, None, "S1 CLI_MMWaveChannelCfg"),
    ],
    "chirpComnCfg": [
        F("digOutputSampRate", "decimator", "ADC sample rate = 100 MHz / this value", 8, 100, "S2 c_DigOutputSampRate (8..100); S1 CLI_MMWaveChirpCommonCfg"),
        F("digOutputBitsSel", "code", "ADC output bits: 0..4 = 12 bits (4..0 LSB rounded), 5 = 16 bits", 0, 5, "S2 c_DigOutputBitsSel"),
        F("dfeFirSel", "code", "final filter: 0 long (IF visible to 0.45 fs), 1 short (0.40 fs)", 0, 1, "S2 c_DfeFirSel"),
        F("numAdcSamples", "samples", "ADC samples per chirp per receiver (demo accepts 2..1024)", 2, 1024, "S1 CLI_MMWaveChirpCommonCfg (2..1024); S2 h_NumOfAdcSamples (front end allows 2048)"),
        F("chirpTxMimoPatSel", "code", "TX pattern: 0 off, 1 TDM 2-TX, 4 BPM 2-TX (the demo refuses other values)", None, None, "S2 c_ChirpTxMimoPatSel; S1 CLI_MMWaveChirpCommonCfg", choices=(0, 1, 4)),
        F("rampEndTime", "us", "ramp (TX on) length of every chirp", 0.1, 6553.5, "S1 (x10, 0.1 us LSB); S2 h_ChirpRampEndTime 1..65535 LSB", integer=False),
        F("rxHpfSel", "code", "receive high-pass corner: 0 175 kHz, 1 350, 2 700, 3 1400 kHz", 0, 3, "S2 c_ChirpRxHpfSel (struct text says 0..3; the macro list shows a 5th entry)"),
    ],
    "chirpTimingCfg": [
        F("chirpIdleTime", "us", "gap between the end of one ramp and the start of the next", 0.1, 6553.5, "S1 (x10); S2 h_ChirpIdleTime", integer=False),
        F("adcSkipSamples", "samples", "ADC samples skipped after the ramp starts (ADC start delay = this / sample rate)", 0, 63, "S2 h_ChirpAdcStartTime bits 15:10 (0..63); S1 (<<10)"),
        F("txStartTime", "us", "TX start relative to the ramp knee (20 ns steps); recommended within +-3 us", -655.34, 655.34, "S2 xh_ChirpTxStartTime; S1 (x50)", integer=False),
        F("freqSlope", "MHz/us", "ramp slope", -399.0, 399.0, "S2 xh_ChirpRfFreqSlope (+-13972 x 28.61 kHz/us)", integer=False),
        F("startFreq", "GHz", "ramp start frequency (60 GHz parts: 57 to 64; 77 GHz parts: 76 to 81)", 57.0, 81.0, "S2 w_ChirpRfFreqStart", integer=False),
    ],
    "frameCfg": [
        F("chirpsPerBurst", "chirps", "chirps in one burst", 1, 65535, "S2 h_NumOfChirpsInBurst; S1 CLI_MMWaveFrameCfg"),
        F("chirpsAccum", "chirps", "chirps averaged on chip before output: 0 off, or 2..64", 0, 64, "S2 c_NumOfChirpsAccum", ),
        F("burstPeriod", "us", "start of one burst to the start of the next", 1.0, 1677721.5, "S1 (x10); S2 w_BurstPeriodicity 10..16777215 LSB of 0.1 us", integer=False),
        F("burstsPerFrame", "bursts", "bursts in one frame (Doppler samples in burst mode)", 1, 4096, "S2 h_NumOfBurstsInFrame"),
        F("framePeriod", "ms", "start of one frame to the start of the next", 0.0, None, "S2 w_FramePeriodicity (XTAL cycles, min 100); S1 (ms x 40 MHz)", integer=False),
        F("numFrames", "frames", "frames to run; 0 = until stopped", 0, 65535, "S2 h_NumOfFrames"),
    ],
    "sigProcChainCfg": [
        F("azimuthFftSize", "points", "angle FFT size, azimuth", 1, None, "S1 CLI_MMWaveSigProcChainCfg"),
        F("elevationFftSize", "points", "angle FFT size, elevation", 1, None, "S1 CLI_MMWaveSigProcChainCfg"),
        F("motDetMode", "code", "motion detection: 1 major, 2 minor, 3 both", 1, 3, "S1 CLI_MMWaveSigProcChainCfg"),
        F("coherentDoppler", "code", "coherent Doppler processing option", None, None, "S1 CLI_MMWaveSigProcChainCfg"),
        F("numFrmPerMinorMotProc", "frames", "frames per minor-motion processing", None, None, "S1 CLI_MMWaveSigProcChainCfg"),
        F("numMinorMotionChirpsPerFrame", "chirps", "minor-motion chirps per frame", None, None, "S1 CLI_MMWaveSigProcChainCfg"),
        F("forceMinorMotionVelocityToZero", "flag", "report minor-motion velocity as zero", 0, 1, "S1 CLI_MMWaveSigProcChainCfg"),
        F("minorMotionVelocityInclusionThr", "-", "minor-motion velocity inclusion threshold", None, None, "S1 CLI_MMWaveSigProcChainCfg", integer=False),
        F("dopElevDimReductOrder", "code", "Doppler/elevation dimension reduction order (optional)", None, None, "S1 CLI_MMWaveSigProcChainCfg"),
    ],
    "rangeSelCfg": [
        F("minRange", "m", "closest range the demo reports", 0.0, None, "S1 CLI_MMWaveRangeSelCfg", integer=False),
        F("maxRange", "m", "farthest range the demo reports", 0.0, None, "S1 CLI_MMWaveRangeSelCfg", integer=False),
    ],
    "aoaFovCfg": [
        F("minAzimuth", "deg", "azimuth field of view, low edge", -90, 90, "S1 CLI_MMWaveAoaCfg"),
        F("maxAzimuth", "deg", "azimuth field of view, high edge", -90, 90, "S1 CLI_MMWaveAoaCfg"),
        F("minElevation", "deg", "elevation field of view, low edge", -90, 90, "S1 CLI_MMWaveAoaCfg"),
        F("maxElevation", "deg", "elevation field of view, high edge", -90, 90, "S1 CLI_MMWaveAoaCfg"),
    ],
    "lowPowerCfg": [
        F("lowPowerMode", "flag", "1 lets the device sleep between chirps and frames (the interchirp idle minimum then is 6 us)", 0, 1, "S1 CLI_MMWaveLowPwrModeEnable; T2 section 1 idle table"),
    ],
}
# antGeometryCfg and trackingCfg have variable length and are decoded in calc.py.
KNOWN_NOT_INTERPRETED = (
    "cfarCfg", "clutterRemoval", "compRangeBiasAndRxChanPhase", "adcDataSource", "adcLogging", "factoryCalibCfg",
    "guiMonitor", "boundaryBox", "staticBoundaryBox", "presenceBoundaryBox", "sensorPosition", "gatingParam",
    "stateParam", "allocationParam", "maxAcceleration", "mpdBoundaryBox", "minorStateCfg", "majorStateCfg",
    "clusterCfg", "rangeSNRCompensation", "microDopplerCfg", "classifierCfg", "baudRate", "sensorStart", "sensorStop",
)


class Line:
    def __init__(self, no, cmd, args, text):
        self.no, self.cmd, self.args, self.text = no, cmd, args, text


def parse_text(text):
    """Return the list of Line objects; '%' starts a comment (TI cfg convention, S1 CLI parser)."""
    out = []
    for no, raw in enumerate(text.splitlines(), 1):
        s = raw.split("%", 1)[0].strip()
        if not s:
            continue
        t = s.split()
        out.append(Line(no, t[0], t[1:], s))
    return out


def parse_file(path):
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        return parse_text(f.read())


def _num(tok):
    try:
        return int(tok, 0)
    except ValueError:
        try:
            return float(tok)
        except ValueError:
            return None


def decode(line):
    """Return (list of (Field, value) pairs, list of problems) for one chirp/frame command."""
    spec = FIELDS.get(line.cmd)
    if spec is None:
        return None, []
    problems = []
    n_min = sum(1 for f in spec if "optional" not in f.meaning)
    if len(line.args) < n_min or len(line.args) > len(spec):
        problems.append("line %d: %s takes %d to %d values, this has %d (S1 argc check)" % (line.no, line.cmd, n_min, len(spec), len(line.args)))
    pairs = []
    for f, tok in zip(spec, line.args):
        v = _num(tok)
        if v is None:
            problems.append("line %d: %s.%s: '%s' is not a number" % (line.no, line.cmd, f.name, tok))
            continue
        if f.integer and isinstance(v, float):
            problems.append("line %d: %s.%s: %s is not a whole number (the demo reads it with atoi, S1)" % (line.no, line.cmd, f.name, tok))
        if f.choices is not None and v not in f.choices:
            problems.append("line %d: %s.%s = %s is outside the accepted set %s [%s]" % (line.no, line.cmd, f.name, tok, list(f.choices), f.source))
        if f.lo is not None and v < f.lo or f.hi is not None and v > f.hi:
            problems.append("line %d: %s.%s = %s is outside %s..%s %s [%s]" % (line.no, line.cmd, f.name, tok, f.lo, f.hi, f.unit, f.source))
        pairs.append((f, v))
    return pairs, problems
