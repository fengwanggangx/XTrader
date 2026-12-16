#pragma once
#include "../CMarketChartController.h"
#include "../../system/CTraderServices.h"
#include <optional>

class CSecurityQuotePanel;
class CSecurityController final : public QObject
{
public:
	~CSecurityController() override;
	CSecurityController(CTraderServices& services, const CSecurity& security, CSecurityQuotePanel& panel, CUICurve& curve, QObject* parent);
	void SetActive(bool active);
	CMarketChartController& Chart();

private:
	void Flush();
	CTraderServices& m_services;
	CSecurity m_security;
	CSecurityQuotePanel& m_panel;
	CUICurve& m_curve;
	CMarketChartController m_chart;
	QTimer m_timer;
	bool m_online{ false };
	std::optional<bool> m_included;
	CHQService::_TyHandlerToken m_quote_token{ 0 };
	CHQService::_TyHandlerToken m_depth_token{ 0 };
	std::shared_ptr<std::atomic_bool> m_dirty;
};
