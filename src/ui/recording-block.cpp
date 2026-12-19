// SPDX-License-Identifier: GPL-2.0-or-later
#include "recording-block.hpp"
#include "theme.hpp"
#include "value-label.hpp"

#include <core/format.hpp>

#include <QHBoxLayout>
#include <QVBoxLayout>

#include <algorithm>

using msd::RecordingState;

namespace msdui {

namespace {

QString qs(const std::string &s)
{
	return QString::fromStdString(s);
}

QString stateText(RecordingState s)
{
	switch (s) {
	case RecordingState::Starting:
		return T("Rec.State.Starting");
	case RecordingState::Recording:
		return T("Rec.State.Recording");
	case RecordingState::Paused:
		return T("Rec.State.Paused");
	case RecordingState::Stopping:
		return T("Rec.State.Stopping");
	case RecordingState::Inactive:
	default:
		return T("Rec.State.NotRecording");
	}
}

QString joinTips(const QString &a, const QString &b)
{
	if (a.isEmpty())
		return b;
	if (b.isEmpty())
		return a;
	return a + QStringLiteral("\n") + b;
}

} // namespace

RecordingBlock::RecordingBlock(QWidget *parent) : QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);

	header_ = new QWidget(this);
	auto *hl = new QHBoxLayout(header_);
	hl->setContentsMargins(0, 0, 0, 0);
	indicator_ = new StatusIndicator(header_);
	title_ = new ElidedLabel(header_, ElidedLabel::Role::Text);
	title_->setFullText(T("Rec.Title"));
	title_->setStyleSheet(QStringLiteral("font-weight: bold;"));
	title_->setBaseToolTip(T("Rec.Tooltip"));
	// "last recording": a caption, shortened first in narrow docks.
	subtitle_ = new ElidedLabel(header_, ElidedLabel::Role::Label);
	subtitle_->setFullText(T("Rec.LastRecording"));
	subtitle_->setBaseToolTip(T("Rec.LastRecording.Tooltip"));
	setClasses(subtitle_, QStringLiteral("text-muted"));
	subtitle_->hide();
	// The state is a value: never cut off.
	state_ = new ElidedLabel(header_, ElidedLabel::Role::Value);
	state_->setObjectName(QStringLiteral("msd-rec-status"));
	state_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	state_->setProperty(kTipProperty, T("Rec.Status.Tooltip"));
	hl->addWidget(indicator_);
	hl->addWidget(title_, 0);
	hl->addWidget(subtitle_, 1);
	hl->addWidget(state_, 0);
	layout->addWidget(header_);

	grid_ = new StatGrid(this);
	data_ = grid_->addRow(T("Rec.DataWritten"), T("Rec.DataWritten.Tooltip"));
	bitrate_ = grid_->addRow(T("Stat.Bitrate"), T("Rec.Bitrate.Tooltip"));
	duration_ = grid_->addRow(T("Stat.Duration"), T("Rec.Duration.Tooltip"));
	grid_->hide();
	layout->addWidget(grid_);

	msd::RecordingSnapshot idle;
	apply(idle);
}

void RecordingBlock::setMaxColumns(int columns)
{
	grid_->setMaxColumns(columns);
}

int RecordingBlock::naturalWidth(int columns) const
{
	// Header: square, title, "last recording" and the longest state text
	// shown so far (grow-only hints, so the width does not jump every second).
	return std::max(header_->sizeHint().width(), grid_->widthForColumns(columns));
}

void RecordingBlock::apply(const msd::RecordingSnapshot &r)
{
	const QString state = stateText(r.state);
	indicator_->setHealth(r.health);
	indicator_->setToolTip(state);
	setValue(state_, state, healthClass(r.health));

	const bool last = r.hasSession && !r.running;
	if (subtitle_->isHidden() == last)
		subtitle_->setVisible(last);
	if (grid_->isHidden() == r.hasSession)
		grid_->setVisible(r.hasSession);
	if (!r.hasSession)
		return;

	// Values of a finished recording are shown muted ("last recording").
	const QString plain = r.running ? QString() : QStringLiteral("text-muted");
	const QString lastTip = last ? T("Rec.LastRecording.Tooltip") : QString();

	// Data written
	if (r.bytes.has())
		setValue(data_, qs(msd::fmt::bytes(r.bytes.value())), plain, lastTip);
	else
		setNA(data_, r.bytes.reason());

	// Bitrate: current (2 s window) with the session average; after the
	// recording only the average remains.
	if (r.running && r.kbps.has()) {
		const QString current = qs(msd::fmt::kbps(r.kbps.value()));
		QString text = current;
		if (r.avgKbps.has())
			text += QStringLiteral("  (") + T("Stat.Average").arg(qs(msd::fmt::kbps(r.avgKbps.value()))) +
				QStringLiteral(")");
		setValue(bitrate_, text, QString(), QString(), current);
	} else if (!r.running && r.avgKbps.has()) {
		setValue(bitrate_, T("Stat.Average").arg(qs(msd::fmt::kbps(r.avgKbps.value()))), plain, lastTip);
	} else {
		setNA(bitrate_, r.kbps.reason());
	}

	// Duration: recorded time, paused time excluded.
	if (r.durationNs.has()) {
		QString extra;
		if (r.startSource == msd::StartSource::Detected)
			extra = T("Rec.Duration.Detected");
		if (r.pausedNs >= 1'000'000'000ULL)
			extra = joinTips(extra, T("Rec.Duration.Paused").arg(qs(msd::fmt::duration(r.pausedNs))));
		extra = joinTips(extra, lastTip);
		setValue(duration_, qs(msd::fmt::duration(r.durationNs.value())), plain, extra);
	} else {
		setNA(duration_, r.durationNs.reason());
	}
}

} // namespace msdui
