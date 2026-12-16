#include "CMarketDepthWidget.h"
#include <QDateTime>
#include <QLocale>
#include <QPainter>
#include <algorithm>

namespace
{
	bool SameLevels(const std::vector<CPriceLevel>& left, const std::vector<CPriceLevel>& right)
	{
		return std::equal(left.begin(), left.end(), right.begin(), right.end(), [](const CPriceLevel& a, const CPriceLevel& b)
		{
			return a.m_fPrice == b.m_fPrice && a.m_nVolume == b.m_nVolume;
		});
	}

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
	setFixedHeight(285);
	setToolTip("委比、委差按买卖五档合计计算。增减为相邻快照同侧同价挂单量的净变化，首次出现或无变化时留空。");
}

void CMarketDepthWidget::SetDepth(const CMarketDepth& depth, double reference, bool online)
{
	bool delayed = !online || depth.m_bStale;
	bool same = m_depth.m_security.m_hq == depth.m_security.m_hq && m_depth.m_security.m_strCode == depth.m_security.m_strCode;
	if (delayed || m_delayed || !same || QDateTime::fromMSecsSinceEpoch(m_depth.m_nExchangeTime).date() != QDateTime::fromMSecsSinceEpoch(depth.m_nExchangeTime).date())
	{
		m_previous = {};
	}
	else if (0 < depth.m_nExchangeTime && depth.m_nExchangeTime < m_depth.m_nExchangeTime)
	{
		return;
	}
	else if (depth.m_nExchangeTime != m_depth.m_nExchangeTime || !SameLevels(m_depth.m_bids, depth.m_bids) || !SameLevels(m_depth.m_asks, depth.m_asks))
	{
		m_previous = m_depth;
	}
	m_delayed = delayed;
	m_depth = depth;
	m_reference = reference;
	update();
}

qint64 CMarketDepthWidget::VolumeChange(bool buy, int index) const
{
	const auto& levels = buy ? m_depth.m_bids : m_depth.m_asks;
	if (0 > index || 5 <= index || static_cast<size_t>(index) >= levels.size())
	{
		return 0;
	}
	const CPriceLevel& current = levels[index];
	if (0 >= current.m_fPrice || 0 >= current.m_nVolume)
	{
		return 0;
	}
	const auto& previous = buy ? m_previous.m_bids : m_previous.m_asks;
	for (size_t i = 0; 5 > i && i < previous.size(); ++i)
	{
		if (previous[i].m_fPrice == current.m_fPrice && 0 < previous[i].m_nVolume)
		{
			return current.m_nVolume - previous[i].m_nVolume;
		}
	}
	return 0;
}

void CMarketDepthWidget::paintEvent(QPaintEvent*)
{
	QPainter painter(this);
	QFont textFont = font();
	textFont.setPixelSize(12);
	painter.setFont(textFont);
	QColor normal = palette().color(QPalette::WindowText);
	bool dark = 128 < normal.lightness();
	QColor up(dark ? "#ff515b" : "#c92636"), down(dark ? "#18d39a" : "#00805a");
	QColor muted(dark ? "#9eb3c7" : "#536576");
	QColor line(dark ? "#203b52" : "#e1e8f0");
	int right = width() - 5;
	int priceRight = right - 132;
	int volumeRight = right - 62;
	auto draw = [&](int left, int top, int end, int height, const QString& text, const QColor& color, Qt::Alignment alignment = Qt::AlignRight)
	{
		QRect box(left, top, end - left, height);
		painter.save();
		painter.setPen(color);
		int pixels = painter.fontMetrics().horizontalAdvance(text);
		if (pixels > box.width())
		{
			QFont fit = textFont;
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
	painter.fillRect(0, 0, width(), 28, palette().alternateBase());
	draw(6, 0, 34, 28, "委比", muted, Qt::AlignLeft);
	QString ratio = QString::number(100.0 * delta / qMax(1.0, sum), 'f', 2);
	draw(35, 0, 104, 28, 0 < sum ? (0 < delta ? "+" : "") + ratio + "%" : "--", tone);
	draw(116, 0, 144, 28, "委差", muted, Qt::AlignLeft);
	draw(145, 0, right, 28, 0 < sum ? Quantity(delta, true) : "--", tone);
	int split = 0 < sum ? qRound(width() * totals.m_buy / sum) : 0;
	painter.fillRect(0, 28, split, 2, up);
	painter.fillRect(split, 28, width() - split, 2, 0 < sum ? down : line);
	draw(3, 30, 43, 24, m_delayed ? "已延迟" : "五档", muted, Qt::AlignCenter);
	draw(44, 30, priceRight, 24, "价格", muted);
	draw(priceRight + 2, 30, volumeRight, 24, "数量（股）", muted);
	draw(volumeRight + 2, 30, right, 24, "增减", muted);
	painter.fillRect(0, 54, width(), 1, line);
	painter.fillRect(0, 169, width(), 1, line);
	painter.fillRect(24, 55, 1, 230, line);
	for (int i = 0; 10 > i; ++i)
	{
		bool buy = 5 <= i;
		int index = buy ? i - 5 : 4 - i;
		int y = 55 + i * 23;
		if (0 == i || 5 == i)
		{
			draw(0, y, 24, 115, buy ? "买\n盘" : "卖\n盘", buy ? up : down, Qt::AlignCenter);
		}
		draw(25, y, 43, 23, QString::number(index + 1), muted, Qt::AlignCenter);
		const auto& levels = buy ? m_depth.m_bids : m_depth.m_asks;
		CPriceLevel level = index < static_cast<int>(levels.size()) ? levels[index] : CPriceLevel();
		bool valid = 0 < level.m_fPrice && 0 < level.m_nVolume;
		if (valid)
		{
			QColor fill = buy ? up : down;
			fill.setAlpha(38);
			int length = qRound((volumeRight - priceRight - 4) * static_cast<double>(level.m_nVolume) / totals.m_maximum);
			painter.fillRect(volumeRight + 2 - length, y + 3, length, 17, fill);
		}
		QColor price = normal;
		if (valid && 0 < m_reference && level.m_fPrice != m_reference)
		{
			price = level.m_fPrice > m_reference ? up : down;
		}
		draw(43, y, priceRight, 23, valid ? QString::number(level.m_fPrice, 'f', Exchange::hkex == m_depth.m_security.m_hq ? 3 : 2) : "--", price);
		draw(priceRight + 4, y, volumeRight, 23, valid ? Quantity(level.m_nVolume) : "--", normal);
		qint64 change = VolumeChange(buy, index);
		if (0 != change)
		{
			draw(volumeRight + 4, y, right, 23, Quantity(change, true), 0 < change ? up : down);
		}
	}
}
