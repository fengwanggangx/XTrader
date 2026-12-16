#include "CSecurityController.h"
#include "CSecurityQuotePanel.h"
#include "../../system/CLoginService.h"
#include "../../service/watchlist/CWatchlistService.h"
#include "../CMessageDialog.h"
#include <QPushButton>

CSecurityController::CSecurityController(CTraderServices& services, const CSecurity& security, CSecurityQuotePanel& panel, CUICurve& curve, QObject* parent) : QObject(parent), m_services(services), m_security(security), m_panel(panel), m_curve(curve), m_chart(services.m_hq, nullptr)
{
	m_chart.SetSecurity(security);
	m_panel.SetSecurity(security);
	m_panel.SetWatchlist({});
	m_timer.setInterval(100);
	connect(&m_timer, &QTimer::timeout, this, &CSecurityController::Flush);
	connect(panel.WatchButton(), &QPushButton::clicked, this, [this]()
	{
		CWatchlistService& watch = m_services.m_watchlist;
		std::string key = m_security.String();
		if (!m_included.has_value() || m_included != watch.Contains(key) || !m_services.m_login.IsAuthenticated())
		{
			Flush();
			return;
		}
		if (!(*m_included ? watch.Remove({ key }) : watch.Add({ key })))
		{
			CMessageDialog::Show(&m_panel, "自选操作未发送", "自选股");
		}
	});
}

CSecurityController::~CSecurityController()
{
	SetActive(false);
}

CMarketChartController& CSecurityController::Chart()
{
	return m_chart;
}

void CSecurityController::SetActive(bool active)
{
	if (m_timer.isActive() == active)
	{
		return;
	}
	CHQService& service = m_services.m_hq;
	if (active)
	{
		m_dirty = std::make_shared<std::atomic_bool>(true);
		m_quote_token = service.AddQuoteHandler([dirty = m_dirty, security = m_security](const CQuote& quote)
		{
			if (security.m_hq == quote.m_security.m_hq && security.m_strCode == quote.m_security.m_strCode)
			{
				dirty->store(true);
			}
		});
		m_depth_token = service.AddDepthHandler([dirty = m_dirty, security = m_security](const CMarketDepth& depth)
		{
			if (security.m_hq == depth.m_security.m_hq && security.m_strCode == depth.m_security.m_strCode)
			{
				dirty->store(true);
			}
		});
		service.SubscribeDepth(m_security);
		m_timer.start();
		Flush();
		m_chart.SetActive(m_online);
	}
	else
	{
		m_timer.stop();
		m_chart.SetActive(false);
		service.RemoveQuoteHandler(m_quote_token);
		service.RemoveDepthHandler(m_depth_token);
		service.UnsubscribeDepth(m_security);
	}
}

void CSecurityController::Flush()
{
	bool online = m_services.m_login.IsAuthenticated();
	if (online != m_online)
	{
		m_online = online;
		m_dirty->store(true);
		m_chart.SetActive(online);
	}
	std::optional<bool> included = online ? m_services.m_watchlist.Contains(m_security.String()) : std::nullopt;
	if (included != m_included)
	{
		m_included = included;
		m_panel.SetWatchlist(included);
	}
	if (!m_dirty->exchange(false))
	{
		return;
	}
	CQuote quote;
	CMarketDepth depth;
	m_services.m_hq.FindQuote(m_security, quote);
	m_services.m_hq.FindDepth(m_security, depth);
	m_panel.Update(quote, depth, online);
	m_curve.SetReferencePrice(quote.m_fPreClose, quote.m_high, quote.m_low);
}
