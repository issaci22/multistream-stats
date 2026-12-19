// SPDX-License-Identifier: GPL-2.0-or-later
//
// Responsive-layout decisions of the dock (1.1.0), free of Qt so they can be
// unit-tested. All inputs are measured pixel widths (text widths from the
// current font), so the decisions hold at any DPI or font scale.
//
// Hysteresis: a threshold that switches the layout must not flip back when the
// switch itself changes the available width by a scroll bar (content becomes
// shorter -> vertical scroll bar disappears -> viewport grows, or the
// reverse). Switching *into* the roomier layout therefore needs `margin`
// extra pixels; staying in it only needs the plain requirement.
#pragma once

#include <vector>

namespace msd::layout {

// true if `available` satisfies `required`, with hysteresis around `current`.
bool threshold(bool current, int available, int required, int margin);

// Dock shape. Wide (width > height) docks use horizontal space like OBS's
// native Stats dock; tall docks stack vertically.
bool isWide(int width, int height, bool current, int margin);

// Label/value pairs per row of a StatGrid: as many columns as fit (each at
// least `pairWidth` wide, `gap` between columns), at most `maxColumns`, never
// more than there are items, and without an empty last column.
int gridColumns(int width, int pairWidth, int gap, int items, int maxColumns);
// Rows in the tallest column when `items` are filled column by column.
int rowsPerColumn(int items, int columns);

// Output table: [lead][name][cell 0]...[cell k-1] with `spacing` before each
// cell. `cells` are the natural widths of the possible columns in priority
// order; the first `requiredCells` must fit for a table at all.
struct TableInput {
	int width = 0;        // available width
	int lead = 0;         // disclosure arrow + status square incl. spacing
	int spacing = 0;      // between header items
	int nameNatural = 0;  // widest destination name (+ provider word)
	int nameMin = 0;      // names may elide down to this
	std::vector<int> cells;
	int requiredCells = 0;
	int maxPad = 0;       // extra width per column when there is room
};

struct TablePlan {
	bool table = false;
	int columns = 0;   // cells shown (requiredCells..cells.size())
	int nameWidth = 0; // name column width
	int pad = 0;       // added to every shown cell
	bool operator==(const TablePlan &o) const
	{
		return table == o.table && columns == o.columns && nameWidth == o.nameWidth && pad == o.pad;
	}
	bool operator!=(const TablePlan &o) const { return !(*this == o); }
};

TablePlan planTable(const TableInput &in, const TablePlan &current, int margin);

// Width the table needs for its first `cells` columns, with names at their
// minimum (`fullNames` false, the planTable requirement) or natural width.
// 0 if there is nothing to show as a table (no cells measured).
int tableWidth(const TableInput &in, int cells, bool fullNames);

// 1.2.0: the dock's two panes. Left: summary and outputs. Right: OBS
// performance and recording (the native Stats dock's values). They sit side
// by side with a vertical line ("split") only in wide docks, and only when the
// left pane keeps the output table with its required columns next to a
// one-column right pane. The right pane then gets two columns (the native
// grid, half the height) when the left pane still keeps its required columns
// with full output names. Any remaining width goes to the left pane.
// Otherwise the panes stack: left on top, right below.
//
// 1.3.0: the user can drag the vertical line. `rightShare` is then the right
// pane's share of `width` (0 = automatic, as above). The dragged width is
// clamped: the right pane keeps at least its one-column natural width (values
// are never cut off), the left pane at least `leftFloor` (below the table's
// width it shows its outputs as sections, like a narrow dock). The right pane
// uses two columns once the dragged width holds them. Whether the panes are
// split at all is decided as in automatic mode.
struct SplitInput {
	int width = 0;       // available content width
	int gap = 0;         // divider plus the padding on both sides of it
	int leftMin = 0;     // left pane: required table columns, names at their minimum (or the summary, if wider)
	int leftComfort = 0; // left pane: required table columns, full names (or the summary, if wider)
	int rightOne = 0;    // right pane content with one label/value column
	int rightTwo = 0;    // right pane content with two columns
	int leftFloor = 0;   // 1.3.0: smallest left pane width the divider can be dragged to
	double rightShare = 0.0; // 1.3.0: dragged divider position (right pane / width); 0 = automatic
};

struct SplitPlan {
	bool split = false;
	int rightColumns = 0; // 1 or 2 when split
	int rightWidth = 0;   // right pane content width when split
	bool operator==(const SplitPlan &o) const
	{
		return split == o.split && rightColumns == o.rightColumns && rightWidth == o.rightWidth;
	}
	bool operator!=(const SplitPlan &o) const { return !(*this == o); }
};

SplitPlan planSplit(const SplitInput &in, bool wide, const SplitPlan &current, int margin);

} // namespace msd::layout
