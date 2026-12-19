// SPDX-License-Identifier: GPL-2.0-or-later
#include "pane-divider.hpp"

#include <QFrame>
#include <QHBoxLayout>
#include <QMouseEvent>

#include <algorithm>

namespace msdui {

PaneDivider::PaneDivider(QWidget *parent) : QWidget(parent)
{
	setObjectName(QStringLiteral("msd-pane-divider"));
	setCursor(Qt::SplitHCursor);
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);

	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	line_ = new QFrame(this);
	line_->setFrameShape(QFrame::VLine);
	line_->setFrameShadow(QFrame::Sunken);
	line_->setFixedWidth(std::max(1, line_->sizeHint().width()));
	line_->setAttribute(Qt::WA_TransparentForMouseEvents);
	layout->addStretch(1);
	layout->addWidget(line_);
	layout->addStretch(1);
}

int PaneDivider::lineWidth() const
{
	return line_->minimumWidth();
}

void PaneDivider::mousePressEvent(QMouseEvent *event)
{
	if (event->button() != Qt::LeftButton) {
		QWidget::mousePressEvent(event);
		return;
	}
	dragging_ = true;
	emit dragStarted(event->position().toPoint().x());
	event->accept();
}

void PaneDivider::mouseMoveEvent(QMouseEvent *event)
{
	if (!dragging_) {
		QWidget::mouseMoveEvent(event);
		return;
	}
	emit dragMoved(event->globalPosition().toPoint().x());
	event->accept();
}

void PaneDivider::mouseReleaseEvent(QMouseEvent *event)
{
	if (!dragging_ || event->button() != Qt::LeftButton) {
		QWidget::mouseReleaseEvent(event);
		return;
	}
	dragging_ = false;
	emit dragFinished();
	event->accept();
}

void PaneDivider::mouseDoubleClickEvent(QMouseEvent *event)
{
	if (event->button() != Qt::LeftButton) {
		QWidget::mouseDoubleClickEvent(event);
		return;
	}
	dragging_ = false;
	emit resetRequested();
	event->accept();
}

} // namespace msdui
