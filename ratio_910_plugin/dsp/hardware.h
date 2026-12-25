// Every constant that describes the original unit, in one place.
//
// [MANUAL]   taken from the manual of Eventide's own H910 plug-in
// [ESTIMATE] a plausible guess, to be replaced from the service manual
#pragma once

namespace r910::hw {

// --- Delay ---------------------------------------------------------------
inline constexpr double kDelayStepMs = 7.5;          // [MANUAL] buttons: 7.5 + 15 + 30 + 60
inline constexpr int    kMaxDelaySteps = 15;         // [MANUAL] 112.5 ms, "delay only" mode
inline constexpr double kPitchModeDelayMs = 30.0;    // [MANUAL] right two buttons, 30 ms each

// --- Pitch ---------------------------------------------------------------
inline constexpr double kMinRatio = 0.5;             // [MANUAL]
inline constexpr double kMaxRatio = 2.0;             // [MANUAL]
inline constexpr double kSpliceMs = 30.0;            // [ESTIMATE] distance of each splice jump
inline constexpr double kSpliceMarginMs = 2.0;       // [ESTIMATE] stops chatter close to unity
inline constexpr double kSpliceFadeMs = 1.0;         // [ESTIMATE] short, so the glitch stays audible

// --- Converter and filters -----------------------------------------------
inline constexpr double kBandwidthHz = 12000.0;      // [ESTIMATE] input and output low-pass
inline constexpr double kAcCouplingHz = 20.0;        // [ESTIMATE] also keeps DC out of the loop
inline constexpr int    kConverterBits = 12;         // [ESTIMATE] linear; companding is unknown

// --- Feedback ------------------------------------------------------------
inline constexpr double kMaxFeedbackGain = 1.05;     // [ESTIMATE] [MANUAL] says it passes unity

// --- Anti-feedback -------------------------------------------------------
inline constexpr double kAntiFeedbackHz = 1.0;       // [ESTIMATE] triangle
inline constexpr double kAntiFeedbackDepth = 0.02;   // [ESTIMATE] +/- ratio at full setting

// --- LC master clock -----------------------------------------------------
inline constexpr double kDriftDepth = 0.0015;        // [ESTIMATE] +/- ratio at full setting
inline constexpr double kDriftSegmentMs = 60.0;      // [ESTIMATE]

} // namespace r910::hw
