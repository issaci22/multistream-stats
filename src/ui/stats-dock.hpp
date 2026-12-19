// SPDX-License-Identifier: GPL-2.0-or-later
//
// The "Multi-Stream Statistics" dock widget, in two panes (1.2.0):
//   left   Summary          overall health, outputs, Σ bitrate, Σ network drops
//          Output sections  one collapsible section per displayed destination
//                           (a table with one line per output in wide docks)
//   right  OBS Performance  the native Stats dock's grid, always visible: CPU,
//                           disk space, disk full in, memory | FPS, render
//                           time, rendering lag, encoding lag
//          Recording        OBS's own recording: status, data written,
//                           bitrate, duration
//
// Responsive layout, decided from the scroll viewport's size on every resize
// and snapshot (core/layout-math.hpp, with scroll-bar-width hysteresis):
//   split    wide docks with room for the left pane's output table next to the
//            right pane: left | vertical line | right (right pane in one or,
//            with more room, two columns like the native grid). 1.3.0: the
//            line can be dragged; the position is kept as the right pane's
//            share of the width (dock-state.json), double-click resets it;
//   stacked  otherwise: left pane on top, a horizontal line, right pane below.
// Label/value grids flow into several columns wherever they have the room.
#pragma once

#include "elided-label.hpp"
#include "output-section.hpp"
#include "pane-divider.hpp"
#include "recording-block.hpp"
#include "stat-grid.hpp"
#include "status-indicator.hpp"

#include <core/layout-math.hpp>
#include <obs/stats-collector.hpp>

#include <QPointer>
#include <QTimer>
#include <QWidget>

#include <array>
#include <map>
#include <set>

class QFrame;
class QGridLayout;
class QPushButton;
class QScrollArea;
class QVBoxLayout;

namespace msdui {

class StatsDock : public QWidget {
	Q_OBJECT
	// Read-only probes for the isolated UI tests.
	Q_PROPERTY(int msdLayoutMode READ layoutModeId)   // output list: 0 stacked, 1 table
	Q_PROPERTY(int msdTableColumns READ tableColumns) // cells per output line (table)
	Q_PROPERTY(int msdSplit READ splitId)             // 1.2.0: panes side by side
	Q_PROPERTY(int msdRightColumns READ rightColumnsId) // 1.2.0: performance grid columns as laid out
	Q_PROPERTY(int msdLeftWidth READ leftWidthId)     // 1.2.0: pane widths (diagnostics)
	Q_PROPERTY(int msdRightWidth READ rightWidthId)
	Q_PROPERTY(int msdRightShare READ rightShareId) // 1.3.0: dragged divider, per mille; 0 = automatic
	Q_PROPERTY(int msdWide READ wideId)

public:
	StatsDock(msd::StatsCollector *collector, QWidget *parent = nullptr);
	~StatsDock() override;

	void saveState();

	// OBS sizes a newly added plugin dock from this hint (it adds the dock to
	// the right dock area and floats it, OBSStudioAPI::obs_frontend_add_dock_by_id),
	// so a first-time user gets a ~360 px wide dock. Saved layouts win.
	static constexpr int kDefaultWidth = 360; // logical px; Qt scales for DPI
	QSize sizeHint() const override;

protected:
	bool event(QEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;
	void showEvent(QShowEvent *event) override;
	void hideEvent(QHideEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	void onSnapshot(const msd::DockSnapshot &snapshot);
	void applySummary(const msd::DockSnapshot &snapshot);
	void applySystem(const msd::SystemSnapshot &system);
	void syncSections(const std::vector<msd::RowSnapshot> &rows);
	void setAllExpanded(bool expanded);
	void loadState();
	void scheduleSave();

	void updateResponsiveLayout();
	void placePanes();
	void dragDividerTo(int globalX);
	void finishDividerDrag();
	void resetDivider();
	msd::layout::TableInput tableInput() const;
	TableGeometry computeTableGeometry(msd::layout::TableInput in, int width, int margin);
	void applyTableGeometry(const TableGeometry &geometry);
	bool expandedFor(const QString &key) const;
	int rightNaturalWidth(int columns) const;
	int panePad() const;
	int contentHMargins() const;
	int scrollBarExtent() const;

	int layoutModeId() const { return table_.enabled ? 1 : 0; }
	int tableColumns() const { return table_.enabled ? table_.columns : 0; }
	int splitId() const { return split_.split ? 1 : 0; }
	int rightColumnsId() const;
	int leftWidthId() const;
	int rightWidthId() const;
	int rightShareId() const;
	int wideId() const { return wide_ ? 1 : 0; }

	QPointer<msd::StatsCollector> collector_;

	QScrollArea *scroll_ = nullptr;
	QGridLayout *contentLayout_ = nullptr;
	QWidget *leftPane_ = nullptr;
	QWidget *rightPane_ = nullptr;
	QVBoxLayout *leftLayout_ = nullptr;
	QVBoxLayout *rightLayout_ = nullptr;
	PaneDivider *divider_ = nullptr; // draggable vertical line between the panes (split)
	QFrame *paneSep_ = nullptr; // horizontal line between the panes (stacked)
	QWidget *summaryBlock_ = nullptr;
	QWidget *sectionsBlock_ = nullptr;
	QFrame *sepTop_ = nullptr;

	QVBoxLayout *sectionsLayout_ = nullptr;
	StatusIndicator *healthIndicator_ = nullptr;
	ElidedLabel *healthText_ = nullptr;
	StatGrid *summaryGrid_ = nullptr;
	ElidedLabel *outputsValue_ = nullptr;
	ElidedLabel *bitrateValue_ = nullptr;
	ElidedLabel *droppedValue_ = nullptr;
	ElidedLabel *lastFailureValue_ = nullptr;

	// Output table column headers (table layout only).
	QWidget *tableHeader_ = nullptr;
	QWidget *tableLead_ = nullptr;
	ElidedLabel *tableName_ = nullptr;
	std::array<ElidedLabel *, kTableColumns> tableCells_{};

	// Right pane.
	ElidedLabel *perfTitle_ = nullptr;
	StatGrid *perfGrid_ = nullptr;
	ElidedLabel *cpu_ = nullptr;
	ElidedLabel *disk_ = nullptr;
	ElidedLabel *diskFullIn_ = nullptr;
	ElidedLabel *memory_ = nullptr;
	ElidedLabel *fps_ = nullptr;
	ElidedLabel *renderTime_ = nullptr;
	ElidedLabel *renderLag_ = nullptr;
	ElidedLabel *encodeLag_ = nullptr;
	QFrame *recSep_ = nullptr;
	RecordingBlock *recording_ = nullptr;

	QPushButton *resetButton_ = nullptr;

	std::map<QString, OutputSection *> sections_;
	std::vector<QString> order_;
	std::set<QString> collapsed_;     // stacked layout: sections the user collapsed
	std::set<QString> expandedTable_; // table layout: sections the user expanded
	QTimer saveTimer_;
	bool dirty_ = false;

	// Responsive layout state.
	bool wide_ = false;
	bool inLayoutUpdate_ = false;
	msd::layout::SplitPlan split_;
	int leftWidth_ = 0;
	int splitWidth_ = 0;       // content width of the last split decision
	double rightShare_ = 0.0;  // 1.3.0: dragged divider (right pane / width); 0 = automatic
	int dragOffset_ = 0;       // press position inside the divider
	bool dragMoved_ = false;
	msd::layout::TablePlan tablePlan_;
	TableGeometry table_;
	mutable int contentHMargins_ = -1;
	mutable int scrollBarExtent_ = -1;
};

} // namespace msdui
