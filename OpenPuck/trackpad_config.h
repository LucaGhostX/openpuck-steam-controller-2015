#pragma once
// Trackpad tuning.
namespace TrackpadConfig {
// Left-pad diagonals: both axes must exceed the minimum and the weaker
// axis must reach this fraction of the stronger one (0.60 = ~31 degrees).
constexpr int left_diagonal_min = 6000;
constexpr float left_diagonal_ratio = 0.60f;

// Right-pad direct joystick: full radial deflection before the physical edge.
constexpr float joystick_full_radius = 0.93f;

// Physical left stick: modest per-axis outer saturation.
constexpr float left_stick_full_travel = 0.98f;

// Empirical M04-C: raw displacement per fresh SC1 report.
constexpr float filter_low = 0.113069f;
constexpr float filter_high = 0.501503f;
constexpr float filter_knee = 438.308707f;
constexpr float filter_second = 0.725652f;
constexpr float filter_gain = 1.025086f;
constexpr float edge_radius = 26000.0f;
constexpr float edge_tau_us = 30000.0f;
constexpr float edge_history_gain = 0.7f;
constexpr unsigned launch_history_capacity = 5;
constexpr float launch_min = 150.0f;
constexpr float coast_launch_gain = 5.0f / 9.0f;
constexpr unsigned coast_step_us = 5000;
constexpr float motion_threshold = 0.01f;
constexpr float output_scale = 900.0f;
constexpr float anti_deadzone = 10000.0f;
constexpr float precision_ramp_end = 32767.0f / 300.0f;
constexpr unsigned repeat_timeout_us = 32000;
// Preserve the Phase 10 cap and its reference units.
constexpr float launch_max = 450.0f;
}
