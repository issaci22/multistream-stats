// SPDX-License-Identifier: GPL-2.0-or-later
//
// "Recording" part of the dock's right pane (1.2.0): the native Stats dock's
// recording row (status, data written, bitrate) plus the recorded duration
// (paused time excluded) and a Paused state.
//
//   header: ■ Recording  [last recording] ............ Recording / Paused / ...
//   body:   Data written / Bitrate / Duration grid (only once a recording ran)
//
// After a recording stops its values stay, muted, as "last recording" (the
// same convention as a stream's "last session").
#pragma once

#include "elided-label.hpp"
#include "stat-grid.hpp"
#include "status-indicator.hpp"

#include <core/snapshot.hpp>

#include <QWidget>

namespace msdui {

class RecordingBlock : public QWidget {
public:
	explicit RecordingBlock(QWidget *parent = nullptr);

	void apply(const msd::RecordingSnapshot &recording);
	void setMaxColumns(int columns);
	// Natural content width with `columns` label/value pairs side by side.
	int naturalWidth(int columns) const;

private:
	QWidget *header_ = nullptr;
	StatusIndicator *indicator_ = nullptr;
	ElidedLabel *title_ = nullptr;
	ElidedLabel *subtitle_ = nullptr;
	ElidedLabel *state_ = nullptr;
	StatGrid *grid_ = nullptr;
	ElidedLabel *data_ = nullptr;
	ElidedLabel *bitrate_ = nullptr;
	ElidedLabel *duration_ = nullptr;
};

} // namespace msdui
