#pragma once

#include <QPainter>
#include <QPushButton>
#include <QStyleOptionButton>
#include <QSvgRenderer>

class CTradeActionButton final : public QPushButton
{
public:
	explicit CTradeActionButton(QWidget* parent) : QPushButton(parent)
	{
		setCursor(Qt::PointingHandCursor);
		setFixedSize(64, 28);
		setStyleSheet("QPushButton { color: palette(button-text); background: palette(button); border: 1px solid palette(mid); border-radius: 4px; padding: 0; }"
					  "QPushButton::menu-indicator { image: url(:/images/comb-arrow.svg); width: 16px; height: 16px; subcontrol-origin: padding; subcontrol-position: right center; right: 4px; }"
					  "QPushButton:disabled { color: palette(dark); background: palette(window); border-color: palette(mid); }"
					  "QPushButton:enabled:hover { color: palette(highlighted-text); background: palette(highlight); border-color: palette(highlight); }"
					  "[darkTheme=true] QPushButton:enabled:hover { background: #3a6ef7; border-color: #3a6ef7; }");
	}

	CTradeActionButton(const QString& text, const QString& path, QWidget* parent) : CTradeActionButton(parent)
	{
		setText(text);
		SetToolbarIcon(path);
	}

	void SetToolbarIcon(const QString& path, const QColor& color = QColor("#52769F"))
	{
		setIconSize(QSize(16, 16));
		setIcon(MakeIcon(path, color));
		m_hover_icon = MakeIcon(path, Qt::white);
	}

	static QIcon MakeIcon(const QString& path, const QColor& color)
	{
		QSvgRenderer svg(path);
		QPixmap pixmap(32, 32);
		pixmap.setDevicePixelRatio(2);
		pixmap.fill(Qt::transparent);
		QPainter painter(&pixmap);
		svg.render(&painter, QRectF(0, 0, 16, 16));
		painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
		painter.fillRect(0, 0, 16, 16, color);
		painter.end();
		return QIcon(pixmap);
	}

protected:
	void initStyleOption(QStyleOptionButton* option) const override
	{
		QPushButton::initStyleOption(option);
		if (!m_hover_icon.isNull() && option->state.testFlag(QStyle::State_Enabled) && option->state.testFlag(QStyle::State_MouseOver))
		{
			option->icon = m_hover_icon;
		}
	}

private:
	QIcon m_hover_icon;
};
