#include "CMarketDepthWidget.h"
#include <QPainter>
#include <QLocale>

CMarketDepthWidget::CMarketDepthWidget(QWidget* parent) : QWidget(parent)
{
	setFixedHeight(320);
}

void CMarketDepthWidget::SetDepth(const CMarketDepth& depth, double reference)
{
	m_depth = depth;
	m_reference = reference;
	update();
}

void CMarketDepthWidget::paintEvent(QPaintEvent*)
{
	QPainter painter(this);
	const int right = width() - 8;
	const int volumeLeft = width() / 2;
	QColor normal = palette().color(QPalette::WindowText);
	bool dark = 128 < normal.lightness();
	QColor up(dark ? "#ff515b" : "#c92636"), down(dark ? "#18d39a" : "#00805a");
	QStringList labels = { "一", "二", "三", "四", "五" };
	CDepthTotals totals = SummarizeDepth(m_depth);
	QLocale locale(QLocale::Chinese);
	for (int i = 0; i < 10; ++i)
	{
		bool buy = i >= 5;
		int index = buy ? i - 5 : 4 - i;
		int y = i * 29 + (buy ? 30 : 0);
		const auto& levels = buy ? m_depth.m_bids : m_depth.m_asks;
		CPriceLevel level = index < static_cast<int>(levels.size()) ? levels[index] : CPriceLevel();
		bool valid = level.m_fPrice > 0 && level.m_nVolume > 0;
		if (valid)
		{
			QColor fill = buy ? up : down;
			fill.setAlpha(43);
			int length = qRound((right - volumeLeft) * static_cast<double>(level.m_nVolume) / totals.m_maximum);
			painter.fillRect(right - length, y + 4, length, 21, fill);
		}
		painter.setPen(normal);
		painter.drawText(8, y, 36, 29, Qt::AlignVCenter, (buy ? QStringLiteral("买") : QStringLiteral("卖")) + labels[index]);
		painter.drawText(volumeLeft, y, right - volumeLeft - 3, 29, Qt::AlignRight | Qt::AlignVCenter, valid ? locale.toString(static_cast<qlonglong>(level.m_nVolume)) : "--");
		if (valid && m_reference > 0 && level.m_fPrice != m_reference)
		{
			painter.setPen(level.m_fPrice > m_reference ? up : down);
		}
		painter.drawText(44, y, volumeLeft - 52, 29, Qt::AlignRight | Qt::AlignVCenter, valid ? QString::number(level.m_fPrice, 'f', Exchange::hkex == m_depth.m_security.m_hq ? 3 : 2) : "--");
	}
	double sum = static_cast<double>(totals.m_buy) + totals.m_sell;
	qint64 delta = totals.m_buy - totals.m_sell;
	painter.setPen(normal);
	painter.drawText(8, 144, 108, 28, Qt::AlignVCenter, QString("委比  %1").arg(sum > 0 ? QString::number(100.0 * delta / sum, 'f', 2) + "%" : "--"));
	painter.drawText(116, 144, right - 116, 28, Qt::AlignVCenter | Qt::AlignRight, QString("委差  %1").arg(sum > 0 ? locale.toString(delta) : "--"));
	if (sum > 0)
	{
		int split = 8 + qRound((right - 8) * totals.m_buy / sum);
		painter.fillRect(8, 172, split - 8, 2, up);
		painter.fillRect(split, 172, right - split, 2, down);
	}
}
