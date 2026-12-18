#ifndef XTRADER_COMPONENTS_CUISTYLE_H
#define XTRADER_COMPONENTS_CUISTYLE_H

#include <QColor>
#include <QIcon>
#include <QString>
class QLineEdit;
class QAbstractButton;
class QWidget;

namespace UIStyle
{
	inline constexpr QColor PriceUp{ 255, 50, 50 };
	inline constexpr QColor PriceDownLight{ 21, 151, 21 };
	inline constexpr QColor PriceDownDark{ 0, 230, 0 };

	inline constexpr QColor WindowButtonHoverDark{ 0x3a, 0x6e, 0xf7 };

	QColor PriceDown();

	QString Load(const QString& strResource);
	void Apply(QWidget& widget, const QString& strResource);
	void Refresh(QWidget& widget);
	QPixmap WindowPixmap(const QString& path, const QColor& color, const QSize& size, qreal pixelRatio = 1.0);
	QIcon WindowIcon(const QString& path, const QColor& color);
	QIcon WindowIcon(const QString& path = QStringLiteral(":/ai/x.svg"));

	void SetupWindowButton(QAbstractButton& button, const QString& path = QStringLiteral(":/ai/x.svg"));
	void SetupWindowButton(QAbstractButton& button, const QString& path, const QColor& normalColor, const QColor& hoverColor);

	void SetupSearchField(QLineEdit& field);
} // namespace UIStyle

#endif
