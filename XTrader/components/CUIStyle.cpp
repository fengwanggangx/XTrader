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

	QIcon WindowIcon(const QString& path, const QColor& color)
	{
		QPixmap pixmap = QIcon(path).pixmap(32, 32);
		QPainter painter(&pixmap);
		painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
		painter.fillRect(pixmap.rect(), color);
		painter.end();
		return QIcon(pixmap);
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
		static WindowButtonFilter filter;
		QPalette palette = QApplication::palette();
		QColor hoverColor = 128 > palette.color(QPalette::Window).lightness() ? QColor("#3a6ef7") : palette.color(QPalette::Highlight);
		QIcon normal = WindowIcon(path, palette.color(QPalette::ButtonText));
		QIcon hover = WindowIcon(path, hoverColor);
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
