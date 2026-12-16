#include "CMarketDepthWidget.h"
#include "../CUIStyle.h"
#include <QDateTime>
#include <QLocale>
#include <QPainter>

namespace
{
	QString Quantity(qint64 value, bool sign = false)
	{
		QString prefix = sign && 0 < value ? "+" : "";
		if (100000000 <= qAbs(value))
		{
			return prefix + QString::number(value / 1e8, 'f', 2) + "亿";
		}
		if (1000000 <= qAbs(value))
		{
			return prefix + QString::number(value / 1e4, 'f', 1) + "万";
		}
		return prefix + QLocale(QLocale::Chinese).toString(value);
	}
} // namespace

CMarketDepthWidget::CMarketDepthWidget(QWidget* parent) : QWidget(parent)
{
	setFixedHeight(260);
	setToolTip("委比、委差按买卖五档合计计算。各档依次显示价格、挂单量（股）。");
}

void CMarketDepthWidget::SetDepth(const CMarketDepth& depth, double reference, bool online)
{
	bool delayed = !online || depth.m_bStale;
	bool same = m_depth.m_security.m_hq == depth.m_security.m_hq && m_depth.m_security.m_strCode == depth.m_security.m_strCode;
	if (same && !delayed && !m_delayed && 0 < depth.m_nExchangeTime && depth.m_nExchangeTime < m_depth.m_nExchangeTime &&
		QDateTime::fromMSecsSinceEpoch(m_depth.m_nExchangeTime).date() == QDateTime::fromMSecsSinceEpoch(depth.m_nExchangeTime).date())
	{
		return;
	}
	m_delayed = delayed;
	m_depth = depth;
	m_reference = reference;
	update();
}

void CMarketDepthWidget::paintEvent(QPaintEvent*)
{
	QPainter painter(this);
	QFont textFont = font();
	textFont.setPixelSize(12);
	QFont numberFont = textFont;
	numberFont.setBold(true);
	QColor normal = palette().color(QPalette::WindowText);
	bool dark = 128 < normal.lightness();
	const QColor& up = UIStyle::PriceUp;
	const QColor& down = dark ? UIStyle::PriceDownDark : UIStyle::PriceDownLight;
	QColor quantity(dark ? "#02e2f4" : "#13828D");
	QColor muted(dark ? "#9eb3c7" : "#536576");
	QColor line(dark ? "#36516a" : "#cbd6e3");
	int right = width() - 5;
	int priceRight = (43 + right) / 2;
	auto draw = [&](int left, int top, int end, int height, const QString& text, const QColor& color, Qt::Alignment alignment = Qt::AlignRight, bool numeric = true)
	{
		QRect box(left, top, end - left, height);
		painter.save();
		painter.setPen(color);
		painter.setFont(numeric ? numberFont : textFont);
		int pixels = painter.fontMetrics().horizontalAdvance(text);
		if (pixels > box.width())
		{
			QFont fit = painter.font();
			fit.setStretch(qMax(1, 100 * box.width() / pixels));
			painter.setFont(fit);
		}
		painter.drawText(box, alignment | Qt::AlignVCenter, text);
		painter.restore();
	};
	CDepthTotals totals = SummarizeDepth(m_depth);
	double sum = static_cast<double>(totals.m_buy) + totals.m_sell;
	qint64 delta = totals.m_buy - totals.m_sell;
	QColor tone = 0 < delta ? up : 0 > delta ? down
											 : normal;
	painter.fillRect(0, 0, width(), 29, palette().alternateBase());
	painter.fillRect(0, 0, width(), 1, line);
	draw(6, 0, 34, 28, "委比", muted, Qt::AlignLeft, false);
	QString ratio = QString::number(100.0 * delta / qMax(1.0, sum), 'f', 2);
	draw(35, 0, 104, 28, 0 < sum ? (0 < delta ? "+" : "") + ratio + "%" : "--", tone);
	draw(116, 0, 144, 28, "委差", muted, Qt::AlignLeft, false);
	draw(145, 0, right, 28, 0 < sum ? Quantity(delta, true) : "--", tone);
	painter.fillRect(0, 29, width(), 1, line);
	painter.fillRect(0, 144, width(), 1, line);
	painter.fillRect(24, 30, 1, 230, line);
	for (int i = 0; 10 > i; ++i)
	{
		bool buy = 5 <= i;
		int index = buy ? i - 5 : 4 - i;
		int y = 30 + i * 23;
		if (0 == i || 5 == i)
		{
			draw(0, y, 24, 115, buy ? "买\n\n\n盘" : "卖\n\n\n盘", buy ? up : down, Qt::AlignCenter, false);
		}
		draw(25, y, 43, 23, QString::number(index + 1), muted, Qt::AlignCenter);
		const auto& levels = buy ? m_depth.m_bids : m_depth.m_asks;
		CPriceLevel level = index < static_cast<int>(levels.size()) ? levels[index] : CPriceLevel();
		bool valid = 0 < level.m_fPrice && 0 < level.m_nVolume;
		if (valid)
		{
			QColor fill = buy ? up : down;
			fill.setAlpha(38);
			int length = qRound((right - priceRight - 4) * static_cast<double>(level.m_nVolume) / totals.m_maximum);
			painter.fillRect(right + 2 - length, y + 3, length, 17, fill);
		}
		QColor price = normal;
		if (valid && 0 < m_reference && level.m_fPrice != m_reference)
		{
			price = level.m_fPrice > m_reference ? up : down;
		}
		draw(43, y, priceRight, 23, valid ? QString::number(level.m_fPrice, 'f', Exchange::hkex == m_depth.m_security.m_hq ? 3 : 2) : "--", price);
		draw(priceRight + 4, y, right, 23, valid ? Quantity(level.m_nVolume) : "--", valid ? quantity : normal);
	}
}
