// SPDX-License-Identifier: GPL-2.0-or-later
//
// 1.3.0: the vertical line between the dock's two panes, draggable. The widget
// covers the whole gap between the panes (the line plus the padding on both
// sides), so it is easy to grab; the line itself is drawn in the middle with
// the same sunken frame as the dock's other separators. It only reports the
// mouse; the dock decides the pane widths (msd::layout::planSplit).
#pragma once

#include <QWidget>

class QFrame;

namespace msdui {

class PaneDivider : public QWidget {
	Q_OBJECT

public:
	explicit PaneDivider(QWidget *parent = nullptr);

	int lineWidth() const; // width of the drawn line alone

signals:
	void dragStarted(int pressX); // x of the press inside the divider
	void dragMoved(int globalX);
	void dragFinished();
	void resetRequested(); // double-click: back to the automatic position

protected:
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
	QFrame *line_ = nullptr;
	bool dragging_ = false;
};

} // namespace msdui
