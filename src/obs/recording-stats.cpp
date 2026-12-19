// SPDX-License-Identifier: GPL-2.0-or-later
#include "recording-stats.hpp"
#include "../plugin-log.hpp"

#include <core/format.hpp>

#include <obs.hpp>

namespace msd {

namespace {

const char *sourceName(StartSource s)
{
	switch (s) {
	case StartSource::Signal:
		return "event";
	case StartSource::Detected:
		return "detected";
	case StartSource::Unknown:
		return "unknown (already recording when monitoring started)";
	case StartSource::None:
	default:
		return "none";
	}
}

} // namespace

void RecordingStats::onFrontendEvent(enum obs_frontend_event event, uint64_t nowNs)
{
	RecordingEvent e;
	e.timestampNs = nowNs;
	switch (event) {
	case OBS_FRONTEND_EVENT_RECORDING_STARTING:
		e.type = RecordingEventType::Starting;
		break;
	case OBS_FRONTEND_EVENT_RECORDING_STARTED:
		e.type = RecordingEventType::Started;
		break;
	case OBS_FRONTEND_EVENT_RECORDING_STOPPING:
		e.type = RecordingEventType::Stopping;
		break;
	case OBS_FRONTEND_EVENT_RECORDING_STOPPED:
		e.type = RecordingEventType::Stopped;
		break;
	case OBS_FRONTEND_EVENT_RECORDING_PAUSED:
		e.type = RecordingEventType::Paused;
		break;
	case OBS_FRONTEND_EVENT_RECORDING_UNPAUSED:
		e.type = RecordingEventType::Unpaused;
		break;
	default:
		return;
	}
	pending_.push_back(e);
}

void RecordingStats::sample(uint64_t nowNs)
{
	RecordingObservation o;
	o.events.swap(pending_);
	OBSOutputAutoRelease output = obs_frontend_get_recording_output();
	if (output) {
		o.exists = true;
		o.identity = output.Get();
		o.active = obs_output_active(output);
		o.paused = o.active && obs_output_paused(output);
		o.bytes = obs_output_get_total_bytes(output);
		if (o.active) {
			const char *id = obs_output_get_id(output);
			typeId_ = id ? id : "";
		}
	}
	tracker_.update(nowNs, o);

	const RecordingSnapshot s = tracker_.snapshot(nowNs);
	if (s.running && !wasRunning_) {
		msd::log(LOG_INFO, "recording: session started (%s, start %s)", typeId_.c_str(), sourceName(s.startSource));
	} else if (!s.running && wasRunning_) {
		msd::log(LOG_INFO, "recording: session ended (%s recorded, %s paused, %s written)",
			 s.durationNs.has() ? fmt::duration(s.durationNs.value()).c_str() : "unknown",
			 fmt::duration(s.pausedNs).c_str(), s.bytes.has() ? fmt::bytes(s.bytes.value()).c_str() : "unknown");
	}
	wasRunning_ = s.running;
}

} // namespace msd
