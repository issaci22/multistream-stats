// SPDX-License-Identifier: GPL-2.0-or-later
#include "stats-dock.hpp"
#include "theme.hpp"
#include "value-label.hpp"

#include <core/format.hpp>

#include <obs-module.h>
#include <obs.hpp>
#include <util/platform.h>

#include <QContextMenuEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

using msd::Health;
using msd::Unavailable;

namespace msdui {

namespace {

constexpr const char *kStateFile = "dock-state.json";
// Performance grid: up to two label/value pairs side by side, like the native
// Stats dock's top grid (in its order, so two columns match it exactly).
constexpr int kPerfColumns = 2;

QFrame *makeSeparator(QWidget *parent)
{
	auto *line = new QFrame(parent);
	line->setFrameShape(QFrame::HLine);
	line->setFrameShadow(QFrame::Sunken);
	return line;
}

QString str(const std::string &s)
{
	return QString::fromStdString(s);
}

ElidedLabel *makeHeading(QWidget *parent, const QString &text, const QString &tip = QString())
{
	auto *l = new ElidedLabel(parent, ElidedLabel::Role::Label);
	l->setFullText(text);
	l->setStyleSheet(QStringLiteral("font-weight: bold;"));
	if (!tip.isEmpty())
		l->setBaseToolTip(tip);
	return l;
}

} // namespace

StatsDock::StatsDock(msd::StatsCollector *collector, QWidget *parent) : QWidget(parent), collector_(collector)
{
	setObjectName(QStringLiteral("MultiStreamStatsDock"));
	setMinimumWidth(120);

	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	outer->setSpacing(0);

	scroll_ = new QScrollArea(this);
	scroll_->setFrameShape(QFrame::NoFrame);
	scroll_->setWidgetResizable(true);
	// Labels shrink first and values switch to compact forms, so a horizontal
	// scroll bar only appears below the content's real minimum width (far
	// narrower than any normal dock) instead of values being cut off.
	scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	scroll_->viewport()->installEventFilter(this);
	outer->addWidget(scroll_, 1);

	auto *content = new QWidget(scroll_);
	contentLayout_ = new QGridLayout(content);
	// The panes are spaced by their own padding (panePad), so no style
	// spacing is looked up between the grid's columns.
	contentLayout_->setHorizontalSpacing(0);
	scroll_->setWidget(content);

	// ===== Left pane: summary and outputs ================================
	leftPane_ = new QWidget(content);
	leftLayout_ = new QVBoxLayout(leftPane_);
	leftLayout_->setContentsMargins(0, 0, 0, 0);

	// --- Summary -------------------------------------------------------
	summaryBlock_ = new QWidget(leftPane_);
	auto *summaryLayout = new QVBoxLayout(summaryBlock_);
	summaryLayout->setContentsMargins(0, 0, 0, 0);
	auto *healthRow = new QWidget(summaryBlock_);
	auto *healthLayout = new QHBoxLayout(healthRow);
	healthLayout->setContentsMargins(0, 0, 0, 0);
	healthIndicator_ = new StatusIndicator(healthRow);
	healthText_ = new ElidedLabel(healthRow, ElidedLabel::Role::Text);
	healthText_->setStyleSheet(QStringLiteral("font-weight: bold;"));
	healthText_->setProperty(kTipProperty, T("Tooltip.Health"));
	healthLayout->addWidget(healthIndicator_);
	healthLayout->addWidget(healthText_, 1);
	summaryLayout->addWidget(healthRow);

	summaryGrid_ = new StatGrid(summaryBlock_);
	outputsValue_ = summaryGrid_->addRow(T("Summary.Outputs"), T("Summary.Outputs.Tooltip"));
	bitrateValue_ = summaryGrid_->addRow(T("Summary.TotalBitrate"), T("Summary.TotalBitrate.Tooltip"));
	droppedValue_ = summaryGrid_->addRow(T("Summary.Dropped"), T("Summary.Dropped.Tooltip"));
	// Reason of the most recent failure of an output that left the list
	// (descriptive text: may shorten, full text in the tooltip).
	lastFailureValue_ = summaryGrid_->addRow(T("Summary.LastFailure"), T("Summary.LastFailure.Tooltip"),
						 ElidedLabel::Role::Text);
	summaryGrid_->setRowVisible(lastFailureValue_, false);
	summaryLayout->addWidget(summaryGrid_);
	leftLayout_->addWidget(summaryBlock_);

	sepTop_ = makeSeparator(leftPane_);
	leftLayout_->addWidget(sepTop_);

	// --- Output sections -----------------------------------------------
	sectionsBlock_ = new QWidget(leftPane_);
	sectionsLayout_ = new QVBoxLayout(sectionsBlock_);
	sectionsLayout_->setContentsMargins(0, 0, 0, 0);

	// Column headers of the output table (bold, like the native Stats dock).
	tableHeader_ = new QWidget(sectionsBlock_);
	auto *th = new QHBoxLayout(tableHeader_);
	th->setContentsMargins(0, 0, 0, 0);
	tableLead_ = new QWidget(tableHeader_);
	tableLead_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
	tableName_ = makeHeading(tableHeader_, T("Table.Output"));
	th->addWidget(tableLead_);
	th->addWidget(tableName_);
	const char *heads[kTableColumns] = {"Stat.Status", "Stat.Bitrate", "Stat.Dropped", "Stat.DataSent", "Stat.Duration"};
	const char *tips[kTableColumns] = {"Tooltip.Status", "Tooltip.Bitrate", "Tooltip.Dropped", "Tooltip.DataSent",
					   "Tooltip.Duration"};
	for (int c = 0; c < kTableColumns; ++c) {
		tableCells_[(size_t)c] = makeHeading(tableHeader_, T(heads[c]), T(tips[c]));
		th->addWidget(tableCells_[(size_t)c]);
	}
	th->addStretch(1);
	tableHeader_->hide();
	sectionsLayout_->addWidget(tableHeader_);
	leftLayout_->addWidget(sectionsBlock_);
	leftLayout_->addStretch(1);

	// ===== Lines between the panes =======================================
	// The vertical line covers the whole gap between the panes and can be
	// dragged (1.3.0); its width is set with the padding in updateResponsiveLayout.
	divider_ = new PaneDivider(content);
	divider_->setToolTip(T("Divider.Tooltip"));
	connect(divider_, &PaneDivider::dragStarted, this, [this](int x) {
		dragOffset_ = x;
		dragMoved_ = false;
	});
	connect(divider_, &PaneDivider::dragMoved, this, &StatsDock::dragDividerTo);
	connect(divider_, &PaneDivider::dragFinished, this, &StatsDock::finishDividerDrag);
	connect(divider_, &PaneDivider::resetRequested, this, &StatsDock::resetDivider);
	paneSep_ = makeSeparator(content);

	// ===== Right pane: OBS performance and recording =====================
	rightPane_ = new QWidget(content);
	rightLayout_ = new QVBoxLayout(rightPane_);
	rightLayout_->setContentsMargins(0, 0, 0, 0);

	// No disclosure arrow (1.2.0): these values are always visible.
	perfTitle_ = makeHeading(rightPane_, T("Perf.Title"), T("Perf.Tooltip"));
	rightLayout_->addWidget(perfTitle_);
	perfGrid_ = new StatGrid(rightPane_);
	perfGrid_->setMaxColumns(kPerfColumns);
	// The native Stats dock's order: filled column by column, two columns are
	// exactly its grid (CPU, disk, disk full in, memory | FPS, render time,
	// rendering lag, encoding lag).
	cpu_ = perfGrid_->addRow(T("Perf.CPU"), T("Perf.CPU.Tooltip"));
	disk_ = perfGrid_->addRow(T("Perf.Disk"), T("Perf.Disk.Tooltip"));
	diskFullIn_ = perfGrid_->addRow(T("Perf.DiskFullIn"), T("Perf.DiskFullIn.Tooltip"));
	memory_ = perfGrid_->addRow(T("Perf.Memory"), T("Perf.Memory.Tooltip"));
	fps_ = perfGrid_->addRow(T("Perf.FPS"), T("Perf.FPS.Tooltip"));
	renderTime_ = perfGrid_->addRow(T("Perf.RenderTime"), T("Perf.RenderTime.Tooltip"));
	renderLag_ = perfGrid_->addRow(T("Perf.RenderLag"), T("Perf.RenderLag.Tooltip"));
	encodeLag_ = perfGrid_->addRow(T("Perf.EncodeLag"), T("Perf.EncodeLag.Tooltip"));
	renderLag_->setObjectName(QStringLiteral("msd-perf-render-lag"));
	encodeLag_->setObjectName(QStringLiteral("msd-perf-encode-lag"));
	diskFullIn_->setObjectName(QStringLiteral("msd-perf-disk-full-in"));
	rightLayout_->addWidget(perfGrid_);

	recSep_ = makeSeparator(rightPane_);
	rightLayout_->addWidget(recSep_);
	recording_ = new RecordingBlock(rightPane_);
	recording_->setMaxColumns(kPerfColumns);
	rightLayout_->addWidget(recording_);
	rightLayout_->addStretch(1);

	placePanes();

	// --- Bottom bar (native Stats dock style) --------------------------
	auto *buttons = new QHBoxLayout();
	buttons->setContentsMargins(4, 4, 4, 4);
	buttons->addStretch(1);
	resetButton_ = new QPushButton(T("Button.Reset"), this);
	resetButton_->setToolTip(T("Button.Reset.Tooltip"));
	connect(resetButton_, &QPushButton::clicked, this, [this]() {
		if (collector_)
			collector_->resetStatistics();
	});
	buttons->addWidget(resetButton_);
	outer->addLayout(buttons);

	// Placeholder values until the first snapshot arrives.
	for (ElidedLabel *l : {outputsValue_, bitrateValue_, droppedValue_, cpu_, disk_, diskFullIn_, memory_, fps_,
			       renderTime_, renderLag_, encodeLag_})
		setNA(l, Unavailable::NotMeasured);
	healthIndicator_->setHealth(Health::Inactive);
	setValue(healthText_, T("Health.Idle"), QStringLiteral("text-muted"));

	saveTimer_.setSingleShot(true);
	saveTimer_.setInterval(2000);
	connect(&saveTimer_, &QTimer::timeout, this, &StatsDock::saveState);

	loadState();

	if (collector_) {
		connect(collector_, &msd::StatsCollector::snapshotReady, this, &StatsDock::onSnapshot);
		if (collector_->lastSnapshot().timestampNs != 0)
			onSnapshot(collector_->lastSnapshot());
	}
}

StatsDock::~StatsDock()
{
	if (dirty_)
		saveState();
}

QSize StatsDock::sizeHint() const
{
	const QSize h = QWidget::sizeHint();
	return {std::max(h.width(), kDefaultWidth), h.height()};
}

// ---------------------------------------------------------------------------
bool StatsDock::event(QEvent *event)
{
	if (event->type() == QEvent::StyleChange || event->type() == QEvent::Polish) {
		contentHMargins_ = -1; // theme changed: re-read style metrics
		scrollBarExtent_ = -1;
	}
	return QWidget::event(event);
}

bool StatsDock::eventFilter(QObject *watched, QEvent *event)
{
	if (scroll_ && watched == scroll_->viewport() && event->type() == QEvent::Resize)
		updateResponsiveLayout();
	return QWidget::eventFilter(watched, event);
}

void StatsDock::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	if (collector_)
		collector_->setDisplayActive(true);
	updateResponsiveLayout();
}

void StatsDock::hideEvent(QHideEvent *event)
{
	QWidget::hideEvent(event);
	if (collector_)
		collector_->setDisplayActive(false);
}

void StatsDock::contextMenuEvent(QContextMenuEvent *event)
{
	QMenu menu(this);
	menu.addAction(T("Menu.ExpandAll"), this, [this]() { setAllExpanded(true); });
	menu.addAction(T("Menu.CollapseAll"), this, [this]() { setAllExpanded(false); });
	QAction *divider = menu.addAction(T("Menu.ResetDivider"), this, &StatsDock::resetDivider);
	divider->setEnabled(rightShare_ > 0.0);
	menu.addSeparator();
	QAction *reset = menu.addAction(T("Menu.Reset"), this, [this]() {
		if (collector_)
			collector_->resetStatistics();
	});
	QAction *clear = menu.addAction(T("Menu.ClearEnded"), this, [this]() {
		if (collector_)
			collector_->clearEnded();
	});
	reset->setEnabled(!collector_.isNull());
	clear->setEnabled(!collector_.isNull());
	menu.exec(event->globalPos());
}

// ---------------------------------------------------------------------------
// Responsive layout
// ---------------------------------------------------------------------------
int StatsDock::contentHMargins() const
{
	if (contentHMargins_ < 0) { // cached: default margins come from the (style-sheet) style
		const QMargins m = contentLayout_->contentsMargins();
		contentHMargins_ = std::max(0, m.left() + m.right());
	}
	return contentHMargins_;
}

int StatsDock::scrollBarExtent() const
{
	if (scrollBarExtent_ < 0)
		scrollBarExtent_ = std::max(8, style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, scroll_));
	return scrollBarExtent_;
}

int StatsDock::panePad() const
{
	// Space on each side of the vertical line, from the font so it scales.
	return std::max(6, fontMetrics().height() * 2 / 3);
}

int StatsDock::rightNaturalWidth(int columns) const
{
	int w = perfTitle_->sizeHint().width();
	w = std::max(w, perfGrid_->widthForColumns(columns));
	w = std::max(w, recording_->naturalWidth(columns));
	return w;
}

int StatsDock::rightColumnsId() const
{
	return perfGrid_ ? perfGrid_->columnCount() : 0;
}

int StatsDock::leftWidthId() const
{
	return leftPane_ ? leftPane_->width() : 0;
}

int StatsDock::rightWidthId() const
{
	return rightPane_ ? rightPane_->width() : 0;
}

int StatsDock::rightShareId() const
{
	return (int)std::lround(rightShare_ * 1000.0);
}

void StatsDock::dragDividerTo(int globalX)
{
	if (!split_.split || splitWidth_ <= 0)
		return;
	// The right pane is anchored to the right edge: its new width is from the
	// divider's dragged right edge to there.
	const QWidget *content = scroll_->widget();
	const int dividerLeft = content->mapFromGlobal(QPoint(globalX, 0)).x() - dragOffset_;
	const int rightEdge = rightPane_->geometry().x() + rightPane_->width();
	const int right = rightEdge - (dividerLeft + divider_->width());
	rightShare_ = std::max(1, right) / (double)splitWidth_;
	dragMoved_ = true;
	updateResponsiveLayout();
}

void StatsDock::finishDividerDrag()
{
	if (!dragMoved_)
		return; // a plain click keeps the current mode
	dragMoved_ = false;
	// Keep what is shown (after clamping), not where the mouse went.
	if (split_.split && splitWidth_ > 0)
		rightShare_ = split_.rightWidth / (double)splitWidth_;
	scheduleSave();
}

void StatsDock::resetDivider()
{
	if (rightShare_ <= 0.0)
		return;
	rightShare_ = 0.0;
	updateResponsiveLayout();
	scheduleSave();
}

void StatsDock::placePanes()
{
	for (QWidget *w : std::initializer_list<QWidget *>{leftPane_, divider_, paneSep_, rightPane_})
		contentLayout_->removeWidget(w);
	leftLayout_->setContentsMargins(0, 0, 0, 0);
	rightLayout_->setContentsMargins(0, 0, 0, 0);
	if (split_.split) {
		// Left | line | right. The row takes all spare height, so the line
		// runs down the whole dock; the panes keep their content at the top.
		// The divider itself is the padding between the panes (1.3.0).
		contentLayout_->addWidget(leftPane_, 0, 0);
		contentLayout_->addWidget(divider_, 0, 1);
		contentLayout_->addWidget(rightPane_, 0, 2);
		paneSep_->hide();
		divider_->show();
		contentLayout_->setRowStretch(0, 1);
		for (int r = 1; r < 4; ++r)
			contentLayout_->setRowStretch(r, 0);
	} else {
		// Left on top, a horizontal line, right below.
		contentLayout_->addWidget(leftPane_, 0, 0, 1, 3);
		contentLayout_->addWidget(paneSep_, 1, 0, 1, 3);
		contentLayout_->addWidget(rightPane_, 2, 0, 1, 3);
		divider_->hide();
		paneSep_->show();
		rightPane_->setMinimumWidth(0);
		rightPane_->setMaximumWidth(QWIDGETSIZE_MAX);
		for (int r = 0; r < 3; ++r)
			contentLayout_->setRowStretch(r, 0);
		contentLayout_->setRowStretch(3, 1);
	}
	contentLayout_->setColumnStretch(0, 1);
	contentLayout_->setColumnStretch(1, 0);
	contentLayout_->setColumnStretch(2, 0);
}

void StatsDock::updateResponsiveLayout()
{
	if (inLayoutUpdate_ || !scroll_ || !isVisible())
		return;
	inLayoutUpdate_ = true;

	const QSize vp = scroll_->viewport()->size();
	const int margin = scrollBarExtent();
	const int width = vp.width() - contentHMargins();
	wide_ = msd::layout::isWide(vp.width(), vp.height(), wide_, margin);

	// Panes: side by side when the left pane keeps its output table (required
	// columns) next to the right pane; see msd::layout::planSplit.
	const msd::layout::TableInput table = tableInput();
	const int pad = panePad();
	msd::layout::SplitInput in;
	in.width = width;
	in.gap = divider_->lineWidth() + 2 * pad;
	const int summary = summaryBlock_->sizeHint().width();
	in.leftMin = std::max(summary, msd::layout::tableWidth(table, kRequiredTableColumns, false));
	in.leftComfort = std::max(summary, msd::layout::tableWidth(table, kRequiredTableColumns, true));
	in.rightOne = rightNaturalWidth(1);
	in.rightTwo = rightNaturalWidth(2);
	// Dragging the line (1.3.0) can narrow the left pane to about a narrow
	// dock's width; its outputs then show as sections, as in a narrow dock.
	in.leftFloor = std::max(summaryBlock_->minimumSizeHint().width(), fontMetrics().height() * 14);
	in.rightShare = rightShare_;
	splitWidth_ = width;
	const msd::layout::SplitPlan plan = msd::layout::planSplit(in, wide_, split_, margin);
	if (plan != split_) {
		const bool modeChanged = plan.split != split_.split;
		split_ = plan;
		if (modeChanged)
			placePanes();
		const int columns = split_.split ? split_.rightColumns : kPerfColumns;
		perfGrid_->setMaxColumns(columns);
		recording_->setMaxColumns(columns);
	}
	if (split_.split) {
		// No-ops unless the font (and so the padding) or a width changed.
		divider_->setFixedWidth(in.gap);
		rightPane_->setFixedWidth(split_.rightWidth);
	}

	leftWidth_ = split_.split ? std::max(0, width - in.gap - split_.rightWidth) : width;
	applyTableGeometry(computeTableGeometry(table, leftWidth_, margin));
	inLayoutUpdate_ = false;
}

msd::layout::TableInput StatsDock::tableInput() const
{
	msd::layout::TableInput in;
	if (sections_.empty())
		return in; // no cells: nothing to show as a table
	const OutputSection *any = sections_.begin()->second;
	const QFontMetrics fm = fontMetrics();

	in.lead = any->leadWidth();
	in.spacing = any->headerSpacing();
	in.nameNatural = tableName_->sizeHint().width();
	in.cells.assign(kTableColumns, 0);
	for (int c = 0; c < kTableColumns; ++c)
		in.cells[(size_t)c] = tableCells_[(size_t)c]->sizeHint().width();
	for (const auto &[key, section] : sections_) {
		in.nameNatural = std::max(in.nameNatural, section->nameNaturalWidth());
		for (int c = 0; c < kTableColumns; ++c)
			in.cells[(size_t)c] = std::max(in.cells[(size_t)c], section->cellNaturalWidth((TableColumn)c));
	}
	in.nameMin = fm.averageCharWidth() * 10 + fm.horizontalAdvance(QStringLiteral("…"));
	in.requiredCells = kRequiredTableColumns;
	in.maxPad = fm.height() * 2;
	return in;
}

TableGeometry StatsDock::computeTableGeometry(msd::layout::TableInput in, int width, int margin)
{
	TableGeometry g;
	if (!wide_ || in.cells.empty()) {
		tablePlan_ = {};
		return g;
	}
	in.width = width;
	tablePlan_ = msd::layout::planTable(in, tablePlan_, margin);
	if (!tablePlan_.table)
		return g;
	g.enabled = true;
	g.columns = tablePlan_.columns;
	g.nameWidth = tablePlan_.nameWidth;
	for (int c = 0; c < kTableColumns; ++c)
		g.widths[(size_t)c] = in.cells[(size_t)c] + tablePlan_.pad;
	return g;
}

void StatsDock::applyTableGeometry(const TableGeometry &g)
{
	if (g == table_)
		return;
	const bool modeChanged = g.enabled != table_.enabled;
	table_ = g;
	for (auto &[key, section] : sections_) {
		section->setTableGeometry(g);
		if (modeChanged)
			section->setExpanded(expandedFor(key));
	}
	if (g.enabled && !sections_.empty()) {
		const OutputSection *any = sections_.begin()->second;
		tableLead_->setFixedWidth(std::max(0, any->leadWidth() - any->headerSpacing()));
		tableName_->setFixedWidth(g.nameWidth);
		for (int c = 0; c < kTableColumns; ++c) {
			tableCells_[(size_t)c]->setFixedWidth(g.widths[(size_t)c]);
			tableCells_[(size_t)c]->setVisible(c < g.columns);
		}
	}
	tableHeader_->setVisible(g.enabled);
}

bool StatsDock::expandedFor(const QString &key) const
{
	// Stacked: expanded unless collapsed by the user (1.0.x behaviour).
	// Table: one line per output unless expanded by the user.
	return table_.enabled ? expandedTable_.count(key) > 0 : collapsed_.count(key) == 0;
}

// ---------------------------------------------------------------------------
void StatsDock::onSnapshot(const msd::DockSnapshot &snapshot)
{
	if (!isVisible())
		return;
	// Label changes only schedule repaints of the labels themselves; Qt
	// coalesces them into one paint pass, so no full-dock repaint is forced.
	applySummary(snapshot);
	syncSections(snapshot.rows);
	applySystem(snapshot.system);
	recording_->apply(snapshot.recording);
	// Outputs appeared/disappeared or a column's widest value grew.
	updateResponsiveLayout();
}

void StatsDock::applySummary(const msd::DockSnapshot &snapshot)
{
	const msd::SummarySnapshot &s = snapshot.summary;

	// Overall health headline.
	QString headline;
	const int flagged = s.warnings + s.problems;
	if (s.overall == Health::Bad && s.problems > 0)
		headline = T("Health.Bad").arg(s.problems);
	else if (s.overall == Health::Bad || (s.overall == Health::Warning && flagged == 0))
		headline = T("Health.System");
	else if (s.overall == Health::Warning)
		headline = T("Health.Warning").arg(s.warnings);
	else if (s.running > 0)
		headline = T("Health.Good");
	else
		headline = T("Health.Idle");
	healthIndicator_->setHealth(s.overall);
	setValue(healthText_, headline, healthClass(s.overall));

	// Outputs line: only displayed outputs exist for the dock (1.1.0), so
	// there is no "(N total)" of configured destinations any more.
	// Compact form for narrow docks: the same counts with short words.
	QStringList parts;
	QStringList compactParts;
	auto add = [&](int n, const char *full, const char *shortKey) {
		if (n <= 0)
			return;
		parts << T(full).arg(n);
		compactParts << T(shortKey).arg(n);
	};
	add(s.live, "Outputs.Live", "Outputs.Live.Short");
	add(s.connecting, "Outputs.Connecting", "Outputs.Connecting.Short");
	add(s.reconnecting, "Outputs.Reconnecting", "Outputs.Reconnecting.Short");
	add(s.failed, "Outputs.Failed", "Outputs.Failed.Short");
	if (parts.isEmpty()) {
		parts << T("Outputs.None");
		compactParts << T("Outputs.None");
	}
	const QString states = parts.join(QStringLiteral(" · "));
	const Health outputsHealth = (s.reconnecting + s.failed) > 0 ? Health::Bad
				     : s.connecting > 0                 ? Health::Warning
									: Health::Inactive;
	setValue(outputsValue_, states, outputsHealth == Health::Inactive ? QString() : healthClass(outputsHealth),
		 QString(), compactParts.join(QStringLiteral(" · ")));

	// Last failure of an output that is no longer listed.
	if (snapshot.hasLastFailure) {
		const msd::RowSnapshot &f = snapshot.lastFailure;
		const QString state = f.state == msd::OutputState::Disconnected ? T("State.Disconnected") : T("State.Error");
		const uint64_t ago = snapshot.timestampNs > f.endNs ? snapshot.timestampNs - f.endNs : 0;
		const QString title = outputTitle(f);
		const QString text = T("Summary.LastFailure.Value")
					     .arg(title, state, stopCodeText(f.stopCode), str(msd::fmt::duration(ago)));
		QString extra;
		if (!f.lastError.empty())
			extra = T("Stat.LastError") + QStringLiteral(": ") + str(f.lastError);
		setValue(lastFailureValue_, text, QStringLiteral("text-warning"), extra,
			 title + QStringLiteral(" · ") + state);
	}
	summaryGrid_->setRowVisible(lastFailureValue_, snapshot.hasLastFailure);

	// Σ bitrate.
	if (s.sumKbps.has()) {
		QString extra;
		if (s.unmeasured > 0)
			extra = T("Summary.TotalBitrate.Unmeasured").arg(s.unmeasured);
		setValue(bitrateValue_, QStringLiteral("Σ ") + str(msd::fmt::kbps(s.sumKbps.value())), QString(), extra);
	} else {
		setNA(bitrateValue_, s.sumKbps.reason());
	}

	// Σ network drops.
	if (s.droppedSum.has() && s.framesSum.has()) {
		QString text = s.dropPct.has()
				       ? str(msd::fmt::frames(s.droppedSum.value(), s.framesSum.value(), s.dropPct.value()))
				       : str(msd::fmt::count(s.droppedSum.value()) + " / " + msd::fmt::count(s.framesSum.value()));
		const QString compact = s.dropPct.has() ? str(msd::fmt::framesCompact(s.droppedSum.value(), s.dropPct.value()))
							: str(msd::fmt::count(s.droppedSum.value()));
		QString extra;
		if (s.dropUnsupported > 0)
			extra = T("Summary.Dropped.Unsupported").arg(s.dropUnsupported);
		setValue(droppedValue_, text, healthClass(msd::percentHealth(s.dropPct)), extra, compact);
	} else {
		setNA(droppedValue_, s.droppedSum.reason());
	}
}

void StatsDock::syncSections(const std::vector<msd::RowSnapshot> &rows)
{
	std::vector<QString> order;
	order.reserve(rows.size());
	for (const msd::RowSnapshot &row : rows) {
		const QString key = str(row.key);
		order.push_back(key);
		auto it = sections_.find(key);
		if (it == sections_.end()) {
			auto *section = new OutputSection(key, sectionsBlock_);
			section->setTableGeometry(table_);
			section->setExpanded(expandedFor(key));
			connect(section, &OutputSection::expandedChanged, this, [this](const QString &k, bool expanded) {
				if (table_.enabled) {
					if (expanded)
						expandedTable_.insert(k);
					else
						expandedTable_.erase(k);
				} else {
					if (expanded)
						collapsed_.erase(k);
					else
						collapsed_.insert(k);
				}
				scheduleSave();
			});
			it = sections_.emplace(key, section).first;
		}
		it->second->apply(row);
	}

	// Remove sections whose row is no longer displayed.
	for (auto it = sections_.begin(); it != sections_.end();) {
		if (std::find(order.begin(), order.end(), it->first) == order.end()) {
			sectionsLayout_->removeWidget(it->second);
			it->second->deleteLater();
			it = sections_.erase(it);
		} else {
			++it;
		}
	}

	// Re-lay out only when the order changed (the table header stays first).
	if (order != order_) {
		for (const QString &key : order)
			sectionsLayout_->removeWidget(sections_[key]);
		for (const QString &key : order) {
			sectionsLayout_->addWidget(sections_[key]);
			sections_[key]->show();
		}
		order_ = std::move(order);
	}
}

void StatsDock::applySystem(const msd::SystemSnapshot &sys)
{
	if (sys.cpuPercent.has())
		setValue(cpu_, str(msd::fmt::percent(sys.cpuPercent.value())));
	else
		setNA(cpu_, sys.cpuPercent.reason());

	if (sys.memoryBytes.has())
		setValue(memory_, str(msd::fmt::bytes(sys.memoryBytes.value())));
	else
		setNA(memory_, sys.memoryBytes.reason());

	// Native colors: yellow below 5 GiB free, red below 1 GiB.
	if (sys.diskFreeBytes.has())
		setValue(disk_, str(msd::fmt::bytes(sys.diskFreeBytes.value())),
			 sys.diskHealth == Health::Good ? QString() : healthClass(sys.diskHealth));
	else
		setNA(disk_, sys.diskFreeBytes.reason());

	// Disk full in (approx.): only while recording, after 30 s of it.
	if (sys.diskFullInSec.has()) {
		const qulonglong minutes = (qulonglong)(sys.diskFullInSec.value() / 60);
		setValue(diskFullIn_, T("Perf.DiskFullIn.Value").arg(minutes / 60).arg(minutes % 60));
	} else if (sys.diskFullInSec.reason() == Unavailable::NotMeasured) {
		setValue(diskFullIn_, T("Perf.DiskFullIn.Calculating"), QStringLiteral("text-muted"),
			 T("Perf.DiskFullIn.Calculating.Tooltip"));
	} else if (sys.diskFullInSec.reason() == Unavailable::NotActive) {
		setValue(diskFullIn_, naText(), QStringLiteral("text-muted"), T("Perf.DiskFullIn.NotRecording"));
	} else {
		setNA(diskFullIn_, sys.diskFullInSec.reason());
	}

	if (sys.fps.has()) {
		const QString current = str(msd::fmt::fps(sys.fps.value()));
		QString text = current;
		if (sys.targetFps > 0.0)
			text += QStringLiteral(" / ") + str(msd::fmt::fps(sys.targetFps));
		setValue(fps_, text, sys.fpsHealth == Health::Good ? QString() : healthClass(sys.fpsHealth), QString(),
			 current);
	} else {
		setNA(fps_, sys.fps.reason());
	}

	if (sys.renderMs.has())
		setValue(renderTime_, str(msd::fmt::milliseconds(sys.renderMs.value())),
			 sys.renderHealth == Health::Good ? QString() : healthClass(sys.renderHealth));
	else
		setNA(renderTime_, sys.renderMs.reason());

	const QString since = sys.lagWindow == msd::LagWindow::SinceUserReset    ? T("Tooltip.LagSinceUserReset")
			      : sys.lagWindow == msd::LagWindow::SinceVideoReset ? T("Tooltip.LagSinceVideoReset")
										 : T("Tooltip.LagSinceLoaded");
	if (sys.renderLagged.has() && sys.renderTotal.has() && sys.renderLagPct.has())
		setValue(renderLag_,
			 str(msd::fmt::frames(sys.renderLagged.value(), sys.renderTotal.value(), sys.renderLagPct.value())),
			 sys.renderLagHealth == Health::Good ? QString() : healthClass(sys.renderLagHealth), since,
			 str(msd::fmt::framesCompact(sys.renderLagged.value(), sys.renderLagPct.value())));
	else
		setNA(renderLag_, sys.renderLagPct.reason());

	if (sys.encodeSkipped.has() && sys.encodeTotal.has() && sys.encodeLagPct.has())
		setValue(encodeLag_,
			 str(msd::fmt::frames(sys.encodeSkipped.value(), sys.encodeTotal.value(), sys.encodeLagPct.value())),
			 sys.encodeLagHealth == Health::Good ? QString() : healthClass(sys.encodeLagHealth), since,
			 str(msd::fmt::framesCompact(sys.encodeSkipped.value(), sys.encodeLagPct.value())));
	else
		setNA(encodeLag_, sys.encodeLagPct.reason());
}

// ---------------------------------------------------------------------------
void StatsDock::setAllExpanded(bool expanded)
{
	// Output sections only: OBS Performance and Recording are always shown.
	for (auto &[key, section] : sections_) {
		section->setExpanded(expanded);
		if (table_.enabled) {
			if (expanded)
				expandedTable_.insert(key);
			else
				expandedTable_.erase(key);
		} else {
			if (expanded)
				collapsed_.erase(key);
			else
				collapsed_.insert(key);
		}
	}
	scheduleSave();
	updateResponsiveLayout();
}

void StatsDock::scheduleSave()
{
	dirty_ = true;
	saveTimer_.start();
}

void StatsDock::loadState()
{
	char *path = obs_module_config_path(kStateFile);
	if (!path)
		return;
	OBSDataAutoRelease state = obs_data_create_from_json_file_safe(path, "bak");
	bfree(path);
	if (!state)
		return;
	// "perf_collapsed" (1.0.x-1.1.0) is ignored: since 1.2.0 OBS Performance
	// is always visible.
	auto readKeys = [&](const char *name, std::set<QString> &out) {
		OBSDataArrayAutoRelease arr = obs_data_get_array(state, name);
		const size_t n = arr ? obs_data_array_count(arr) : 0;
		for (size_t i = 0; i < n; ++i) {
			OBSDataAutoRelease item = obs_data_array_item(arr, i);
			const char *key = obs_data_get_string(item, "key");
			if (key && *key)
				out.insert(QString::fromUtf8(key));
		}
	};
	readKeys("collapsed", collapsed_);
	readKeys("expanded_table", expandedTable_); // 1.1.0+; absent in older files
	// 1.3.0+: dragged divider position; absent = automatic.
	const double share = obs_data_get_double(state, "pane_right_share");
	if (share > 0.0 && share < 1.0)
		rightShare_ = share;
}

void StatsDock::saveState()
{
	dirty_ = false;
	char *dir = obs_module_config_path("");
	if (!dir)
		return;
	os_mkdirs(dir);
	bfree(dir);

	OBSDataAutoRelease state = obs_data_create();
	auto writeKeys = [&](const char *name, const std::set<QString> &keys) {
		OBSDataArrayAutoRelease arr = obs_data_array_create();
		for (const QString &key : keys) {
			OBSDataAutoRelease item = obs_data_create();
			obs_data_set_string(item, "key", key.toUtf8().constData());
			obs_data_array_push_back(arr, item);
		}
		obs_data_set_array(state, name, arr);
	};
	writeKeys("collapsed", collapsed_);
	writeKeys("expanded_table", expandedTable_);
	if (rightShare_ > 0.0)
		obs_data_set_double(state, "pane_right_share", rightShare_);

	char *path = obs_module_config_path(kStateFile);
	if (path) {
		obs_data_save_json_safe(state, path, "tmp", "bak");
		bfree(path);
	}
}

} // namespace msdui
