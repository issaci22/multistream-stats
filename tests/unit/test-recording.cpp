// SPDX-License-Identifier: GPL-2.0-or-later
#include <doctest.h>

#include "test-helpers.hpp"

#include <core/format.hpp>
#include <core/recording.hpp>
#include <core/status-model.hpp>

#include <cstdint>

using namespace msd;
using msdtest::Clock;
using msdtest::kSec;

namespace {

// A simulated frontend recording output, sampled once per "tick".
struct FakeRecording {
	int object = 1; // identity
	bool exists = true;
	bool active = false;
	bool paused = false;
	uint64_t bytes = 0;
	std::vector<RecordingEvent> pending;

	void event(RecordingEventType t, uint64_t ns) { pending.push_back({t, ns}); }

	RecordingObservation observe()
	{
		RecordingObservation o;
		o.exists = exists;
		o.identity = exists ? reinterpret_cast<const void *>((uintptr_t)object) : nullptr;
		o.active = exists && active;
		o.paused = o.active && paused;
		o.bytes = bytes;
		o.events.swap(pending);
		return o;
	}
};

constexpr uint64_t kMB = 1'000'000ULL;

// One tick per second while recording at `bytesPerSec` (unless paused).
void record(RecordingTracker &t, FakeRecording &r, Clock &c, int seconds, uint64_t bytesPerSec)
{
	for (int i = 0; i < seconds; ++i) {
		c.advance(1.0);
		if (r.active && !r.paused)
			r.bytes += bytesPerSec;
		t.update(c.now, r.observe());
	}
}

// Starting + Started events, then the output runs.
void startByEvents(RecordingTracker &t, FakeRecording &r, Clock &c)
{
	r.event(RecordingEventType::Starting, c.now);
	r.event(RecordingEventType::Started, c.now + kSec / 2);
	r.active = true;
	r.bytes = 0;
	c.advance(1.0);
	t.update(c.now, r.observe());
}

} // namespace

TEST_CASE("recording: idle has no values and never a 0")
{
	RecordingTracker t;
	FakeRecording r;
	Clock c;
	t.update(c.now, r.observe());
	const RecordingSnapshot s = t.snapshot(c.now);
	CHECK(s.state == RecordingState::Inactive);
	CHECK(s.health == Health::Inactive);
	CHECK_FALSE(s.hasSession);
	CHECK_FALSE(s.running);
	CHECK(s.bytes.reason() == Unavailable::NotActive);
	CHECK(s.kbps.reason() == Unavailable::NotActive);
	CHECK(s.durationNs.reason() == Unavailable::NotActive);
	CHECK(diskFullIn(Metric<uint64_t>::of(100 * kMB), s).reason() == Unavailable::NotActive);
}

TEST_CASE("recording: started by events -> exact start, bytes and bitrate")
{
	RecordingTracker t;
	FakeRecording r;
	Clock c;
	t.update(c.now, r.observe()); // monitoring starts while idle
	const uint64_t startedAt = c.now + kSec / 2;
	startByEvents(t, r, c);
	record(t, r, c, 10, 1 * kMB);

	const RecordingSnapshot s = t.snapshot(c.now);
	CHECK(s.state == RecordingState::Recording);
	CHECK(s.health == Health::Good);
	CHECK(s.running);
	CHECK(s.startSource == StartSource::Signal);
	REQUIRE(s.durationNs.has());
	CHECK(s.durationNs.value() == c.now - startedAt);
	REQUIRE(s.bytes.has());
	CHECK(s.bytes.value() == 10 * kMB);
	REQUIRE(s.kbps.has());
	CHECK(s.kbps.value() == doctest::Approx(8000.0)); // 1 MB/s
	REQUIRE(s.avgKbps.has());
	// The estimate needs 30 s of recording: "Calculating".
	CHECK(s.estimateKbps.reason() == Unavailable::NotMeasured);
	CHECK(diskFullIn(Metric<uint64_t>::of(100 * kMB), s).reason() == Unavailable::NotMeasured);
}

TEST_CASE("recording: starting shows Starting without discarding the last recording")
{
	RecordingTracker t;
	FakeRecording r;
	Clock c;
	t.update(c.now, r.observe());
	startByEvents(t, r, c);
	record(t, r, c, 5, 1 * kMB);
	r.event(RecordingEventType::Stopped, c.now);
	r.active = false;
	c.advance(1.0);
	t.update(c.now, r.observe());
	REQUIRE(t.snapshot(c.now).bytes.has());

	// A new start that fails (no STARTED, then STOPPED).
	r.event(RecordingEventType::Starting, c.now);
	c.advance(1.0);
	t.update(c.now, r.observe());
	RecordingSnapshot s = t.snapshot(c.now);
	CHECK(s.state == RecordingState::Starting);
	CHECK(s.health == Health::Warning);
	CHECK_FALSE(s.running);
	CHECK(s.bytes.value() == 5 * kMB); // previous recording still shown

	r.event(RecordingEventType::Stopped, c.now);
	c.advance(1.0);
	t.update(c.now, r.observe());
	s = t.snapshot(c.now);
	CHECK(s.state == RecordingState::Inactive);
	CHECK(s.hasSession);
	CHECK(s.bytes.value() == 5 * kMB);
}

TEST_CASE("recording: paused time is left out of the duration and the estimate")
{
	RecordingTracker t;
	FakeRecording r;
	Clock c;
	t.update(c.now, r.observe());
	const uint64_t startedAt = c.now + kSec / 2;
	startByEvents(t, r, c);
	record(t, r, c, 20, 1 * kMB);

	r.event(RecordingEventType::Paused, c.now);
	r.paused = true;
	const uint64_t pausedAt = c.now;
	record(t, r, c, 20, 1 * kMB); // no data while paused
	RecordingSnapshot s = t.snapshot(c.now);
	CHECK(s.state == RecordingState::Paused);
	CHECK(s.health == Health::Warning);
	CHECK(s.pausedNs == c.now - pausedAt);
	// The duration stops at the PAUSED time.
	const uint64_t frozen = s.durationNs.value();
	CHECK(frozen == pausedAt - startedAt);
	CHECK(s.estimateKbps.reason() == Unavailable::NotMeasured); // only ~20 s recorded

	r.event(RecordingEventType::Unpaused, c.now);
	r.paused = false;
	const uint64_t unpausedAt = c.now;
	record(t, r, c, 9, 1 * kMB);
	s = t.snapshot(c.now);
	CHECK(s.state == RecordingState::Recording);
	CHECK(s.durationNs.value() == frozen + (c.now - unpausedAt));
	CHECK(s.estimateKbps.reason() == Unavailable::NotMeasured); // < 30 s recorded

	record(t, r, c, 3, 1 * kMB);
	s = t.snapshot(c.now);
	REQUIRE(s.estimateKbps.has());
	// The pause lowered neither the rate nor stretched the window.
	CHECK(s.estimateKbps.value() == doctest::Approx(8000.0));
	REQUIRE(s.avgKbps.has());
	CHECK(s.avgKbps.value() == doctest::Approx(8000.0).epsilon(0.05));
}

TEST_CASE("recording: polled pause without events (fallback)")
{
	RecordingTracker t;
	FakeRecording r;
	Clock c;
	t.update(c.now, r.observe());
	startByEvents(t, r, c);
	record(t, r, c, 5, 1 * kMB);
	r.paused = true;
	record(t, r, c, 4, 1 * kMB);
	RecordingSnapshot s = t.snapshot(c.now);
	CHECK(s.state == RecordingState::Paused);
	CHECK(s.pausedNs == 3 * kSec); // noticed at the first paused poll
	r.paused = false;
	record(t, r, c, 2, 1 * kMB);
	s = t.snapshot(c.now);
	CHECK(s.state == RecordingState::Recording);
	CHECK(s.pausedNs == 4 * kSec);
}

TEST_CASE("recording: disk full in = free space / 30 s average")
{
	RecordingTracker t;
	FakeRecording r;
	Clock c;
	t.update(c.now, r.observe());
	startByEvents(t, r, c);
	record(t, r, c, 35, 1 * kMB);
	const RecordingSnapshot s = t.snapshot(c.now);
	REQUIRE(s.estimateKbps.has());
	const Metric<uint64_t> left = diskFullIn(Metric<uint64_t>::of(3600 * kMB), s);
	REQUIRE(left.has());
	CHECK(left.value() == 3600); // 3600 MB at 1 MB/s

	// Unknown free space stays unknown.
	CHECK(diskFullIn(Metric<uint64_t>::na(Unavailable::Unknown), s).reason() == Unavailable::Unknown);
	// A zero rate gives no estimate (never "0 h 0 min" or infinity).
	RecordingSnapshot zero = s;
	zero.estimateKbps = Metric<double>::of(0.0);
	CHECK(diskFullIn(Metric<uint64_t>::of(3600 * kMB), zero).reason() == Unavailable::NotMeasured);
}

TEST_CASE("recording: STOPPED keeps the last values; a late 'active' poll is not a new session")
{
	RecordingTracker t;
	FakeRecording r;
	Clock c;
	t.update(c.now, r.observe());
	const uint64_t startedAt = c.now + kSec / 2;
	startByEvents(t, r, c);
	record(t, r, c, 10, 1 * kMB);

	const uint64_t stoppedAt = c.now;
	r.event(RecordingEventType::Stopping, c.now - kSec / 2);
	r.event(RecordingEventType::Stopped, c.now);
	// libobs clears "active" a moment after the stop: still active at this poll.
	c.advance(1.0);
	t.update(c.now, r.observe());
	RecordingSnapshot s = t.snapshot(c.now);
	CHECK(s.state == RecordingState::Inactive);
	CHECK_FALSE(s.running);
	CHECK(s.hasSession);
	CHECK(s.bytes.value() == 10 * kMB);
	const uint64_t duration = s.durationNs.value();
	CHECK(duration == stoppedAt - startedAt); // ends at the STOPPED time
	CHECK(s.kbps.reason() == Unavailable::NotActive);
	CHECK(s.avgKbps.has());
	CHECK(s.estimateKbps.reason() == Unavailable::NotActive);

	r.active = false;
	record(t, r, c, 3, 0);
	s = t.snapshot(c.now);
	CHECK(s.durationNs.value() == duration); // frozen after the stop

	// Recording again without events (e.g. events missed): detected by polling.
	r.active = true;
	r.bytes = 0;
	record(t, r, c, 2, 1 * kMB);
	s = t.snapshot(c.now);
	CHECK(s.running);
	CHECK(s.startSource == StartSource::Detected);
	CHECK(s.bytes.value() == 2 * kMB); // the new recording's data only
}

TEST_CASE("recording: STOPPING then output inactive without STOPPED ends after 2 polls")
{
	RecordingTracker t;
	FakeRecording r;
	Clock c;
	t.update(c.now, r.observe());
	startByEvents(t, r, c);
	record(t, r, c, 5, 1 * kMB);
	r.event(RecordingEventType::Stopping, c.now);
	c.advance(1.0);
	t.update(c.now, r.observe());
	CHECK(t.snapshot(c.now).state == RecordingState::Stopping);
	r.active = false;
	c.advance(1.0);
	t.update(c.now, r.observe());
	CHECK(t.snapshot(c.now).running); // one inactive poll: not yet
	c.advance(1.0);
	t.update(c.now, r.observe());
	CHECK_FALSE(t.snapshot(c.now).running);
	CHECK(t.snapshot(c.now).state == RecordingState::Inactive);
}

TEST_CASE("recording: already recording when monitoring starts -> duration unknown")
{
	RecordingTracker t;
	FakeRecording r;
	Clock c;
	r.active = true;
	r.bytes = 500 * kMB;
	t.update(c.now, r.observe());
	record(t, r, c, 31, 1 * kMB);
	const RecordingSnapshot s = t.snapshot(c.now);
	CHECK(s.running);
	CHECK(s.startSource == StartSource::Unknown);
	CHECK(s.durationNs.reason() == Unavailable::Unknown);
	CHECK(s.avgKbps.reason() == Unavailable::Unknown);
	REQUIRE(s.bytes.has());
	CHECK(s.bytes.value() == 531 * kMB); // the output's own total
	REQUIRE(s.kbps.has());
	// The estimate only needs 30 s of observed recording.
	REQUIRE(s.estimateKbps.has());
	CHECK(s.estimateKbps.value() == doctest::Approx(8000.0));
}

TEST_CASE("recording: a counter that starts over is folded, the total never shrinks")
{
	RecordingTracker t;
	FakeRecording r;
	Clock c;
	t.update(c.now, r.observe());
	startByEvents(t, r, c);
	record(t, r, c, 10, 1 * kMB);
	r.bytes = 0; // e.g. the muxer started counting a new file
	record(t, r, c, 5, 1 * kMB);
	const RecordingSnapshot s = t.snapshot(c.now);
	CHECK(s.bytes.value() == 15 * kMB);
	REQUIRE(s.kbps.has());
	CHECK(s.kbps.value() == doctest::Approx(8000.0));
}

TEST_CASE("recording: STARTING that never runs times out")
{
	RecordingTracker t;
	FakeRecording r;
	Clock c;
	t.update(c.now, r.observe());
	r.event(RecordingEventType::Starting, c.now);
	record(t, r, c, 5, 0);
	CHECK(t.snapshot(c.now).state == RecordingState::Starting);
	record(t, r, c, 30, 0);
	CHECK(t.snapshot(c.now).state == RecordingState::Inactive);
	CHECK_FALSE(t.snapshot(c.now).hasSession);
}

TEST_CASE("disk space colors match the native Stats dock")
{
	const uint64_t GiB = 1024ULL * 1024 * 1024;
	CHECK(diskSpaceHealth(Metric<uint64_t>::na(Unavailable::Unknown)) == Health::Inactive);
	CHECK(diskSpaceHealth(Metric<uint64_t>::of(GiB - 1)) == Health::Bad);
	CHECK(diskSpaceHealth(Metric<uint64_t>::of(GiB)) == Health::Warning);
	CHECK(diskSpaceHealth(Metric<uint64_t>::of(5 * GiB - 1)) == Health::Warning);
	CHECK(diskSpaceHealth(Metric<uint64_t>::of(5 * GiB)) == Health::Good);
}

TEST_CASE("bytes: TiB for free disk space")
{
	const uint64_t GiB = 1024ULL * 1024 * 1024;
	CHECK(fmt::bytes(1023 * GiB) == "1023.00 GiB");
	CHECK(fmt::bytes(1536 * GiB) == "1.50 TiB");
}
