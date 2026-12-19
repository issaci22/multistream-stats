// SPDX-License-Identifier: GPL-2.0-or-later
//
// OBS's own recording output (1.2.0), read with the same public calls as the
// native Stats dock's "Recording" row (OBSBasicStats::OutputLabels::Update):
// obs_frontend_get_recording_output, obs_output_active, obs_output_get_total_bytes,
// plus obs_output_paused and the frontend RECORDING_* events.
//
// Every recording output type of OBS 33.0.1 implements get_total_bytes
// (ffmpeg_muxer, mp4_output / mov_output for Hybrid MP4/MOV, ffmpeg_output),
// so the data and bitrate values are real measurements for every format.
//
// UI thread only (frontend events and the statistics timer both run there).
// Holds no libobs references between ticks: the strong reference from
// obs_frontend_get_recording_output is released within sample().
#pragma once

#include <core/recording.hpp>

#include <obs-frontend-api.h>

#include <string>
#include <vector>

namespace msd {

class RecordingStats {
public:
	// Queues RECORDING_* events with their timestamp; others are ignored.
	void onFrontendEvent(enum obs_frontend_event event, uint64_t nowNs);
	// Once per statistics tick (also while the dock is hidden).
	void sample(uint64_t nowNs);
	RecordingSnapshot snapshot(uint64_t nowNs) const { return tracker_.snapshot(nowNs); }

private:
	RecordingTracker tracker_;
	std::vector<RecordingEvent> pending_;
	bool wasRunning_ = false;
	std::string typeId_;
};

} // namespace msd
