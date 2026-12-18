#pragma once

#include <QAction>
#include <QMenu>
#include <QPainter>

class CThemeMenu final : public QMenu
{
public:
	using QMenu::QMenu;

protected:
	void paintEvent(QPaintEvent* ev) override
	{
		QMenu::paintEvent(ev);

		// Keep the native check indicator and paint the icon in the text padding.
		QPainter painter(this);
		for (QAction* action : actions())
		{
			QRect row = actionGeometry(action);
			if (!row.isEmpty())
			{
				action->icon().paint(&painter, QRect(row.left() + 28, row.top(), 16, row.height()), Qt::AlignCenter);
			}
		}
	}
};
