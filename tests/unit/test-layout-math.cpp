// SPDX-License-Identifier: GPL-2.0-or-later
#include <doctest.h>

#include <core/layout-math.hpp>

using namespace msd::layout;

TEST_CASE("threshold: entering needs the margin, staying does not")
{
	CHECK_FALSE(threshold(false, 100, 100, 17));
	CHECK(threshold(false, 117, 100, 17));
	CHECK(threshold(true, 100, 100, 17));
	CHECK_FALSE(threshold(true, 99, 100, 17));
}

TEST_CASE("isWide: by aspect, with hysteresis")
{
	CHECK_FALSE(isWide(280, 900, false, 17));
	CHECK_FALSE(isWide(480, 700, false, 17));
	CHECK(isWide(1000, 260, false, 17));
	CHECK(isWide(700, 400, false, 17));
	// Square-ish: no flip-flop within one scroll-bar width.
	CHECK_FALSE(isWide(510, 500, false, 17));
	CHECK(isWide(520, 500, false, 17));
	CHECK(isWide(503, 500, true, 17));
	CHECK_FALSE(isWide(499, 500, true, 17));
	// Unknown size keeps the current decision.
	CHECK(isWide(0, 0, true, 17));
}

TEST_CASE("gridColumns: fits, caps, balances")
{
	CHECK(gridColumns(300, 250, 24, 7, 2) == 1);
	CHECK(gridColumns(524, 250, 24, 7, 2) == 2);
	CHECK(gridColumns(523, 250, 24, 7, 2) == 1);
	CHECK(gridColumns(2000, 250, 24, 7, 2) == 2);   // maxColumns
	CHECK(gridColumns(2000, 250, 24, 2, 4) == 2);   // never more than items
	CHECK(gridColumns(2000, 250, 24, 1, 4) == 1);
	CHECK(gridColumns(2000, 100, 10, 5, 4) == 3);   // 4 columns would be 2+2+1+0 -> 3 (2+2+1)
	CHECK(gridColumns(2000, 100, 10, 7, 3) == 3);   // 3+3+1
	CHECK(rowsPerColumn(7, 2) == 4);
	CHECK(rowsPerColumn(7, 3) == 3);
	CHECK(rowsPerColumn(0, 3) == 0);
}

namespace {
TableInput sample(int width)
{
	TableInput in;
	in.width = width;
	in.lead = 40;
	in.spacing = 6;
	in.nameNatural = 160;
	in.nameMin = 80;
	in.cells = {90, 90, 120, 70, 70}; // status, bitrate, dropped, data, duration
	in.requiredCells = 4;
	in.maxPad = 30;
	return in;
}
} // namespace

TEST_CASE("planTable: stacked below the required columns, table above")
{
	// lead 40 + name 80 + 370 + 4*6 = 514 for four columns.
	CHECK_FALSE(planTable(sample(513), {}, 17).table);
	CHECK_FALSE(planTable(sample(520), {}, 17).table); // entering needs the margin
	const TablePlan p = planTable(sample(531), {}, 17);
	CHECK(p.table);
	CHECK(p.columns == 4);
	CHECK(p.nameWidth == 531 - 40 - 370 - 24);
	CHECK(p.pad == 0);
}

TEST_CASE("planTable: hysteresis keeps the table while it still fits")
{
	TablePlan cur = planTable(sample(531), {}, 17);
	REQUIRE(cur.table);
	CHECK(planTable(sample(514), cur, 17).table);
	CHECK_FALSE(planTable(sample(513), cur, 17).table);
}

TEST_CASE("planTable: optional duration column, natural name width, padding")
{
	// Duration: 514 + 70 + 6 = 590, entering needs +17.
	CHECK(planTable(sample(600), {}, 17).columns == 4);
	TablePlan five = planTable(sample(607), {}, 17);
	CHECK(five.columns == 5);
	CHECK(planTable(sample(590), five, 17).columns == 5);
	CHECK(planTable(sample(589), five, 17).columns == 4);

	// Lots of room: name at its natural width, the rest padded (capped).
	const TablePlan wide = planTable(sample(1400), {}, 17);
	CHECK(wide.columns == 5);
	CHECK(wide.nameWidth == 160);
	CHECK(wide.pad == 30);

	// Some room: name grows first, then padding.
	const TablePlan mid = planTable(sample(700), {}, 17);
	CHECK(mid.nameWidth == 160);
	CHECK(mid.pad == (700 - 40 - 440 - 30 - 160) / 6);
}

TEST_CASE("planTable: a short natural name is never padded up to nameMin")
{
	TableInput in = sample(531);
	in.nameNatural = 50;
	const TablePlan p = planTable(in, {}, 17);
	CHECK(p.table);
	CHECK(p.nameWidth == 50);
}

TEST_CASE("tableWidth: the planTable requirement, or with full names")
{
	const TableInput in = sample(0);
	CHECK(tableWidth(in, 4, false) == 514); // lead 40 + name 80 + 370 + 4*6
	CHECK(tableWidth(in, 4, true) == 594);  // name at its natural 160
	CHECK(tableWidth(in, 5, false) == 590);
	CHECK(tableWidth(in, 9, false) == 590); // never more cells than measured
	TableInput none;
	CHECK(tableWidth(none, 4, false) == 0); // nothing to show as a table
	// The same number planTable uses: a table exactly at that width.
	CHECK(planTable(sample(514), planTable(sample(531), {}, 17), 17).table);
}

namespace {
SplitInput panes(int width)
{
	SplitInput in;
	in.width = width;
	in.gap = 20;
	in.leftMin = 514;
	in.leftComfort = 594;
	in.rightOne = 300;
	in.rightTwo = 624;
	return in;
}
} // namespace

TEST_CASE("planSplit: only wide docks with room for the table next to a one-column pane")
{
	// Tall docks always stack.
	CHECK_FALSE(planSplit(panes(2000), false, {}, 17).split);
	// 514 + 20 + 300 = 834; entering needs the margin.
	CHECK_FALSE(planSplit(panes(833), true, {}, 17).split);
	CHECK_FALSE(planSplit(panes(840), true, {}, 17).split);
	const SplitPlan one = planSplit(panes(851), true, {}, 17);
	CHECK(one.split);
	CHECK(one.rightColumns == 1);
	CHECK(one.rightWidth == 300);
	// Hysteresis: stays split down to the plain requirement.
	CHECK(planSplit(panes(834), true, one, 17).split);
	CHECK_FALSE(planSplit(panes(833), true, one, 17).split);
	// No right pane measured yet: stacked.
	SplitInput empty = panes(2000);
	empty.rightOne = 0;
	CHECK_FALSE(planSplit(empty, true, {}, 17).split);
}

TEST_CASE("planSplit: two right columns only when the left keeps full names")
{
	// 594 + 20 + 624 = 1238; entering two columns needs the margin.
	CHECK(planSplit(panes(1250), true, {}, 17).rightColumns == 1);
	const SplitPlan two = planSplit(panes(1255), true, {}, 17);
	CHECK(two.split);
	CHECK(two.rightColumns == 2);
	CHECK(two.rightWidth == 624);
	CHECK(planSplit(panes(1238), true, two, 17).rightColumns == 2);
	const SplitPlan back = planSplit(panes(1237), true, two, 17);
	CHECK(back.split);
	CHECK(back.rightColumns == 1);
	CHECK(back.rightWidth == 300);
	// The summary can be the wider part of the left pane.
	SplitInput wideSummary = panes(1255);
	wideSummary.leftMin = wideSummary.leftComfort = 700;
	CHECK(planSplit(wideSummary, true, {}, 17).rightColumns == 1);
}

namespace {
SplitInput dragged(int width, double share)
{
	SplitInput in = panes(width);
	in.leftFloor = 220;
	in.rightShare = share;
	return in;
}
} // namespace

TEST_CASE("planSplit (1.3.0): a dragged divider sets the right pane's width")
{
	// 1050 wide (the user's dock): automatic is one 300 px column.
	CHECK(planSplit(panes(1050), true, {}, 17).rightWidth == 300);
	// Dragged to 40 %: 420 px, still one column (two need 624).
	const SplitPlan mid = planSplit(dragged(1050, 0.40), true, {}, 17);
	CHECK(mid.split);
	CHECK(mid.rightColumns == 1);
	CHECK(mid.rightWidth == 420);
	// Dragged to 62 %: 651 px, room for two columns (624 + margin 17 = 641).
	const SplitPlan two = planSplit(dragged(1050, 0.62), true, {}, 17);
	CHECK(two.rightColumns == 2);
	CHECK(two.rightWidth == 651);
	// The split decision itself is unchanged: too narrow -> stacked.
	CHECK_FALSE(planSplit(dragged(833, 0.5), true, {}, 17).split);
	CHECK_FALSE(planSplit(dragged(2000, 0.5), false, {}, 17).split);
}

TEST_CASE("planSplit (1.3.0): the dragged width is clamped on both sides")
{
	// Never narrower than the right pane's one-column natural width.
	CHECK(planSplit(dragged(1050, 0.05), true, {}, 17).rightWidth == 300);
	// The left pane keeps at least leftFloor: 1050 - 20 - 220 = 810.
	const SplitPlan max = planSplit(dragged(1050, 0.99), true, {}, 17);
	CHECK(max.rightWidth == 810);
	CHECK(max.rightColumns == 2);
	CHECK(planSplit(dragged(1050, 5.0), true, {}, 17).rightWidth == 810);
	// No room for two columns next to the floor: one column, as wide as allowed.
	const SplitPlan narrow = planSplit(dragged(851, 0.99), true, {}, 17);
	CHECK(narrow.split);
	CHECK(narrow.rightColumns == 1);
	CHECK(narrow.rightWidth == 851 - 20 - 220);
}

TEST_CASE("planSplit (1.3.0): two dragged columns have scroll-bar hysteresis")
{
	// 624 / 1050 = 0.5943: exactly two columns' width, not enough to enter.
	const double edge = 624.0 / 1050.0;
	CHECK(planSplit(dragged(1050, edge), true, {}, 17).rightColumns == 1);
	const SplitPlan two = planSplit(dragged(1050, 0.62), true, {}, 17);
	REQUIRE(two.rightColumns == 2);
	// The scroll bar takes 17 px: the same share now gives 640 px; still two.
	CHECK(planSplit(dragged(1033, 0.62), true, two, 17).rightColumns == 2);
	// Staying needs only two columns' width (no margin)...
	const SplitPlan kept = planSplit(dragged(1050, 630.0 / 1050.0), true, two, 17);
	CHECK(kept.rightColumns == 2);
	CHECK(kept.rightWidth == 630);
	// ...leaving: below it.
	const SplitPlan left = planSplit(dragged(1050, 615.0 / 1050.0), true, two, 17);
	CHECK(left.rightColumns == 1);
	CHECK(left.rightWidth == 615);
}
