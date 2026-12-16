#include "CMarketChartController.h"
#include <QDateTime>
#include <QPointer>
#include <map>

namespace
{
	void MergeBars(std::vector<CMarketBar>& destination, const std::vector<CMarketBar>& source)
	{
		std::map<std::int64_t, CMarketBar> values;
		for (const CMarketBar& bar : destination)
		{
			values.insert_or_assign(bar.m_nBeginTime, bar);
		}
		for (const CMarketBar& bar : source)
		{
			values.insert_or_assign(bar.m_nBeginTime, bar);
		}
		destination.clear();
		destination.reserve(values.size());
		for (const auto& value : values)
		{
			destination.emplace_back(value.second);
		}
	}

	bool IsTradingTime(const QDateTime& value, bool hk)
	{
		int nDay = value.date().dayOfWeek();
		if ((Qt::Saturday == nDay) || (Qt::Sunday == nDay))
		{
			return false;
		}
		QTime time = value.time();
		return ((QTime(9, 30) <= time) && ((hk ? QTime(12, 1) : QTime(11, 31)) >= time)) || ((QTime(13, 0) <= time) && ((hk ? QTime(16, 1) : QTime(15, 1)) >= time));
	}

	MarketBarPeriod Period(CurveMode mode)
	{
		switch (mode)
		{
		case CurveMode::Intraday:
			return MarketBarPeriod::Intraday;
		case CurveMode::Minute1:
		case CurveMode::Minute5:
		case CurveMode::Minute15:
		case CurveMode::Minute30:
		case CurveMode::Minute60:
			return MarketBarPeriod::Minute;
		default:
			return MarketBarPeriod::Day;
		}
	}
} // namespace

CMarketChartController::CMarketChartController(CHQService& service, QObject* parent, bool dual) : QObject(parent), m_service(service), m_dual(dual)
{
	m_timer.setInterval(60000);
	connect(&m_timer, &QTimer::timeout, this, [this]()
	{
		if (IsTradingTime(QDateTime::currentDateTime(), Exchange::hkex == m_security.m_hq))
		{
			Refresh();
		}
	});
}

CMarketChartController::~CMarketChartController()
{
	Clear();
}

void CMarketChartController::Clear()
{
	if (0 != m_token)
	{
		m_service.RemoveHistoryHandler(m_token);
		m_token = 0;
	}
	m_security = CSecurity();
	m_series = {};
}

void CMarketChartController::SetSecurity(const CSecurity& security)
{
	Clear();
	if (!security.IsValid())
	{
		return;
	}
	m_security = security;
	QPointer<CMarketChartController> self(this);
	m_token = m_service.AddHistoryHandler([self, key = security.String()](std::uint64_t id, const std::string& code, MarketBarPeriod period, const std::vector<CMarketBar>& bars, const std::string& error)
	{
		if (key != code || self.isNull())
		{
			return;
		}
		QMetaObject::invokeMethod(self.data(), [self, id, period, bars, error]()
		{
			if (!self.isNull())
			{
				self->Receive(id, period, bars, error);
			}
		}, Qt::QueuedConnection);
	});
}

void CMarketChartController::SetActive(bool active)
{
	if (active == m_active)
	{
		return;
	}
	m_active = active;
	if (active)
	{
		m_timer.start();
		Refresh();
	}
	else
	{
		m_timer.stop();
		for (auto& v : m_series)
		{
			if (0 != v.m_id)
			{
				v.m_days = 0;
			}
			v.m_id = 0;
		}
	}
}

void CMarketChartController::SetIntradayDays(int days)
{
	m_days = (std::clamp)(days, 1, 10);
	RequestHistory(CurveMode::Intraday);
}

void CMarketChartController::RequestHistory(CurveMode mode)
{
	MarketBarPeriod period = Period(mode);
	if (!m_dual || CurveMode::Intraday != mode)
	{
		m_mode = mode;
	}
	CSeries& series = m_series[static_cast<size_t>(period)];
	if (!series.m_bars.empty())
	{
		emit BarsChanged(mode, series.m_bars);
	}
	if (series.m_bars.empty() || (MarketBarPeriod::Intraday == period && series.m_days < m_days))
	{
		Query(period, false);
	}
}

void CMarketChartController::Refresh()
{
	if (m_dual && CurveMode::Intraday != m_mode)
	{
		Query(MarketBarPeriod::Intraday, true);
	}
	Query(Period(m_mode), true);
}

void CMarketChartController::Query(MarketBarPeriod period, bool incremental)
{
	CSeries& series = m_series[static_cast<size_t>(period)];
	if (!m_active || !m_security.IsValid() || 0 != series.m_id)
	{
		return;
	}
	QDateTime now = QDateTime::currentDateTime();
	bool intraday = MarketBarPeriod::Intraday == period;
	bool partial = incremental && !series.m_bars.empty() && (!intraday || series.m_days >= m_days);
	qint64 begin = partial ? series.m_bars.back().m_nBeginTime : (MarketBarPeriod::Day == period ? now.addYears(-10) : now.addDays(-21)).toMSecsSinceEpoch();
	if (!partial)
	{
		emit StateChanged("正在查询历史行情", {});
	}
	if (!m_service.QueryHistory(m_security, period, begin, now.toMSecsSinceEpoch(), &series.m_id, intraday ? (partial ? 1 : m_days) : 0))
	{
		series.m_id = 0;
		emit StateChanged("历史查询未发送，请检查连接", {});
	}
	else if (intraday && !partial)
	{
		series.m_days = m_days;
	}
}

void CMarketChartController::Receive(std::uint64_t id, MarketBarPeriod period, const std::vector<CMarketBar>& bars, const std::string& error)
{
	CSeries& series = m_series[static_cast<size_t>(period)];
	if (!m_active || 0 == id || series.m_id != id)
	{
		return;
	}
	series.m_id = 0;
	bool intraday = MarketBarPeriod::Intraday == period;
	bool visible = Period(m_mode) == period || (m_dual && intraday);
	if (!error.empty())
	{
		series.m_days = 0;
		if (visible)
		{
			emit StateChanged("行情加载失败", QString::fromStdString(error));
		}
		return;
	}
	MergeBars(series.m_bars, bars);
	if (intraday && !series.m_bars.empty())
	{
		QDate day;
		int count = 0;
		for (auto vIter = series.m_bars.rbegin(); vIter != series.m_bars.rend(); ++vIter)
		{
			QDate current = QDateTime::fromMSecsSinceEpoch(vIter->m_nBeginTime).date();
			if (current != day)
			{
				day = current;
				if (++count > 10)
				{
					series.m_bars.erase(series.m_bars.begin(), vIter.base());
					break;
				}
			}
		}
	}
	if (visible)
	{
		emit StateChanged(series.m_bars.empty() ? QStringLiteral("暂无行情") : QString(), {});
		emit BarsChanged(intraday ? CurveMode::Intraday : m_mode, series.m_bars);
		if (intraday && series.m_days < m_days)
		{
			Query(period, false);
		}
	}
}
