#include "CUIStyle.h"

#include <QAbstractButton>
#include <QApplication>
#include <QEvent>
#include <QDebug>
#include <QFile>
#include <QHash>
#include <QIcon>
#include <QLineEdit>
#include <QPainter>
#include <QStyle>
#include <QWidget>

namespace UIStyle
{
	QColor PriceDown()
	{
		return 128 > QApplication::palette().color(QPalette::Window).lightness() ? PriceDownDark : PriceDownLight;
	}

	QString Load(const QString& strResource)
	{
		static QHash<QString, QString> styles;
		QHash<QString, QString>::const_iterator style = styles.constFind(strResource);
		if (styles.constEnd() != style)
		{
			return style.value();
		}
		QFile file(strResource);
		if (!file.open(QIODevice::ReadOnly))
		{
			qWarning() << "Cannot load QSS:" << strResource;
			return QString();
		}
		QString strStyle = QString::fromUtf8(file.readAll());
		styles.insert(strResource, strStyle);
		return strStyle;
	}

	void Apply(QWidget& widget, const QString& strResource)
	{
		QString strStyle = Load(strResource);
		if (widget.styleSheet() != strStyle)
		{
			widget.setStyleSheet(strStyle);
		}
	}

	void Refresh(QWidget& widget)
	{
		widget.style()->unpolish(&widget);
		widget.style()->polish(&widget);
		widget.update();
		for (const auto& child : widget.findChildren<QWidget*>())
		{
			child->style()->unpolish(child);
			child->style()->polish(child);
			child->update();
		}
	}

	QPixmap WindowPixmap(const QString& path, const QColor& color, const QSize& size, qreal pixelRatio)
	{
		QPixmap pixmap = QIcon(path).pixmap(size, pixelRatio);
		QPainter painter(&pixmap);
		painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
		painter.fillRect(pixmap.rect(), color);
		painter.end();
		return pixmap;
	}

	QIcon WindowIcon(const QString& path, const QColor& color)
	{
		return QIcon(WindowPixmap(path, color, QSize(32, 32)));
	}

	QIcon WindowIcon(const QString& path)
	{
		return WindowIcon(path, QApplication::palette().color(QPalette::ButtonText));
	}

	class WindowButtonFilter final : public QObject
	{
	protected:
		bool eventFilter(QObject* object, QEvent* ev) override
		{
			QEvent::Type type = ev->type();
			if ((QEvent::Enter == type) || (QEvent::Leave == type))
			{
				QAbstractButton* button = static_cast<QAbstractButton*>(object);
				button->setIcon(button->property(QEvent::Enter == type ? "hoverIcon" : "normalIcon").value<QIcon>());
			}
			return false;
		}
	};

	void SetupWindowButton(QAbstractButton& button, const QString& path)
	{
		QPalette palette = QApplication::palette();
		QColor hoverColor = 128 > palette.color(QPalette::Window).lightness() ? WindowButtonHoverDark : palette.color(QPalette::Highlight);
		SetupWindowButton(button, path, palette.color(QPalette::ButtonText), hoverColor);
	}

	void SetupWindowButton(QAbstractButton& button, const QString& path, const QColor& normalColor, const QColor& hoverColor)
	{
		static WindowButtonFilter filter;
		QSize size = button.iconSize().expandedTo(QSize(32, 32));
		QIcon normal(WindowPixmap(path, normalColor, size));
		QIcon hover(WindowPixmap(path, hoverColor, size));
		button.setProperty("normalIcon", normal);
		button.setProperty("hoverIcon", hover);
		button.setIcon(button.underMouse() ? hover : normal);
		button.installEventFilter(&filter);
	}

	void SetupSearchField(QLineEdit& field)
	{
		field.setProperty("searchField", true);
		field.setFixedHeight(32);
		field.setClearButtonEnabled(true);
		field.addAction(QIcon(QStringLiteral(":/market/search.svg")), QLineEdit::LeadingPosition);
	}
} // namespace UIStyle
