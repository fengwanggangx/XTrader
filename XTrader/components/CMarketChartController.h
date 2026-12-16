#pragma once
#include "CUICurve.h"
#include <QTimer>
#include <array>

class CMarketChartController final : public QObject
{
	Q_OBJECT
	friend class CSecurityDetailTests;

public:
	explicit CMarketChartController(CHQService& service, QObject* parent, bool dual = false);
	~CMarketChartController() override;
	void Clear();
	void Refresh();
	void SetActive(bool active);
	void SetIntradayDays(int days);
	void RequestHistory(CurveMode mode);
	void SetSecurity(const CSecurity& security);

signals:
	void StateChanged(const QString& text, const QString& detail);
	void BarsChanged(CurveMode mode, const std::vector<CMarketBar>& bars);

private:
	struct CSeries
	{
		std::uint64_t m_id{ 0 };
		int m_days{ 0 };
		std::vector<CMarketBar> m_bars;
	};
	void Query(MarketBarPeriod period, bool incremental);
	void Receive(std::uint64_t id, MarketBarPeriod period, const std::vector<CMarketBar>& bars, const std::string& error);
	CHQService& m_service;
	QTimer m_timer;
	CSecurity m_security;
	bool m_dual;
	bool m_active{ false };
	int m_days{ 1 };
	CurveMode m_mode{ CurveMode::Intraday };
	std::array<CSeries, 3> m_series;
	CHQService::_TyHandlerToken m_token{ 0 };
};
