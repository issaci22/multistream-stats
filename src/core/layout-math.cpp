// SPDX-License-Identifier: GPL-2.0-or-later
#include "layout-math.hpp"

#include <algorithm>
#include <cmath>

namespace msd::layout {

bool threshold(bool current, int available, int required, int margin)
{
	return current ? available >= required : available >= required + std::max(0, margin);
}

bool isWide(int width, int height, bool current, int margin)
{
	if (width <= 0 || height <= 0)
		return current;
	return threshold(current, width, height + 1, margin);
}

int gridColumns(int width, int pairWidth, int gap, int items, int maxColumns)
{
	if (items <= 1 || maxColumns <= 1 || pairWidth <= 0)
		return 1;
	int cols = (width + gap) / (pairWidth + gap);
	cols = std::clamp(cols, 1, std::min(maxColumns, items));
	// Balance: 7 items in 3 columns would be 3+3+1; prefer as few columns as
	// give the same height (no near-empty last column).
	const int rows = rowsPerColumn(items, cols);
	return (items + rows - 1) / rows;
}

int rowsPerColumn(int items, int columns)
{
	if (items <= 0)
		return 0;
	columns = std::max(1, columns);
	return (items + columns - 1) / columns;
}

TablePlan planTable(const TableInput &in, const TablePlan &current, int margin)
{
	TablePlan plan;
	const int n = (int)in.cells.size();
	const int nameMin = std::min(in.nameMin, in.nameNatural);
	int sum = 0;
	int best = 0;
	int bestSum = 0;
	for (int k = 1; k <= n; ++k) {
		sum += in.cells[(size_t)k - 1];
		const int need = in.lead + nameMin + sum + in.spacing * k;
		// More columns than currently shown need the hysteresis margin;
		// keeping the current ones does not.
		const bool shownNow = current.table && k <= current.columns;
		if (!threshold(shownNow, in.width, need, margin))
			break;
		best = k;
		bestSum = sum;
	}
	if (best < in.requiredCells || best == 0)
		return plan; // stacked

	plan.table = true;
	plan.columns = best;
	const int rest = in.width - in.lead - bestSum - in.spacing * best;
	plan.nameWidth = std::clamp(rest, nameMin, std::max(nameMin, in.nameNatural));
	const int leftover = rest - plan.nameWidth;
	plan.pad = std::clamp(leftover / (best + 1), 0, std::max(0, in.maxPad));
	return plan;
}

int tableWidth(const TableInput &in, int cells, bool fullNames)
{
	const int n = std::min(cells, (int)in.cells.size());
	if (n <= 0)
		return 0;
	int sum = 0;
	for (int k = 0; k < n; ++k)
		sum += in.cells[(size_t)k];
	const int name = fullNames ? in.nameNatural : std::min(in.nameMin, in.nameNatural);
	return in.lead + name + sum + in.spacing * n;
}

SplitPlan planSplit(const SplitInput &in, bool wide, const SplitPlan &current, int margin)
{
	SplitPlan plan;
	if (!wide || in.rightOne <= 0)
		return plan;
	if (!threshold(current.split, in.width, in.leftMin + in.gap + in.rightOne, margin))
		return plan;
	plan.split = true;
	plan.rightColumns = 1;
	plan.rightWidth = in.rightOne;
	if (in.rightShare > 0.0) {
		// Dragged divider (1.3.0).
		const int maxRight = std::max(in.rightOne, in.width - in.gap - std::max(0, in.leftFloor));
		const double wanted = std::min(in.rightShare, 1.0) * (double)in.width;
		int right = std::clamp((int)std::lround(wanted), in.rightOne, maxRight);
		if (in.rightTwo > in.rightOne && in.rightTwo <= maxRight) {
			// Hysteresis: the vertical scroll bar coming and going changes
			// `width` (and so the dragged width) by up to `margin`.
			const bool twoNow = current.split && current.rightColumns == 2;
			if (threshold(twoNow, right, in.rightTwo, margin))
				plan.rightColumns = 2;
		}
		plan.rightWidth = right;
		return plan;
	}
	if (in.rightTwo > in.rightOne) {
		const bool twoNow = current.split && current.rightColumns == 2;
		const int left = std::max(in.leftMin, in.leftComfort);
		if (threshold(twoNow, in.width, left + in.gap + in.rightTwo, margin)) {
			plan.rightColumns = 2;
			plan.rightWidth = in.rightTwo;
		}
	}
	return plan;
}

} // namespace msd::layout
