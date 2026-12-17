#include "CUIStyle.h"

#include <QApplication>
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

	QIcon WindowIcon(const QString& path)
	{
		QPixmap pixmap = QIcon(path).pixmap(32, 32);
		QPainter painter(&pixmap);
		painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
		painter.fillRect(pixmap.rect(), QApplication::palette().color(QPalette::ButtonText));
		painter.end();
		return QIcon(pixmap);
	}

	void SetupSearchField(QLineEdit& field)
	{
		field.setProperty("searchField", true);
		field.setFixedHeight(32);
		field.setClearButtonEnabled(true);
		field.addAction(QIcon(QStringLiteral(":/market/search.svg")), QLineEdit::LeadingPosition);
	}
} // namespace UIStyle
