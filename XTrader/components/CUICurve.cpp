#include "../service/hqmarket/CMarketIndicator.h"
#include "CUICurve.h"
#include "CUIStyle.h"
#include "ui_CUICurve.h"

#include <QwtPlot.h>

#include <QApplication>
#include <QDateTime>
#include <QEvent>
#include <QMouseEvent>
#include <QMap>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QScopedValueRollback>
#include <QTime>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace
{
	constexpr double InvalidValue = std::numeric_limits<double>::quiet_NaN();
	const QColor RisingColor("#f04455");
	const QColor FallingColor("#00b987");

	QColor FinancialColor(double fDifference)
	{
		if (0.0000001 < fDifference)
		{
			return RisingColor;
		}
		if (-0.0000001 > fDifference)
		{
			return FallingColor;
		}
		return qApp->palette().color(QPalette::Text);
	}

	double NiceStep(double fRawStep)
	{
		if (0.0 >= fRawStep)
		{
			return 1.0;
		}
		double fPower = std::pow(10.0, std::floor(std::log10(fRawStep)));
		double fFraction = fRawStep / fPower;
		double fNiceFraction = 10.0;
		if (1.0 >= fFraction)
		{
			fNiceFraction = 1.0;
		}
		else if (2.0 >= fFraction)
		{
			fNiceFraction = 2.0;
		}
		else if (2.5 >= fFraction)
		{
			fNiceFraction = 2.5;
		}
		else if (5.0 >= fFraction)
		{
			fNiceFraction = 5.0;
		}
		return fNiceFraction * fPower;
	}

	QDateTime BarDateTime(const CMarketBar& bar)
	{
		return QDateTime::fromMSecsSinceEpoch(bar.m_nBeginTime);
	}

	QDate BarDate(const CMarketBar& bar)
	{
		return BarDateTime(bar).date();
	}

	bool IsMinuteCurveMode(CurveMode mode)
	{
		return (CurveMode::Minute1 == mode) || (CurveMode::Minute5 == mode) || (CurveMode::Minute15 == mode) || (CurveMode::Minute30 == mode) || (CurveMode::Minute60 == mode);
	}

	int MinutePeriod(CurveMode mode)
	{
		switch (mode)
		{
		case CurveMode::Minute5:
			return 5;
		case CurveMode::Minute15:
			return 15;
		case CurveMode::Minute30:
			return 30;
		case CurveMode::Minute60:
			return 60;
		default:
			return 0;
		}
	}

	int SessionMinute(const QTime& time, bool hk)
	{
		if (hk)
		{
			if (QTime(9, 30) <= time && time <= QTime(12, 0))
			{
				return (std::min)(149, QTime(9, 30).secsTo(time) / 60);
			}
			if (QTime(13, 0) <= time && time <= QTime(16, 0))
			{
				return 150 + (std::min)(179, QTime(13, 0).secsTo(time) / 60);
			}
			return -1;
		}
		if ((QTime(9, 30) <= time) && (QTime(11, 30) >= time))
		{
			return (std::min)(119, QTime(9, 30).secsTo(time) / 60);
		}
		if ((QTime(13, 0) <= time) && (QTime(15, 0) >= time))
		{
			return 120 + (std::min)(119, QTime(13, 0).secsTo(time) / 60);
		}
		return -1;
	}

	class CBarCandleSeriesData final : public QwtSeriesData<QwtOHLCSample>
	{
	public:
		explicit CBarCandleSeriesData(const std::shared_ptr<const std::vector<CMarketBar>>& bars) : m_bars(bars)
		{
		}

		std::size_t size() const override
		{
			return nullptr == m_bars ? 0 : m_bars->size();
		}

		QwtOHLCSample sample(std::size_t nIndex) const override
		{
			const CMarketBar& bar = (*m_bars)[nIndex];
			return QwtOHLCSample(static_cast<double>(nIndex), bar.m_fOpen, bar.m_fHigh, bar.m_fLow, bar.m_fClose);
		}
		QRectF boundingRect() const override
		{
			if ((nullptr == m_bars) || m_bars->empty())
			{
				return QRectF(1.0, 1.0, -2.0, -2.0);
			}
			double fLow = (std::numeric_limits<double>::max)();
			double fHigh = (std::numeric_limits<double>::lowest)();
			for (const CMarketBar& bar : *m_bars)
			{
				fLow = (std::min)(fLow, bar.m_fLow);
				fHigh = (std::max)(fHigh, bar.m_fHigh);
			}
			// QwtPlotTradingCurve exchanges the rectangle axes in vertical orientation.
			return QRectF(fLow, -0.5, fHigh - fLow, static_cast<double>(m_bars->size()));
		}

	private:
		std::shared_ptr<const std::vector<CMarketBar>> m_bars;
	};

	class CFinancialTradingCurve final : public QwtPlotTradingCurve
	{
	public:
		explicit CFinancialTradingCurve(const QString& strTitle) : QwtPlotTradingCurve(strTitle)
		{
			setSymbolStyle(static_cast<SymbolStyle>(UserSymbol));
		}

		void SetColors(const QColor& rising, const QColor& falling)
		{
			m_rising = rising;
			m_falling = falling;
		}

	protected:
		void drawUserSymbol(QPainter* pPainter, SymbolStyle, const QwtOHLCSample& sample, Qt::Orientation orientation, bool, double fSymbolWidth) const override
		{
			bool bRising = sample.close < sample.open;
			pPainter->save();
			pPainter->setPen(QPen(bRising ? m_rising : m_falling, 1.0));
			pPainter->setBrush(bRising ? QBrush(Qt::NoBrush) : QBrush(m_falling));
			drawCandleStick(pPainter, sample, orientation, fSymbolWidth);
			pPainter->restore();
		}

	private:
		QColor m_rising{ RisingColor };
		QColor m_falling{ FallingColor };
	};

	int NearestIndex(const std::vector<double>& positions, double x)
	{
		const auto vIter = std::lower_bound(positions.begin(), positions.end(), x);
		int index = static_cast<int>(vIter - positions.begin());
		if (0 < index && (positions.end() == vIter || x - positions[index - 1] <= *vIter - x))
		{
			--index;
		}
		return index;
	}

	class CColoredHistogram final : public QwtPlotHistogram
	{
	public:
		void SetColors(const QColor& rising, const QColor& falling)
		{
			m_risingColor = rising;
			m_fallingColor = falling;
		}

		void SetBars(const std::shared_ptr<const std::vector<CMarketBar>>& bars, bool bIntraday, double fReferencePrice, const std::vector<double>& positions)
		{
			m_positions = positions;
			m_rising.clear();
			if (nullptr == bars)
			{
				return;
			}
			m_rising.reserve(bars->size());
			QDate previousDate;
			QDate latestDate = bars->empty() ? QDate() : BarDate(bars->back());
			double fPreviousClose = 0.0;
			bool bRising = true;
			for (const CMarketBar& bar : *bars)
			{
				QDate date = BarDate(bar);
				if (date != previousDate)
				{
					if (bIntraday && (date == latestDate) && (0.0 < fReferencePrice))
					{
						fPreviousClose = fReferencePrice;
					}
					else if (!previousDate.isValid())
					{
						fPreviousClose = bIntraday ? bar.m_fClose : bar.m_fOpen;
					}
				}
				double fComparison = bIntraday ? fPreviousClose : bar.m_fOpen;
				if (bar.m_fClose > fComparison)
				{
					bRising = true;
				}
				else if (bar.m_fClose < fComparison)
				{
					bRising = false;
				}
				m_rising.emplace_back(bRising);
				fPreviousClose = bar.m_fClose;
				previousDate = date;
			}
		}

	protected:
		void drawColumn(QPainter* pPainter, const QwtColumnRect& rect, const QwtIntervalSample& sample) const override
		{
			int nIndex = NearestIndex(m_positions, (sample.interval.minValue() + sample.interval.maxValue()) * 0.5);
			QColor color = m_fallingColor;
			if ((0 <= nIndex) && (static_cast<std::size_t>(nIndex) < m_rising.size()))
			{
				color = m_rising[static_cast<std::size_t>(nIndex)] ? m_risingColor : m_fallingColor;
			}
			pPainter->save();
			pPainter->setPen(Qt::NoPen);
			pPainter->setBrush(color);
			pPainter->drawRect(rect.toRect());
			pPainter->restore();
		}

	private:
		std::vector<bool> m_rising;
		std::vector<double> m_positions;
		QColor m_risingColor{ RisingColor };
		QColor m_fallingColor{ FallingColor };
	};

	// Qwt may filter out NaN samples before drawing a polyline. Split explicitly
	// so that missing minutes and overnight breaks never become trades.
	class CSessionCurve final : public QwtPlotCurve
	{
	public:
		using QwtPlotCurve::QwtPlotCurve;

	protected:
		void drawLines(QPainter* painter, const QwtScaleMap& xMap, const QwtScaleMap& yMap, const QRectF& rect, int from, int to) const override
		{
			int start = from;
			for (int i = from; i <= to; ++i)
			{
				if (!std::isfinite(sample(i).y()))
				{
					if (start < i)
					{
						QwtPlotCurve::drawLines(painter, xMap, yMap, rect, start, i - 1);
					}
					start = i + 1;
				}
			}
			if (start <= to)
			{
				QwtPlotCurve::drawLines(painter, xMap, yMap, rect, start, to);
			}
		}
	};

	class CSessionGrid final : public QwtPlotGrid
	{
	public:
		void SetBreak(double position)
		{
			m_break = position;
		}
		void draw(QPainter* painter, const QwtScaleMap& xMap, const QwtScaleMap& yMap, const QRectF& rect) const override
		{
			QwtPlotGrid::draw(painter, xMap, yMap, rect);
			if (0 < m_break)
			{
				painter->save();
				QColor color = majorPen().color();
				color.setAlpha(205);
				painter->setPen(QPen(color, 1, Qt::SolidLine));
				double x = xMap.transform(m_break);
				painter->drawLine(QPointF(x, rect.top()), QPointF(x, rect.bottom()));
				painter->restore();
			}
		}

	private:
		double m_break{ 0 };
	};

	class CTimeScaleDraw final : public QwtScaleDraw
	{
	public:
		void SetLabels(const QMap<double, QString>& labels)
		{
			m_labels = labels;
			invalidateCache();
		}

		QwtText label(double x) const override
		{
			return QwtText(m_labels.value(x));
		}

	private:
		QMap<double, QString> m_labels;
	};

	QString VolumeText(double volume, bool hk)
	{
		double units = hk ? volume : volume / 100.0;
		double factor = 1e8 <= units ? 1e8 : 1e4 <= units ? 1e4
														  : 1;
		QString number = QString::number(units / factor, 'f', 2);
		while (number.endsWith('0'))
		{
			number.chop(1);
		}
		if (number.endsWith('.'))
		{
			number.chop(1);
		}
		return number + (1e8 == factor ? "亿" : 1e4 == factor ? "万"
															  : "") +
			   (hk ? "股" : "手");
	}

	enum class AxisUnit
	{
		Price,
		Percent,
		Volume,
		Indicator,
		Blank
	};

	class CValueScaleDraw final : public QwtScaleDraw
	{
	public:
		void Configure(AxisUnit unit, bool hk, double reference = 0)
		{
			m_unit = unit;
			m_hk = hk;
			m_reference = reference;
			invalidateCache();
		}

		QwtText label(double value) const override
		{
			if (AxisUnit::Blank == m_unit)
			{
				return QwtText();
			}
			if (AxisUnit::Volume == m_unit)
			{
				return QwtText(VolumeText(value, m_hk));
			}
			if (AxisUnit::Percent == m_unit)
			{
				QwtText text(QString("%1%2%").arg(0.0 < value ? "+" : "").arg(value, 0, 'f', 2));
				text.setColor(FinancialColor(value));
				return text;
			}
			if (AxisUnit::Indicator == m_unit)
			{
				QwtText text(QString::number(value, 'f', 3));
				text.setColor(FinancialColor(value));
				return text;
			}
			QwtText text(QString::number(value, 'f', m_hk ? 3 : 2));
			if (0 < m_reference)
			{
				text.setColor(FinancialColor(value - m_reference));
			}
			return text;
		}

	private:
		bool m_hk{ false };
		double m_reference{ 0 };
		AxisUnit m_unit{ AxisUnit::Price };
	};

	void SetupAxes(QwtPlot* plot)
	{
		plot->setAxisScaleDraw(QwtAxis::XBottom, new CTimeScaleDraw());
		for (int axis : { QwtAxis::YLeft, QwtAxis::YRight })
		{
			plot->setAxisScaleDraw(axis, new CValueScaleDraw());
		}
		for (int axis : { QwtAxis::YLeft, QwtAxis::YRight, QwtAxis::XBottom })
		{
			QwtScaleDraw* draw = plot->axisScaleDraw(axis);
			draw->enableComponent(QwtAbstractScaleDraw::Ticks, false);
			draw->enableComponent(QwtAbstractScaleDraw::Backbone, false);
			draw->setSpacing(3);
		}
	}

	class CCurvePicker final : public QwtPlotPicker
	{
	public:
		explicit CCurvePicker(QWidget* pCanvas) : QwtPlotPicker(QwtAxis::XBottom, QwtAxis::YLeft, CrossRubberBand, ActiveOnly, pCanvas)
		{
			setStateMachine(new QwtPickerTrackerMachine());
		}
		void SetBars(const std::shared_ptr<const std::vector<CMarketBar>>& bars, CurveMode mode, const std::vector<double>& positions, bool hk)
		{
			m_bars = bars;
			m_positions = positions;
			m_hk = hk;
			m_mode = mode;
		}
		QwtText trackerTextF(const QPointF& point) const override
		{
			if ((nullptr == m_bars) || m_bars->empty())
			{
				return QwtText();
			}
			int nIndex = NearestIndex(m_positions, point.x());
			if (CurveMode::Intraday == m_mode && 0.51 < std::abs(m_positions[nIndex] - point.x()))
			{
				return QwtText();
			}
			const CMarketBar& bar = (*m_bars)[static_cast<std::size_t>(nIndex)];
			QDateTime time = BarDateTime(bar);
			QString strText;
			if (CurveMode::Intraday == m_mode)
			{
				strText = QString("%1\n价格 %2\n成交量 %3").arg(time.toString("yyyy-MM-dd HH:mm")).arg(bar.m_fClose, 0, 'f', m_hk ? 3 : 2).arg(VolumeText(bar.m_nVolume, m_hk));
			}
			else
			{
				strText = QString("%1\n开 %2  高 %3\n低 %4  收 %5\n成交量 %6")
							  .arg(time.toString(IsMinuteCurveMode(m_mode) ? "yyyy-MM-dd HH:mm" : "yyyy-MM-dd"))
							  .arg(bar.m_fOpen, 0, 'f', m_hk ? 3 : 2)
							  .arg(bar.m_fHigh, 0, 'f', m_hk ? 3 : 2)
							  .arg(bar.m_fLow, 0, 'f', m_hk ? 3 : 2)
							  .arg(bar.m_fClose, 0, 'f', m_hk ? 3 : 2)
							  .arg(VolumeText(bar.m_nVolume, m_hk));
			}
			QPalette palette = qApp->palette();
			QColor background = palette.color(QPalette::Base);
			background.setAlpha(238);
			QwtText text(strText);
			text.setBackgroundBrush(background);
			text.setBorderPen(QPen(palette.color(QPalette::Mid)));
			text.setColor(palette.color(QPalette::Text));
			return text;
		}

	private:
		std::shared_ptr<const std::vector<CMarketBar>> m_bars;
		CurveMode m_mode{ CurveMode::Day };
		std::vector<double> m_positions;
		bool m_hk{ false };
	};

	QVector<QPointF> MovingAveragePoints(const std::shared_ptr<const std::vector<CMarketBar>>& fullBars, const std::shared_ptr<const std::vector<CMarketBar>>& visibleBars, std::size_t nPeriod)
	{
		QVector<QPointF> points;
		if ((nullptr == fullBars) || (nullptr == visibleBars) || visibleBars->empty() || (0 == nPeriod))
		{
			return points;
		}
		auto vIter = std::lower_bound(fullBars->begin(), fullBars->end(), visibleBars->front().m_nBeginTime, [](const CMarketBar& bar, std::int64_t nTime)
		{
			return bar.m_nBeginTime < nTime;
		});
		std::size_t nStart = static_cast<std::size_t>(std::distance(fullBars->begin(), vIter));
		std::vector<double> prefix(fullBars->size() + 1, 0.0);
		std::size_t nSize = fullBars->size();
		for (std::size_t nIndex = 0; nSize > nIndex; ++nIndex)
		{
			prefix[nIndex + 1] = prefix[nIndex] + (*fullBars)[nIndex].m_fClose;
		}
		std::size_t nVisibleSize = visibleBars->size();
		points.reserve(static_cast<int>(nVisibleSize));
		for (std::size_t nIndex = 0; nVisibleSize > nIndex; ++nIndex)
		{
			std::size_t nFullIndex = nStart + nIndex;
			double fValue = InvalidValue;
			if (nPeriod <= nFullIndex + 1)
			{
				fValue = (prefix[nFullIndex + 1] - prefix[nFullIndex + 1 - nPeriod]) / static_cast<double>(nPeriod);
			}
			points.emplace_back(static_cast<double>(nIndex), fValue);
		}
		return points;
	}
} // namespace

CUICurve::CUICurve(QWidget* pParent) : QWidget(pParent), m_ui(std::make_unique<Ui::CUICurveClass>()), m_bars(std::make_shared<const std::vector<CMarketBar>>())
{
	m_ui->setupUi(this);
	InitializePlots();
}

CUICurve::~CUICurve() = default;

void CUICurve::SetMode(CurveMode mode)
{
	if (mode == m_mode)
	{
		return;
	}
	m_mode = mode;
	Refresh();
}

CurveMode CUICurve::GetMode() const noexcept
{
	return m_mode;
}

bool CUICurve::IsMinuteMode() const noexcept
{
	return IsMinuteCurveMode(m_mode);
}

void CUICurve::SetIntradayDays(int nDays)
{
	if (nDays != m_nIntradayDays)
	{
		m_span = 0;
	}
	m_nIntradayDays = (std::clamp)(nDays, 1, 10);
	if (CurveMode::Intraday == m_mode)
	{
		Refresh();
	}
}

int CUICurve::AvailableTradingDays() const
{
	int nDays = 0;
	QDate previous;
	for (const CMarketBar& bar : *m_bars)
	{
		QDate date = BarDate(bar);
		if (date != previous)
		{
			previous = date;
			++nDays;
		}
	}
	return nDays;
}

void CUICurve::SetHongKong(bool enabled)
{
	m_hong_kong = enabled;
}

void CUICurve::SetReferencePrice(double fPrice, double high, double low)
{
	if (m_fReferencePrice == fPrice && high == m_daily_high && low == m_daily_low)
	{
		return;
	}
	if (m_fReferencePrice != fPrice)
	{
		m_span = 0;
	}
	m_daily_high = high;
	m_daily_low = low;
	m_fReferencePrice = fPrice;
	if (CurveMode::Intraday == m_mode)
	{
		Refresh();
	}
}

void CUICurve::SetBars(const std::vector<CMarketBar>& bars)
{
	std::shared_ptr<std::vector<CMarketBar>> values = std::make_shared<std::vector<CMarketBar>>(bars);
	if ((CurveMode::Intraday == m_mode) || IsMinuteCurveMode(m_mode))
	{
		values->erase(std::remove_if(values->begin(), values->end(), [this](const CMarketBar& bar)
		{
			return 0 > SessionMinute(BarDateTime(bar).time(), m_hong_kong);
		}),
			values->end());
	}
	std::sort(values->begin(), values->end(), [](const CMarketBar& left, const CMarketBar& right)
	{
		return left.m_nBeginTime < right.m_nBeginTime;
	});
	m_bars = std::move(values);
	Refresh();
}

void CUICurve::Clear()
{
	m_span = 0;
	if (!m_detail)
	{
		m_ranges.clear();
	}
	m_bars = std::make_shared<const std::vector<CMarketBar>>();
	Refresh();
}

void CUICurve::InitializePlots()
{
	m_ui->plotLayout->setSpacing(1);
	m_ui->plotLayout->setStretch(0, 3);
	m_pPricePlot = m_ui->pricePlot;
	m_pVolumePlot = m_ui->volumePlot;
	m_pPricePlot->canvas()->setObjectName("curveCanvas");
	m_pVolumePlot->canvas()->setObjectName("curveCanvas");
	m_pVolumePlot->setAxisMaxMajor(QwtAxis::YLeft, 2);
	m_pVolumePlot->setAxisMaxMinor(QwtAxis::YLeft, 0);
	m_pTradingCurve = new CFinancialTradingCurve("K线");
	m_pTradingCurve->setMinSymbolWidth(1.0);
	m_pTradingCurve->setMaxSymbolWidth(9.0);
	m_pTradingCurve->attach(m_pPricePlot);
	m_pIntradayCurve = new CSessionCurve("价格");
	m_pIntradayCurve->setPen(QPen(QColor("#3187f5"), 1.35));
	m_pIntradayCurve->attach(m_pPricePlot);
	m_pAverageCurve = new CSessionCurve("均价");
	m_pAverageCurve->setPen(QPen(QColor("#e5a900"), 1.15));
	m_pAverageCurve->attach(m_pPricePlot);
	QwtPlotCurve** movingAverages[] = { &m_pMovingAverage5, &m_pMovingAverage10, &m_pMovingAverage20, &m_pMovingAverage60 };
	int periods[] = { 5, 10, 20, 60 };
	QColor colors[] = { QColor("#48a9e6"), QColor("#e5a900"), QColor("#ec49d8"), QColor("#16ad64") };
	for (int nIndex = 0; 4 > nIndex; ++nIndex)
	{
		*movingAverages[nIndex] = new QwtPlotCurve(QString("MA%1").arg(periods[nIndex]));
		(*movingAverages[nIndex])->setPen(QPen(colors[nIndex], 1.0));
		(*movingAverages[nIndex])->attach(m_pPricePlot);
	}
	CColoredHistogram* pVolume = new CColoredHistogram();
	pVolume->setTitle("成交量");
	pVolume->attach(m_pVolumePlot);
	m_pVolumeCurve = pVolume;
	m_pPriceGrid = new CSessionGrid();
	m_pPriceGrid->enableX(true);
	m_pPriceGrid->enableY(true);
	m_pPriceGrid->attach(m_pPricePlot);
	m_pVolumeGrid = new CSessionGrid();
	m_pVolumeGrid->enableX(true);
	m_pVolumeGrid->enableY(true);
	m_pVolumeGrid->attach(m_pVolumePlot);
	SetupAxes(m_pPricePlot);
	SetupAxes(m_pVolumePlot);
	m_pPriceGrid->enableXMin(true);
	m_pVolumeGrid->enableXMin(true);
	m_pHighMarker = new QwtPlotMarker();
	m_pHighMarker->setZ(90.0);
	m_pHighMarker->setVisible(false);
	m_pHighMarker->attach(m_pPricePlot);
	m_pLowMarker = new QwtPlotMarker();
	m_pLowMarker->setZ(90.0);
	m_pLowMarker->setVisible(false);
	m_pLowMarker->attach(m_pPricePlot);
	m_pPicker = new CCurvePicker(m_pPricePlot->canvas());
	m_pPicker->setRubberBand(QwtPicker::NoRubberBand);
	m_pPriceVerticalMarker = new QwtPlotMarker();
	m_pPriceVerticalMarker->setLineStyle(QwtPlotMarker::VLine);
	m_pPriceVerticalMarker->setZ(100.0);
	m_pPriceVerticalMarker->setVisible(false);
	m_pPriceVerticalMarker->attach(m_pPricePlot);
	m_pPriceHorizontalMarker = new QwtPlotMarker();
	m_pPriceHorizontalMarker->setLineStyle(QwtPlotMarker::HLine);
	m_pPriceHorizontalMarker->setZ(100.0);
	m_pPriceHorizontalMarker->setVisible(false);
	m_pPriceHorizontalMarker->attach(m_pPricePlot);
	m_pVolumeMarker = new QwtPlotMarker();
	m_pVolumeMarker->setLineStyle(QwtPlotMarker::VLine);
	m_pVolumeMarker->setZ(100.0);
	m_pVolumeMarker->setVisible(false);
	m_pVolumeMarker->attach(m_pVolumePlot);
	m_pPricePlot->canvas()->setMouseTracking(true);
	m_pVolumePlot->canvas()->setMouseTracking(true);
	m_pPricePlot->canvas()->installEventFilter(this);
	m_pVolumePlot->canvas()->installEventFilter(this);
	m_pPricePlot->axisWidget(QwtAxis::YRight)->installEventFilter(this);
	QwtPlotPanner* pPanner = new QwtPlotPanner(m_pPricePlot->canvas());
	pPanner->setOrientations(Qt::Horizontal);
	QwtPlotMagnifier* pMagnifier = new QwtPlotMagnifier(m_pPricePlot->canvas());
	pMagnifier->setAxisEnabled(QwtAxis::YLeft, false);
	pMagnifier->setAxisEnabled(QwtAxis::YRight, false);
	pMagnifier->setAxisEnabled(QwtAxis::XTop, false);
	connect(m_pPricePlot->axisWidget(QwtAxis::XBottom), &QwtScaleWidget::scaleDivChanged, this, [this]()
	{
		if (m_refreshing || m_bSynchronizingScale || nullptr == m_hoverBars || m_hoverBars->empty())
		{
			return;
		}
		const QwtScaleDiv& axis = m_pPricePlot->axisScaleDiv(QwtAxis::XBottom);
		if (CurveMode::Intraday != m_mode)
		{
			m_ranges.insert(RangeKey(), { axis.lowerBound(), axis.upperBound() });
		}
		ScheduleAxes();
	});
	ApplyPalette();
}

void CUICurve::changeEvent(QEvent* pEvent)
{
	QWidget::changeEvent(pEvent);
	if ((QEvent::PaletteChange == pEvent->type()) || (QEvent::StyleChange == pEvent->type()) || (QEvent::FontChange == pEvent->type()))
	{
		SchedulePaletteUpdate();
	}
}

bool CUICurve::eventFilter(QObject* pObject, QEvent* pEvent)
{
	bool bPriceCanvas = pObject == m_pPricePlot->canvas();
	bool bVolumeCanvas = pObject == m_pVolumePlot->canvas();
	if (bPriceCanvas || bVolumeCanvas || (nullptr != m_macd && pObject == m_macd->canvas()))
	{
		if (QEvent::Leave == pEvent->type())
		{
			HideCrosshair();
		}
		else if ((QEvent::MouseMove == pEvent->type()) && (nullptr != m_hoverBars) && !m_hoverBars->empty())
		{
			QMouseEvent* pMouse = static_cast<QMouseEvent*>(pEvent);
			QwtPlot* pPlot = bPriceCanvas ? m_pPricePlot : bVolumeCanvas ? m_pVolumePlot
																		 : m_macd;
			double x = pPlot->invTransform(QwtAxis::XBottom, pMouse->position().x());
			int nIndex = NearestIndex(m_positions, x);
			if (CurveMode::Intraday == m_mode && 0.51 < std::abs(m_positions[nIndex] - x))
			{
				HideCrosshair();
				return false;
			}
			double fPrice = bPriceCanvas ? m_pPricePlot->invTransform(QwtAxis::YLeft, pMouse->position().y()) : (*m_hoverBars)[static_cast<std::size_t>(nIndex)].m_fClose;
			bool bIndexChanged = nIndex != m_nHoverIndex;
			if (bIndexChanged || (0.0001 < std::abs(fPrice - m_fHoverPrice)))
			{
				m_nHoverIndex = nIndex;
				m_fHoverPrice = fPrice;
				m_pPriceVerticalMarker->setXValue(m_positions[nIndex]);
				m_pPriceHorizontalMarker->setYValue(fPrice);
				m_pVolumeMarker->setXValue(m_positions[nIndex]);
				m_pPriceVerticalMarker->setVisible(true);
				m_pPriceHorizontalMarker->setVisible(true);
				m_pVolumeMarker->setVisible(true);
				if (nullptr != m_cursor && !m_macd->isHidden())
				{
					m_cursor->setXValue(m_positions[nIndex]);
					m_cursor->setVisible(true);
					m_macd->replot();
				}
				m_pPricePlot->replot();
				if (bIndexChanged)
				{
					m_pVolumePlot->replot();
				}
			}
		}
	}
	return QWidget::eventFilter(pObject, pEvent);
}

void CUICurve::HideCrosshair()
{
	if (-1 == m_nHoverIndex)
	{
		return;
	}
	m_nHoverIndex = -1;
	if (nullptr != m_cursor)
	{
		m_cursor->setVisible(false);
		m_macd->replot();
	}
	m_pPriceVerticalMarker->setVisible(false);
	m_pPriceHorizontalMarker->setVisible(false);
	m_pVolumeMarker->setVisible(false);
	m_pPricePlot->replot();
	m_pVolumePlot->replot();
}

void CUICurve::SchedulePaletteUpdate()
{
	if (m_bPaletteUpdatePending)
	{
		return;
	}
	m_bPaletteUpdatePending = true;
	QTimer::singleShot(0, this, [this]()
	{
		m_bPaletteUpdatePending = false;
		ApplyPalette();
	});
}

void CUICurve::ApplyPalette()
{
	if (m_bApplyingPalette || (nullptr == m_pPricePlot) || (nullptr == m_pVolumePlot))
	{
		return;
	}
	QScopedValueRollback<bool> paletteGuard(m_bApplyingPalette, true);
	QPalette palette = qApp->palette();
	QColor background = palette.color(QPalette::Base);
	QColor foreground = palette.color(QPalette::Text);
	bool bDark = 128 > background.lightness();
	if (m_detail)
	{
		if (bDark)
		{
			background = palette.color(QPalette::Window);
			palette.setColor(QPalette::Base, background);
		}
		m_pIntradayCurve->setPen(QPen(bDark ? QColor("#edf0f4") : QColor("#2464bd"), 1.4));
		m_pAverageCurve->setPen(QPen(bDark ? QColor("#ffbf49") : QColor("#ba7800"), 1.3));
	}
	QColor rising = bDark ? QColor("#ff4141") : RisingColor;
	QColor falling = bDark ? QColor("#00d9df") : QColor("#159b35");
	if (m_detail && bDark)
	{
		rising = QColor("#ff515b");
		falling = QColor("#18d39a");
	}
	static_cast<CFinancialTradingCurve*>(m_pTradingCurve)->SetColors(rising, falling);
	static_cast<CColoredHistogram*>(m_pVolumeCurve)->SetColors(rising, falling);
	QColor priceColors[] = {
		bDark ? QColor("#f4f4f4") : QColor("#0088ad"),
		bDark ? QColor("#ffe900") : QColor("#a00980"),
		QColor("#ea42dc"),
		bDark ? QColor("#16dc38") : QColor("#157733")
	};
	QwtPlotCurve* priceAverages[] = { m_pMovingAverage5, m_pMovingAverage10, m_pMovingAverage20, m_pMovingAverage60 };
	for (int nIndex = 0; 4 > nIndex; ++nIndex)
	{
		priceAverages[nIndex]->setPen(QPen(priceColors[nIndex], 1.15));
	}
	QwtText highLabel = m_pHighMarker->label();
	QwtText lowLabel = m_pLowMarker->label();
	highLabel.setColor(foreground);
	lowLabel.setColor(foreground);
	m_pHighMarker->setLabel(highLabel);
	m_pLowMarker->setLabel(lowLabel);
	QColor grid = palette.color(QPalette::Mid);
	grid.setAlpha(95);
	QColor crosshair = foreground;
	crosshair.setAlpha(160);
	QPen crosshairPen(crosshair, 1.0, Qt::DashLine);
	m_pPriceVerticalMarker->setLinePen(crosshairPen);
	m_pPriceHorizontalMarker->setLinePen(crosshairPen);
	m_pVolumeMarker->setLinePen(crosshairPen);
	m_pTradingCurve->setSymbolPen(foreground, 1.0);
	grid.setAlpha(145);
	m_pPriceGrid->setMajorPen(QPen(grid, 0.8, Qt::DashLine));
	m_pPriceGrid->setMinorPen(QPen(grid, 0.6, Qt::DotLine));
	m_pVolumeGrid->setMinorPen(QPen(grid, 0.6, Qt::DotLine));
	if (m_macd)
	{
		for (QwtPlotItem* item : m_macd->itemList(QwtPlotItem::Rtti_PlotGrid))
		{
			QwtPlotGrid* indicatorGrid = static_cast<QwtPlotGrid*>(item);
			indicatorGrid->setMajorPen(m_pPriceGrid->majorPen());
			indicatorGrid->setMinorPen(m_pPriceGrid->minorPen());
		}
	}
	m_pVolumeGrid->setMajorPen(QPen(grid, 0.8, Qt::DashLine));
	QString strStyle = UIStyle::Load(":/styles/curve.qss").arg(palette.color(QPalette::Window).name(), foreground.name(), background.name());
	if (styleSheet() != strStyle)
	{
		setStyleSheet(strStyle);
	}
	for (QwtPlot* pPlot : { m_pPricePlot, m_pVolumePlot, m_macd })
	{
		if (nullptr == pPlot)
		{
			continue;
		}
		pPlot->setPalette(palette);
		pPlot->setAutoFillBackground(true);
		if (m_detail)
		{
			QWidget* canvas = pPlot->canvas();
			const QString canvasStyle = QStringLiteral("background-color: %1;").arg(background.name());
			if (canvas->styleSheet() != canvasStyle)
			{
				canvas->setStyleSheet(canvasStyle);
			}
		}
		pPlot->setCanvasBackground(background);
		for (int nAxis = 0; QwtAxis::AxisPositions > nAxis; ++nAxis)
		{
			QwtScaleWidget* pAxis = pPlot->axisWidget(nAxis);
			pAxis->setPalette(palette);
			pAxis->setAutoFillBackground(true);
		}
		pPlot->replot();
	}
	AlignAxes();
}

void CUICurve::AlignAxes()
{
	QList<QwtPlot*> plots{ m_pPricePlot, m_pVolumePlot };
	if (m_macd && !m_macd->isHidden())
	{
		plots.append(m_macd);
	}
	for (QwtPlot* plot : plots)
	{
		plot->updateAxes();
	}
	for (int axis : { QwtAxis::YLeft, QwtAxis::YRight })
	{
		double extent = 0;
		for (QwtPlot* plot : plots)
		{
			QwtScaleDraw* draw = plot->axisScaleDraw(axis);
			draw->setMinimumExtent(0);
			extent = qMax(extent, draw->extent(plot->axisWidget(axis)->font()));
		}
		for (QwtPlot* plot : plots)
		{
			plot->axisScaleDraw(axis)->setMinimumExtent(extent);
		}
	}
	for (QwtPlot* plot : plots)
	{
		plot->updateLayout();
		plot->replot();
	}
}

void CUICurve::ScheduleAxes()
{
	if (m_axes_pending)
	{
		return;
	}
	m_axes_pending = true;
	QTimer::singleShot(0, this, [this]()
	{
		m_axes_pending = false;
		UpdateAxes();
	});
}

void CUICurve::resizeEvent(QResizeEvent* ev)
{
	QWidget::resizeEvent(ev);
	ScheduleAxes();
}

int CUICurve::IndexAt(double x) const
{
	return NearestIndex(m_positions, x);
}

namespace
{
	void SetVertical(QwtPlot* plot, const QwtScaleDiv& scale, AxisUnit unit, bool hk, double reference = 0)
	{
		for (int axis : { QwtAxis::YLeft, QwtAxis::YRight })
		{
			static_cast<CValueScaleDraw*>(plot->axisScaleDraw(axis))->Configure(unit, hk, reference);
			plot->setAxisScaleDiv(axis, scale);
		}
	}

	QwtScaleDiv LinearScale(double low, double high, int count)
	{
		QList<double> ticks;
		for (int i = 0; i <= count; ++i)
		{
			ticks.append(low + (high - low) * i / count);
		}
		return QwtScaleDiv(low, high, {}, {}, ticks);
	}
} // namespace

void CUICurve::UpdateAxes()
{
	if (!m_hoverBars)
	{
		return;
	}
	QScopedValueRollback<bool> guard(m_bSynchronizingScale, true);
	const auto& bars = *m_hoverBars;
	const int size = static_cast<int>(bars.size());
	const bool intraday = CurveMode::Intraday == m_mode;
	const bool macd = m_macd && m_indicators[4];
	if (m_macd)
	{
		m_macd->setVisible(macd);
	}
	if (QwtPlotPanner* panner = m_pPricePlot->canvas()->findChild<QwtPlotPanner*>())
	{
		panner->setEnabled(!intraday);
	}
	if (QwtPlotMagnifier* magnifier = m_pPricePlot->canvas()->findChild<QwtPlotMagnifier*>())
	{
		magnifier->setEnabled(!intraday);
	}
	const int width = qMax(1, m_pPricePlot->canvas()->width());
	double left = -0.5, right = size - 0.5;
	QMap<double, QString> labels;
	QList<double> minor;
	if (intraday)
	{
		const int duration = m_hong_kong ? 330 : 240;
		left = 0;
		right = duration;
		if (1 == m_nIntradayDays)
		{
			labels = { { 0, "09:30" }, { 60, "10:30" }, { m_hong_kong ? 150.0 : 120.0, m_hong_kong ? "12:00" : "11:30" }, { m_hong_kong ? 240.0 : 180.0, "14:00" }, { right, m_hong_kong ? "16:00" : "15:00" } };
			for (int i = 30; i < duration; i += 30)
			{
				if (!labels.contains(i))
				{
					minor.append(i);
				}
			}
		}
		else
		{
			int day = 0;
			for (int i = 0; i < size; ++i)
			{
				if (0 == i || BarDate(bars[i]) != BarDate(bars[i - 1]))
				{
					if (0 < day)
					{
						minor.append(day * duration);
					}
					labels.insert((day + 0.5) * duration, BarDate(bars[i]).toString("MM-dd"));
					++day;
				}
			}
			right = qMax(1, day) * duration;
		}
	}
	else
	{
		double span = qMax(5, width / 7);
		const auto it = m_ranges.constFind(RangeKey());
		if (m_ranges.constEnd() != it)
		{
			span = qMax(5.0, it->second - it->first);
			right = it->second;
		}
		span = qMin(span, double(qMax(1, size)));
		right = qBound(span - 0.5, right, qMax(0.5, size - 0.5));
		left = right - span;
		int step = qMax(1, qCeil(span * (IsMinuteMode() ? 120 : 86) / width));
		int start = qMax(0, qCeil(left + step * 0.45));
		for (int i = start; i < size && i < right - step * 0.4; i += step)
		{
			QDateTime date = BarDateTime(bars[i]);
			QString format = "MM-dd";
			if (IsMinuteMode())
			{
				format = "MM-dd HH:mm";
			}
			else if (CurveMode::Year == m_mode)
			{
				format = "yyyy";
			}
			else if (CurveMode::Day != m_mode && CurveMode::Week != m_mode)
			{
				format = "yyyy-MM";
			}
			else if (0 == i || i < step || date.date().year() != BarDate(bars[i - step]).year())
			{
				format = "yyyy-MM-dd";
			}
			labels.insert(i, date.toString(format));
		}
	}
	QwtScaleDiv horizontal(left, right, minor, {}, labels.keys());
	for (QwtPlot* plot : { m_pPricePlot, m_pVolumePlot, m_macd })
	{
		if (!plot)
		{
			continue;
		}
		for (QwtPlotItem* item : plot->itemList(QwtPlotItem::Rtti_PlotGrid))
		{
			if (CSessionGrid* grid = dynamic_cast<CSessionGrid*>(item))
			{
				grid->SetBreak(intraday && 1 == m_nIntradayDays ? (m_hong_kong ? 150 : 120) : 0);
			}
		}
		plot->enableAxis(QwtAxis::YLeft, intraday);
		plot->enableAxis(QwtAxis::YRight, true);
		plot->enableAxis(QwtAxis::XBottom, plot == (macd ? m_macd : m_pVolumePlot));
		static_cast<CTimeScaleDraw*>(plot->axisScaleDraw(QwtAxis::XBottom))->SetLabels(labels);
		plot->setAxisScaleDiv(QwtAxis::XBottom, horizontal);
	}
	int first = intraday ? 0 : qMax(0, qCeil(left));
	int end = intraday ? size : qMin(size, qFloor(right) + 1);
	double high = 0, low = std::numeric_limits<double>::max(), volume = 0;
	int hi = first, lo = first;
	for (int i = first; i < end; ++i)
	{
		const CMarketBar& bar = bars[i];
		double top = intraday ? bar.m_fClose : bar.m_fHigh;
		double bottom = intraday ? bar.m_fClose : bar.m_fLow;
		if (top > high)
		{
			hi = i;
			high = top;
		}
		if (0 < bottom && bottom < low)
		{
			lo = i;
			low = bottom;
		}
		volume = qMax(volume, double(bar.m_nVolume));
	}
	int height = qMax(1, m_pPricePlot->canvas()->height());
	const double tick = m_hong_kong ? 0.001 : 0.01;
	if (low > high)
	{
		low = 0;
		high = 1;
	}
	if (intraday)
	{
		double ref = 0 < m_fReferencePrice ? m_fReferencePrice : (!bars.empty() && 0 < bars.front().m_fClose ? bars.front().m_fClose : 1);
		if (0 < m_daily_low)
		{
			low = qMin(low, m_daily_low);
		}
		high = qMax(high, m_daily_high);
		double deviation = qMax(high - ref, ref - low);
		if (!bars.empty())
		{
			m_span = qMax(m_span, deviation);
		}
		int count = qBound(2, qRound(height / 56.0), 12);
		double span = qMax(count * tick, m_span);
		QwtScaleDiv scale = LinearScale(ref - span, ref + span, 2 * count);
		SetVertical(m_pPricePlot, scale, AxisUnit::Price, m_hong_kong, ref);
		static_cast<CValueScaleDraw*>(m_pPricePlot->axisScaleDraw(QwtAxis::YRight))->Configure(AxisUnit::Percent, m_hong_kong);
		double percent = span * 100 / ref;
		m_pPricePlot->setAxisScaleDiv(QwtAxis::YRight, LinearScale(-percent, percent, 2 * count));
	}
	else
	{
		double pad = qMax(tick * 4, (high - low) * 0.065);
		SetVertical(m_pPricePlot, LinearScale(low - pad, high + pad, qBound(5, height / 70, 8)), AxisUnit::Price, m_hong_kong);
	}
	for (QwtPlotMarker* marker : { m_pHighMarker, m_pLowMarker })
	{
		bool show = !intraday && first < end && high > low;
		marker->setVisible(show);
		if (!show)
		{
			continue;
		}
		bool upper = marker == m_pHighMarker;
		int index = upper ? hi : lo;
		double value = upper ? high : low;
		bool flip = index > (left + right) / 2;
		marker->setValue(index, value);
		QwtText label(QString(flip ? "%1 →" : "← %1").arg(value, 0, 'f', m_hong_kong ? 3 : 2));
		label.setColor(qApp->palette().color(QPalette::Text));
		marker->setLabel(label);
		marker->setLabelAlignment((flip ? Qt::AlignLeft : Qt::AlignRight) | (upper ? Qt::AlignTop : Qt::AlignBottom));
	}
	int divisions = qBound(2, m_pVolumePlot->canvas()->height() / 30, 5);
	double spacing = NiceStep(qMax(1.0, volume) / divisions);
	SetVertical(m_pVolumePlot, LinearScale(0, spacing * qMax(1, qCeil(volume / spacing)), qMax(1, qCeil(volume / spacing))), AxisUnit::Volume, m_hong_kong);
	if (macd)
	{
		RefreshMacd(bars, first, end);
	}
	AlignAxes();
}

int CUICurve::RangeKey() const
{
	return CurveMode::Intraday == m_mode ? -m_nIntradayDays : static_cast<int>(m_mode);
}

void CUICurve::Refresh()
{
	QScopedValueRollback<bool> updating(m_refreshing, true);
	std::shared_ptr<const std::vector<CMarketBar>> fullBars = ModeBars();
	std::shared_ptr<const std::vector<CMarketBar>> bars = CurveMode::Intraday == m_mode ? DisplayBars() : fullBars;
	m_hoverBars.reset();
	HideCrosshair();
	m_hoverBars = bars;
	bool bIntraday = CurveMode::Intraday == m_mode;
	m_pTradingCurve->setVisible(!bIntraday);
	m_pIntradayCurve->setVisible(bIntraday);
	m_pAverageCurve->setVisible(bIntraday && m_average);
	int averageIndex = 0;
	for (QwtPlotCurve* pCurve : { m_pMovingAverage5, m_pMovingAverage10, m_pMovingAverage20, m_pMovingAverage60 })
	{
		pCurve->setVisible(!bIntraday && m_indicators[averageIndex]);
		++averageIndex;
	}
	m_pTradingCurve->setSamples(new CBarCandleSeriesData(bars));
	QVector<QPointF> pricePoints;
	QVector<QPointF> averagePoints;
	double fWeightedValue = 0.0;
	double fTotalVolume = 0.0;
	QDate previousDate;
	m_positions.clear();
	int offset = 0;
	if (bIntraday && !bars->empty() && m_session != BarDate(bars->front()).toJulianDay())
	{
		m_session = BarDate(bars->front()).toJulianDay();
		m_span = 0;
	}
	std::size_t nSize = bars->size();
	for (std::size_t nIndex = 0; nSize > nIndex; ++nIndex)
	{
		const CMarketBar& bar = (*bars)[nIndex];
		QDate date = BarDate(bar);
		double x = double(nIndex);
		if (bIntraday)
		{
			const int duration = m_hong_kong ? 330 : 240;
			if (0 != nIndex && date != previousDate)
			{
				offset += duration;
			}
			QTime time = BarDateTime(bar).time();
			int minute = SessionMinute(time, m_hong_kong);
			if (time == QTime(m_hong_kong ? 16 : 15, 0) || time == (m_hong_kong ? QTime(12, 0) : QTime(11, 30)))
			{
				++minute;
			}
			x = offset + minute;
			if (0 != nIndex && x <= m_positions.back())
			{
				x = m_positions.back() + 0.25;
			}
		}
		bool bGap = bIntraday && (m_positions.empty() || date != previousDate || x - m_positions.back() > 1.5);
		m_positions.push_back(x);
		if ((0 != nIndex) && bGap)
		{
			pricePoints.emplace_back(x - 0.5, InvalidValue);
			averagePoints.emplace_back(x - 0.5, InvalidValue);
		}
		if (date != previousDate)
		{
			fWeightedValue = 0.0;
			fTotalVolume = 0.0;
		}
		fWeightedValue += bIntraday && m_hong_kong && 0 < bar.m_nTurnover ? static_cast<double>(bar.m_nTurnover) / 100.0 : bar.m_fClose * static_cast<double>(bar.m_nVolume);
		fTotalVolume += static_cast<double>(bar.m_nVolume);
		pricePoints.emplace_back(x, bar.m_fClose);
		averagePoints.emplace_back(x, 0.0 < fTotalVolume ? fWeightedValue / fTotalVolume : bar.m_fClose);
		previousDate = date;
	}
	m_pIntradayCurve->setSamples(pricePoints);
	m_pAverageCurve->setSamples(averagePoints);
	if (m_detail)
	{
		m_reference->setVisible(bIntraday && m_fReferencePrice > 0);
		m_reference->setYValue(m_fReferencePrice);
		m_legend.clear();
		if (!bars->empty())
		{
			m_legend = QString("收盘 %1    成交量 %2").arg(bars->back().m_fClose, 0, 'f', m_hong_kong ? 3 : 2).arg(VolumeText(bars->back().m_nVolume, m_hong_kong));
			if (bIntraday && !averagePoints.empty())
			{
				m_legend = QString("分时 %1    均价 %2").arg(bars->back().m_fClose, 0, 'f', m_hong_kong ? 3 : 2).arg(averagePoints.back().y(), 0, 'f', m_hong_kong ? 3 : 2);
			}
			else if (!bIntraday)
			{
				for (int period : { 5, 10, 20, 60 })
				{
					if (bars->size() >= static_cast<size_t>(period))
					{
						double total = 0;
						for (int j = 1; j <= period; ++j)
						{
							total += (*bars)[bars->size() - j].m_fClose;
						}
						m_legend += QString("    MA%1 %2").arg(period).arg(total / period, 0, 'f', m_hong_kong ? 3 : 2);
					}
				}
			}
		}
	}
	m_pMovingAverage5->setSamples(MovingAveragePoints(fullBars, bars, 5));
	m_pMovingAverage10->setSamples(MovingAveragePoints(fullBars, bars, 10));
	m_pMovingAverage20->setSamples(MovingAveragePoints(fullBars, bars, 20));
	m_pMovingAverage60->setSamples(MovingAveragePoints(fullBars, bars, 60));
	static_cast<CColoredHistogram*>(m_pVolumeCurve)->SetBars(bars, bIntraday, m_fReferencePrice, m_positions);
	QVector<QwtIntervalSample> samples;
	for (size_t i = 0; i < nSize; ++i)
	{
		samples.append(QwtIntervalSample((*bars)[i].m_nVolume, m_positions[i] - 0.38, m_positions[i] + 0.38));
	}
	m_pVolumeCurve->setSamples(samples);
	static_cast<CCurvePicker*>(m_pPicker)->SetBars(bars, m_mode, m_positions, m_hong_kong);
	UpdateAxes();
}

std::shared_ptr<const std::vector<CMarketBar>> CUICurve::ModeBars() const
{
	if ((CurveMode::Intraday == m_mode) || (CurveMode::Day == m_mode) || (CurveMode::Minute1 == m_mode))
	{
		return m_bars;
	}
	if (CurveMode::Week == m_mode)
	{
		return AggregateBars(false);
	}
	if (CurveMode::Month == m_mode || CurveMode::Quarter == m_mode || CurveMode::Year == m_mode)
	{
		return AggregateBars(true);
	}
	return AggregateMinuteBars(MinutePeriod(m_mode));
}

std::shared_ptr<const std::vector<CMarketBar>> CUICurve::DisplayBars() const
{
	std::shared_ptr<const std::vector<CMarketBar>> bars = ModeBars();
	if (bars->empty())
	{
		return bars;
	}
	if (CurveMode::Intraday == m_mode)
	{
		int nDays = 0;
		QDate date;
		auto vIter = bars->rbegin();
		for (; bars->rend() != vIter; ++vIter)
		{
			QDate current = BarDate(*vIter);
			if (current != date)
			{
				date = current;
				++nDays;
				if (m_nIntradayDays < nDays)
				{
					break;
				}
			}
		}
		return std::make_shared<const std::vector<CMarketBar>>(vIter.base(), bars->end());
	}
	return bars;
}

std::shared_ptr<const std::vector<CMarketBar>> CUICurve::AggregateBars(bool bMonthly) const
{
	std::shared_ptr<std::vector<CMarketBar>> values = std::make_shared<std::vector<CMarketBar>>();
	for (const CMarketBar& bar : *m_bars)
	{
		QDate date = BarDate(bar);
		int nYear = date.year();
		int months = CurveMode::Quarter == m_mode ? 3 : CurveMode::Year == m_mode ? 12
																				  : 1;
		int nPeriod = bMonthly ? (date.month() - 1) / months : date.weekNumber(&nYear);
		bool bNewPeriod = values->empty();
		if (!bNewPeriod)
		{
			QDate previousDate = BarDate(values->back());
			int nPreviousYear = previousDate.year();
			int nPreviousPeriod = bMonthly ? (previousDate.month() - 1) / months : previousDate.weekNumber(&nPreviousYear);
			bNewPeriod = (nYear != nPreviousYear) || (nPeriod != nPreviousPeriod);
		}
		if (bNewPeriod)
		{
			values->emplace_back(bar);
			continue;
		}
		CMarketBar& value = values->back();
		value.m_fHigh = (std::max)(value.m_fHigh, bar.m_fHigh);
		value.m_fLow = (std::min)(value.m_fLow, bar.m_fLow);
		value.m_fClose = bar.m_fClose;
		value.m_nVolume += bar.m_nVolume;
		value.m_nTurnover += bar.m_nTurnover;
	}
	return values;
}

std::shared_ptr<const std::vector<CMarketBar>> CUICurve::AggregateMinuteBars(int nMinutes) const
{
	std::shared_ptr<std::vector<CMarketBar>> values = std::make_shared<std::vector<CMarketBar>>();
	if (0 >= nMinutes)
	{
		return values;
	}
	QDate currentDate;
	int nCurrentBucket = -1;
	for (const CMarketBar& bar : *m_bars)
	{
		QDateTime dateTime = BarDateTime(bar);
		int nMinute = SessionMinute(dateTime.time(), m_hong_kong);
		if (0 > nMinute)
		{
			continue;
		}
		int morning = m_hong_kong ? 150 : 120;
		int nBucket = nMinute < morning ? nMinute / nMinutes : morning + (nMinute - morning) / nMinutes;
		bool bNewBucket = values->empty() || (dateTime.date() != currentDate) || (nBucket != nCurrentBucket);
		if (bNewBucket)
		{
			values->emplace_back(bar);
			currentDate = dateTime.date();
			nCurrentBucket = nBucket;
			continue;
		}
		CMarketBar& value = values->back();
		value.m_fHigh = (std::max)(value.m_fHigh, bar.m_fHigh);
		value.m_fLow = (std::min)(value.m_fLow, bar.m_fLow);
		value.m_fClose = bar.m_fClose;
		value.m_nVolume += bar.m_nVolume;
		value.m_nTurnover += bar.m_nTurnover;
	}
	return values;
}

void CUICurve::SetDetail()
{
	if (m_detail)
	{
		return;
	}
	m_detail = true;
	m_reference = new QwtPlotMarker();
	m_reference->setLineStyle(QwtPlotMarker::HLine);
	m_reference->setLinePen(QPen(QColor("#818790"), 1, Qt::DashLine));
	m_reference->attach(m_pPricePlot);
	m_pVolumePlot->setMaximumHeight(QWIDGETSIZE_MAX);
	m_macd = new QwtPlot(this);
	SetupAxes(m_macd);
	m_macd->setObjectName("macdPlot");
	m_macd->titleLabel()->setFont(font());
	QwtPlotGrid* grid = new CSessionGrid();
	grid->enableXMin(true);
	grid->setMajorPen(m_pPriceGrid->majorPen());
	grid->setMinorPen(m_pPriceGrid->minorPen());
	grid->attach(m_macd);
	m_ui->plotLayout->addWidget(m_macd, 1);
	m_macd->setMinimumHeight(85);
	m_macd->enableAxis(QwtAxis::XBottom, false);
	m_macd->canvas()->setMouseTracking(true);
	m_macd->canvas()->installEventFilter(this);
	m_macd->setAxisMaxMajor(QwtAxis::YLeft, 3);
	m_cursor = new QwtPlotMarker();
	m_cursor->setLineStyle(QwtPlotMarker::VLine);
	m_cursor->setLinePen(QPen(QColor("#818790"), 1, Qt::DashLine));
	m_cursor->setVisible(false);
	m_cursor->attach(m_macd);
	QStringList colors = { "#ffbf49", "#bd94ff", "#ff515b", "#18d39a" };
	for (int i = 0; i < 4; ++i)
	{
		QwtPlotCurve* curve = new CSessionCurve();
		curve->setPen(QPen(QColor(colors[i]), i < 2 ? 1.4 : 3.0));
		if (i >= 2)
		{
			curve->setStyle(QwtPlotCurve::Sticks);
		}
		curve->attach(m_macd);
		m_series[i] = curve;
	}
	ApplyPalette();
	Refresh();
}

QString CUICurve::Legend() const
{
	return m_legend;
}

void CUICurve::SetAverageVisible(bool visible)
{
	m_average = visible;
	m_pAverageCurve->setVisible(visible && CurveMode::Intraday == m_mode);
	m_pPricePlot->replot();
}

void CUICurve::SetIndicator(int index, bool enabled)
{
	if (index >= 0 && index < 5)
	{
		if (m_indicators[index] == enabled)
		{
			return;
		}
		m_indicators[index] = enabled;
		Refresh();
	}
}

void CUICurve::RefreshMacd(const std::vector<CMarketBar>& bars, int first, int end)
{
	double low = 0, high = 0;
	std::vector<CMacd> values = CMarketIndicator::Macd(bars);
	QVector<QPointF> lines[4];
	int index = 0;
	for (const CMacd& v : values)
	{
		if (index >= first && index < end)
		{
			low = (std::min)({ low, v.m_difference, v.m_signal, v.m_histogram });
			high = (std::max)({ high, v.m_difference, v.m_signal, v.m_histogram });
		}
		if (CurveMode::Intraday == m_mode && 0 < index && (BarDate(bars[index]) != BarDate(bars[index - 1]) || 1.5 < m_positions[index] - m_positions[index - 1]))
		{
			lines[0].emplaceBack(m_positions[index], InvalidValue);
			lines[1].emplaceBack(m_positions[index], InvalidValue);
		}
		lines[0].emplaceBack(m_positions[index], v.m_difference);
		lines[1].emplaceBack(m_positions[index], v.m_signal);
		lines[v.m_histogram >= 0 ? 2 : 3].emplaceBack(m_positions[index], v.m_histogram);
		++index;
	}
	for (int i = 0; i < 4; ++i)
	{
		m_series[i]->setSamples(lines[i]);
	}
	double step = qMax(0.001, NiceStep(qMax(0.001, high - low) / 4));
	int below = qCeil(-low / step), above = qCeil(high / step);
	if (0 == below + above)
	{
		++above;
	}
	SetVertical(m_macd, LinearScale(-below * step, above * step, below + above), AxisUnit::Indicator, m_hong_kong);
	if (CurveMode::Intraday == m_mode)
	{
		static_cast<CValueScaleDraw*>(m_macd->axisScaleDraw(QwtAxis::YRight))->Configure(AxisUnit::Blank, m_hong_kong);
	}
	if (first >= end)
	{
		m_macd->setTitle(QString());
	}
	if (first < end)
	{
		const CMacd& last = values[end - 1];
		QwtText text(QString("MACD (12,26,9)     DIF %1    DEA %2    MACD %3").arg(last.m_difference, 0, 'f', 3).arg(last.m_signal, 0, 'f', 3).arg(last.m_histogram, 0, 'f', 3));
		text.setFont(font());
		m_macd->setTitle(text);
	}
}
