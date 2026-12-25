// Every constant that describes the original unit, in one place.
//
// [MANUAL]    stated in the H910 instruction/technical manual
// [SCHEMATIC] read or computed from the drawings in that manual
// [ESTIMATE]  not given, or not legible in the available scan
#pragma once

namespace r910::hw {

// --- Clock and converter -------------------------------------------------
inline constexpr double kSampleRate = 33488.0;       // [MANUAL] FREF, set by an LC oscillator
inline constexpr int    kConverterBits = 10;         // [MANUAL]

// --- Memory --------------------------------------------------------------
inline constexpr int kPage = 1024;                   // [MANUAL] pointer range, and one splice jump
inline constexpr int kDelayStep = 256;               // [SCHEMATIC] "7.5 ms" is really 7.64 ms
inline constexpr int kMaxDelaySteps = 15;            // [MANUAL] 112.5 ms nominal
inline constexpr int kMaxDelay2Steps = 11;           // [MANUAL] 82.5 ms nominal

// Output B replays output A from a ring in the fourth page. The manual's prose says it lags
// by 1K, but in pitch mode the "B" switch line is low, which gates address bit A9 off during
// replica cycles (HD910 sheet 2, IC-26/29) and leaves 512 words. That is also the only value
// for which B's jump arrives while the crossfade has B fully off.
inline constexpr int kReplicaWords = 512;            // [SCHEMATIC], inferred as above
inline constexpr int kFadeCounts = 1024;             // [MANUAL] B -> A -> B triangle, output clock

// --- Pitch ---------------------------------------------------------------
inline constexpr double kMinRatio = 0.5;             // [MANUAL]
inline constexpr double kMaxRatio = 2.0;             // [MANUAL]
inline constexpr double kVcoDrift = 0.0015;          // [ESTIMATE] +/- ratio at full setting
inline constexpr double kDriftSegmentMs = 60.0;      // [ESTIMATE]

// --- Anti-feedback -------------------------------------------------------
// There is no LFO. A servo holds the read clock near the write clock plus a small offset, and
// a borrow or carry out of the pointer's low four bits flips the sign of that offset.
inline constexpr int    kAntiFeedbackNibble = 16;    // [SCHEMATIC] IC-32 into IC-45
inline constexpr double kServoSensorSeconds = 0.015; // [SCHEMATIC] 10K x 1.5 uF
inline constexpr double kServoGain = 660.0;          // [ESTIMATE] 1/s, from 10K x 0.1 uF, the
                                                     // VCO slope and the monostable duty cycle
inline constexpr double kServoOffsetMin = 0.0002;    // [ESTIMATE] ratio, control at minimum
inline constexpr double kServoOffsetMax = 0.0025;    // [ESTIMATE] set for "several cents" at maximum

// --- Filters (Sallen-Key) ------------------------------------------------
// The first input section has an illegible capacitor and a trimmer. The manual trims it for
// equal level at 1 kHz and 12 kHz through the whole unit, and these values do the same. (The
// filter sits inside the compander, which doubles any deviation in dB.)
inline constexpr double kInput1Hz = 14500.0, kInput1Q = 3.74;   // [ESTIMATE], calibrated
inline constexpr double kInput2Hz = 9610.0,  kInput2Q = 0.655;  // [SCHEMATIC] 6.8K 4.7K 3n9 2n2
inline constexpr double kOutputHz = 15390.0, kOutputQ = 0.870;  // [SCHEMATIC] 18K 18K 1n 330p
inline constexpr double kOutputAmpHz = 21200.0;                 // [SCHEMATIC] 10K x 750 pF
inline constexpr double kAcCouplingHz = 5.0;                    // [ESTIMATE]

// --- Compander (dbx 303 modules) -----------------------------------------
// 2:1 / 1:2 [MANUAL]. The modules' pre- and de-emphasis is not modelled.
inline constexpr double kDetectorSeconds = 0.025;    // [ESTIMATE]
inline constexpr double kUnityRms = 0.5;             // [ESTIMATE] converter full scale = 1.0
inline constexpr double kDetectorFloor = 0.002;      // [ESTIMATE]
inline constexpr double kCompressorRail = 4.0;       // [ESTIMATE]

// --- Feedback ------------------------------------------------------------
inline constexpr double kMaxFeedbackGain = 1.05;     // [ESTIMATE] [MANUAL]: "exceeds unity"

} // namespace r910::hw
