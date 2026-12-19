// SPDX-License-Identifier: GPL-2.0-or-later
//
// OBS's own recording output (1.2.0): what the native Stats dock shows in its
// "Recording" row (status, total data output, bitrate) plus the recorded
// duration, a Paused state, and the input of "Disk full in (approx.)".
//
// Pure C++, unit-tested. The adapter (obs/recording-stats.cpp) turns the
// frontend's recording output into one RecordingObservation per statistics
// tick (1 s), together with the frontend recording events since the last tick.
//
// Sources, most exact first:
//   * frontend events (RECORDING_STARTING / STARTED / STOPPING / STOPPED /
//     PAUSED / UNPAUSED), timestamped when OBS emits them: exact start, stop
//     and pause times;
//   * polling (obs_output_active / obs_output_paused) catches anything an event
//     did not report. A recording found running on the very first poll was
//     already running when monitoring began: its start is Unknown, so its
//     duration is N/A (never a made-up value).
// After a STOPPED event, an output that still reports active (libobs clears
// "active" a moment after the stop) does not start a new session; the output
// must be seen inactive, or a new STARTING/STARTED must arrive, first.
//
// A session begins when the recording is really running (STARTED or the first
// active poll), not at STARTING: a start that fails keeps the previous
// recording's values ("last recording") instead of replacing them with N/A.
//
// The recorded duration and the 30 s estimate exclude paused time.
#pragma once

#include "bitrate-meter.hpp"
#include "snapshot.hpp"

#include <cstdint>
#include <deque>
#include <vector>

namespace msd {

enum class RecordingEventType { Starting, Started, Stopping, Stopped, Paused, Unpaused };

struct RecordingEvent {
	RecordingEventType type = RecordingEventType::Started;
	uint64_t timestampNs = 0;
};

struct RecordingObservation {
	bool exists = false;            // the frontend recording output object exists
	const void *identity = nullptr; // compared only, never dereferenced
	bool active = false;            // obs_output_active
	bool paused = false;            // obs_output_paused
	uint64_t bytes = 0;             // obs_output_get_total_bytes
	std::vector<RecordingEvent> events; // since the previous observation, oldest first
};

class RecordingTracker {
public:
	// The native dock averages the recording bitrate over 30 s for its
	// "Disk full in" estimate; this is a rolling window of the same length.
	static constexpr uint64_t kEstimateWindowNs = 30'000'000'000ULL;
	// Without a STOPPED event, a session ends after this many inactive polls.
	static constexpr int kInactivePollsToEnd = 2;
	// A STARTING that is never followed by a running output is dropped after this.
	static constexpr uint64_t kStartTimeoutNs = 30'000'000'000ULL;

	void update(uint64_t nowNs, const RecordingObservation &obs);
	RecordingSnapshot snapshot(uint64_t nowNs) const;

private:
	void apply(const RecordingEvent &e);
	void beginSession(uint64_t startNs, StartSource source);
	void endSession(uint64_t endNs);
	void beginPause(uint64_t ns);
	void endPause(uint64_t ns);
	void addBytes(uint64_t nowNs, uint64_t raw);
	uint64_t pausedTotal(uint64_t nowNs) const;
	uint64_t recordedNs(uint64_t nowNs) const; // unpaused time since the start
	Metric<double> estimate() const;

	bool firstUpdate_ = true;
	RecordingState state_ = RecordingState::Inactive;
	bool running_ = false;
	bool hasSession_ = false;
	bool startPending_ = false;  // STARTING seen, not running yet
	bool awaitInactive_ = false; // STOPPED seen: ignore "active" until seen inactive
	uint64_t requestNs_ = 0;     // STARTING time (start timeout)
	StartSource startSource_ = StartSource::None;
	uint64_t startNs_ = 0;
	uint64_t endNs_ = 0;
	uint64_t pausedNs_ = 0; // completed pauses
	bool inPause_ = false;
	uint64_t pauseStartNs_ = 0;
	int inactivePolls_ = 0;
	const void *identity_ = nullptr;

	CounterAccumulator counter_;
	uint64_t sessionBytes_ = 0;
	bool haveBytes_ = false;
	BitrateMeter meter_;
	struct Point {
		uint64_t recordedNs;
		uint64_t bytes;
	};
	std::deque<Point> window_; // samples on the recorded-time axis (no paused samples)
};

// Native "Disk full in (approx.)": free space divided by the recording's
// 30 s average bitrate. N/A (NotActive) while not recording, N/A (NotMeasured)
// until 30 s have been recorded ("Calculating" in the dock).
Metric<uint64_t> diskFullIn(const Metric<uint64_t> &freeBytes, const RecordingSnapshot &recording);

// Recording -> Good; Starting / Paused / Stopping -> Warning; Inactive -> Inactive.
Health recordingHealth(RecordingState state);

} // namespace msd
