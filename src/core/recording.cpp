// SPDX-License-Identifier: GPL-2.0-or-later
#include "recording.hpp"

namespace msd {

Health recordingHealth(RecordingState state)
{
	switch (state) {
	case RecordingState::Recording:
		return Health::Good;
	case RecordingState::Starting:
	case RecordingState::Paused:
	case RecordingState::Stopping:
		return Health::Warning;
	case RecordingState::Inactive:
	default:
		return Health::Inactive;
	}
}

Metric<uint64_t> diskFullIn(const Metric<uint64_t> &freeBytes, const RecordingSnapshot &recording)
{
	if (!recording.running)
		return Metric<uint64_t>::na(Unavailable::NotActive);
	if (!recording.estimateKbps.has())
		return Metric<uint64_t>::na(Unavailable::NotMeasured);
	if (!freeBytes.has())
		return Metric<uint64_t>::na(freeBytes.reason());
	const double bytesPerSec = recording.estimateKbps.value() * 1000.0 / 8.0;
	if (!(bytesPerSec > 0.0))
		return Metric<uint64_t>::na(Unavailable::NotMeasured);
	return Metric<uint64_t>::of((uint64_t)((double)freeBytes.value() / bytesPerSec));
}

// ---------------------------------------------------------------------------
void RecordingTracker::beginSession(uint64_t startNs, StartSource source)
{
	running_ = true;
	hasSession_ = true;
	startPending_ = false;
	startSource_ = source;
	startNs_ = startNs;
	endNs_ = 0;
	pausedNs_ = 0;
	inPause_ = false;
	pauseStartNs_ = 0;
	inactivePolls_ = 0;
	counter_.reset();
	sessionBytes_ = 0;
	haveBytes_ = false;
	meter_.reset();
	window_.clear();
	state_ = RecordingState::Recording;
}

void RecordingTracker::endSession(uint64_t endNs)
{
	if (inPause_)
		endPause(endNs);
	running_ = false;
	startPending_ = false;
	endNs_ = endNs < startNs_ ? startNs_ : endNs;
	inactivePolls_ = 0;
	meter_.reset();
	window_.clear();
	state_ = RecordingState::Inactive;
}

void RecordingTracker::beginPause(uint64_t ns)
{
	if (inPause_)
		return;
	inPause_ = true;
	pauseStartNs_ = ns < startNs_ ? startNs_ : ns;
}

void RecordingTracker::endPause(uint64_t ns)
{
	if (!inPause_)
		return;
	if (ns > pauseStartNs_)
		pausedNs_ += ns - pauseStartNs_;
	inPause_ = false;
}

uint64_t RecordingTracker::pausedTotal(uint64_t nowNs) const
{
	uint64_t paused = pausedNs_;
	if (inPause_) {
		const uint64_t end = running_ ? nowNs : endNs_;
		if (end > pauseStartNs_)
			paused += end - pauseStartNs_;
	}
	return paused;
}

uint64_t RecordingTracker::recordedNs(uint64_t nowNs) const
{
	if (!hasSession_)
		return 0;
	const uint64_t end = running_ ? nowNs : endNs_;
	const uint64_t total = end > startNs_ ? end - startNs_ : 0;
	const uint64_t paused = pausedTotal(nowNs);
	return total > paused ? total - paused : 0;
}

void RecordingTracker::addBytes(uint64_t nowNs, uint64_t raw)
{
	// The counter is folded like a stream's: a decrease (another output object,
	// or a muxer that restarts its count) never makes the session total shrink.
	sessionBytes_ = counter_.update(raw);
	haveBytes_ = true;
	meter_.addSample(nowNs, sessionBytes_);

	// The estimate window lives on the recorded-time axis: paused samples are
	// left out, so a pause neither lowers the average nor stretches the window.
	if (inPause_)
		return;
	const uint64_t rec = recordedNs(nowNs);
	if (!window_.empty()) {
		if (rec <= window_.back().recordedNs)
			return;
		if (sessionBytes_ < window_.back().bytes)
			window_.clear();
	}
	window_.push_back({rec, sessionBytes_});
	// Keep the newest point at or before (newest - window) as the anchor.
	while (window_.size() > 2 && rec - window_[1].recordedNs >= kEstimateWindowNs)
		window_.pop_front();
}

Metric<double> RecordingTracker::estimate() const
{
	if (window_.size() < 2)
		return Metric<double>::na(Unavailable::NotMeasured);
	const Point &first = window_.front();
	const Point &last = window_.back();
	const uint64_t span = last.recordedNs - first.recordedNs;
	if (span < kEstimateWindowNs)
		return Metric<double>::na(Unavailable::NotMeasured);
	const long double bits = (long double)(last.bytes - first.bytes) * 8.0L;
	const long double seconds = (long double)span / 1'000'000'000.0L;
	return Metric<double>::of((double)(bits / seconds / 1000.0L));
}

void RecordingTracker::apply(const RecordingEvent &e)
{
	const uint64_t ns = e.timestampNs;
	switch (e.type) {
	case RecordingEventType::Starting:
		awaitInactive_ = false;
		if (!running_) {
			startPending_ = true;
			requestNs_ = ns;
			state_ = RecordingState::Starting;
		}
		break;
	case RecordingEventType::Started:
		awaitInactive_ = false;
		if (!running_) {
			beginSession(ns, StartSource::Signal);
		} else if (startSource_ != StartSource::Signal) {
			// Found by polling a moment before the event arrived: the event
			// time is the exact one.
			startNs_ = ns;
			startSource_ = StartSource::Signal;
		}
		startPending_ = false;
		if (state_ != RecordingState::Stopping)
			state_ = inPause_ ? RecordingState::Paused : RecordingState::Recording;
		break;
	case RecordingEventType::Paused:
		if (running_) {
			beginPause(ns);
			if (state_ != RecordingState::Stopping)
				state_ = RecordingState::Paused;
		}
		break;
	case RecordingEventType::Unpaused:
		if (running_) {
			endPause(ns);
			if (state_ == RecordingState::Paused)
				state_ = RecordingState::Recording;
		}
		break;
	case RecordingEventType::Stopping:
		if (running_)
			state_ = RecordingState::Stopping;
		break;
	case RecordingEventType::Stopped:
		if (running_) {
			endSession(ns);
			awaitInactive_ = true;
		} else if (startPending_) {
			// The start failed: the previous recording's values stay.
			startPending_ = false;
			state_ = RecordingState::Inactive;
		}
		break;
	}
}

void RecordingTracker::update(uint64_t nowNs, const RecordingObservation &obs)
{
	for (const RecordingEvent &e : obs.events)
		apply(e);

	if (obs.identity != identity_) {
		// Another output object (OBS recreates it when output settings
		// change): its byte counter starts over, so restart the rate meters.
		identity_ = obs.identity;
		meter_.reset();
		window_.clear();
	}

	if (obs.exists && obs.active) {
		inactivePolls_ = 0;
		if (!running_ && !awaitInactive_)
			beginSession(nowNs, firstUpdate_ ? StartSource::Unknown : StartSource::Detected);
		if (running_) {
			// Events give exact pause times; this only catches a missed one.
			if (obs.paused && !inPause_)
				beginPause(nowNs);
			else if (!obs.paused && inPause_)
				endPause(nowNs);
			if (state_ != RecordingState::Stopping)
				state_ = inPause_ ? RecordingState::Paused : RecordingState::Recording;
			addBytes(nowNs, obs.bytes);
		}
	} else {
		awaitInactive_ = false;
		if (running_) {
			if (++inactivePolls_ >= kInactivePollsToEnd)
				endSession(nowNs);
		} else if (startPending_ && nowNs - requestNs_ >= kStartTimeoutNs) {
			startPending_ = false;
			state_ = RecordingState::Inactive;
		}
	}
	firstUpdate_ = false;
}

RecordingSnapshot RecordingTracker::snapshot(uint64_t nowNs) const
{
	RecordingSnapshot s;
	s.state = state_;
	s.health = recordingHealth(state_);
	s.hasSession = hasSession_;
	s.running = running_;
	if (!hasSession_) {
		s.bytes = Metric<uint64_t>::na(Unavailable::NotActive);
		s.kbps = Metric<double>::na(Unavailable::NotActive);
		s.avgKbps = Metric<double>::na(Unavailable::NotActive);
		s.durationNs = Metric<uint64_t>::na(Unavailable::NotActive);
		s.estimateKbps = Metric<double>::na(Unavailable::NotActive);
		return s;
	}
	s.startSource = startSource_;
	s.bytes = haveBytes_ ? Metric<uint64_t>::of(sessionBytes_) : Metric<uint64_t>::na(Unavailable::NotMeasured);
	s.kbps = running_ ? meter_.currentKbps() : Metric<double>::na(Unavailable::NotActive);
	s.pausedNs = pausedTotal(nowNs);
	if (startSource_ == StartSource::Unknown) {
		s.durationNs = Metric<uint64_t>::na(Unavailable::Unknown);
		s.avgKbps = Metric<double>::na(Unavailable::Unknown);
	} else {
		const uint64_t rec = recordedNs(nowNs);
		s.durationNs = Metric<uint64_t>::of(rec);
		s.avgKbps = haveBytes_ ? averageKbps(sessionBytes_, rec) : Metric<double>::na(Unavailable::NotMeasured);
	}
	s.estimateKbps = running_ ? estimate() : Metric<double>::na(Unavailable::NotActive);
	return s;
}

} // namespace msd
