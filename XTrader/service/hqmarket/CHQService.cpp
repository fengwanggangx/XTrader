#include "CHQService.h"

#include "../../system/CTraderCenter.h"
#include "../../request/v1/market.pb.h"

#include <cmath>
#include <charconv>
#include <chrono>
#include <deque>
#include <utility>
#include <common/container.h>

namespace
{
	std::string ChannelName(MarketBarPeriod period)
	{
		if (MarketBarPeriod::Intraday == period)
		{
			return GetChannelString(Channel::intraday);
		}
		return MarketBarPeriod::Minute == period ? "bar_1m" : "bar_1d";
	}

	std::string HistoryKey(const std::string& strSecurity, MarketBarPeriod period)
	{
		return strSecurity + ":" + ChannelName(period);
	}

	double ScaledPrice(std::int64_t nPrice, std::int32_t nScale)
	{
		if ((0 > nScale) || (8 < nScale))
		{
			return 0.0;
		}
		double fScale = std::pow(10.0, nScale);
		if (!std::isfinite(fScale) || (0.0 >= fScale))
		{
			return 0.0;
		}
		double fValue = static_cast<double>(nPrice) / fScale;
		return std::isfinite(fValue) ? fValue : 0.0;
	}

	std::string ExchangeSuffix(_TyMarketExchange exchange)
	{
		switch (exchange)
		{
		case hqmarket::market::v1::SSE:
			return "SSE";
		case hqmarket::market::v1::SZSE:
			return "SZSE";
		case hqmarket::market::v1::BSE:
			return "BSE";
		case hqmarket::market::v1::HKEX:
			return "HKEX";
		default:
			return {};
		}
	}

	Exchange ToExchange(_TyMarketExchange exchange)
	{
		return static_cast<Exchange>(static_cast<int>(exchange));
	}

	std::string SecurityName(const _TySecurity& security)
	{
		std::string strExchange = ExchangeSuffix(security.exchange());
		return strExchange.empty() ? security.symbol() : security.symbol() + "." + strExchange;
	}

	std::string JoinAliases(const std::vector<std::string>& aliases)
	{
		std::string result;
		for (const std::string& strAlias : aliases)
		{
			if (!result.empty())
			{
				result += ' ';
			}
			result += strAlias;
		}
		return result;
	}

	std::string MarketCategory(const std::string& strSecurity)
	{
		std::size_t dot = strSecurity.rfind('.');
		if (std::string::npos == dot)
		{
			return "未知";
		}
		std::string strCode = strSecurity.substr(0, dot);
		std::string strExchange = strSecurity.substr(dot + 1);
		if ("BSE" == strExchange)
		{
			return "北交所";
		}
		if ("HKEX" == strExchange)
		{
			return "港股";
		}
		if ("SSE" == strExchange)
		{
			if (strCode.starts_with("000"))
			{
				return "指数";
			}
			return (strCode.starts_with("688") || strCode.starts_with("689")) ? "科创板" : "沪A";
		}
		if ("SZSE" == strExchange)
		{
			if (strCode.starts_with("399"))
			{
				return "指数";
			}
			return (strCode.starts_with("300") || strCode.starts_with("301")) ? "创业板" : "深A";
		}
		return "未知";
	}

	std::uint64_t ParseSequence(const request::_TyParams& values)
	{
		const std::string& strSequence = container::vfind(values, "sequence");
		if (strSequence.empty())
		{
			return 0;
		}
		std::uint64_t sequence = 0;
		const char* pBegin = strSequence.data();
		const char* pEnd = pBegin + strSequence.size();
		std::from_chars_result result = std::from_chars(pBegin, pEnd, sequence);
		return (std::errc() == result.ec) && (pEnd == result.ptr) ? sequence : 0;
	}

	CSectorInfo ParseSector(const hqmarket::market::v1::SectorInfo& value, SectorType type)
	{
		CSectorInfo sector;
		sector.m_type = type;
		sector.m_strCode = value.code();
		sector.m_strName = value.name();
		sector.m_change_available = 0 <= value.percent_scale();
		sector.m_fChangePercent = sector.m_change_available ? ScaledPrice(value.change_percent(), value.percent_scale()) : 0.0;
		sector.m_nRisingCount = value.rising_count();
		sector.m_nFallingCount = value.falling_count();
		sector.m_nFlatCount = value.flat_count();
		sector.m_nMemberCount = value.member_count();
		sector.m_leadingSecurity = CSecurity(value.leading_security().symbol(), ToExchange(value.leading_security().exchange()));
		sector.m_strLeadingName = value.leading_name();
		sector.m_nSnapshotTime = value.snapshot_time_ms();
		return sector;
	}
} // namespace

CHQService::CHQService()
{
	m_request_handler = {
		{ _TyRequest::MARKET_QUOTE_QUERY, std::bind_front(&CHQService::OnMarketOverviewReply, this) },
		{ _TyRequest::MARKET_SECTORS_QUERY, std::bind_front(&CHQService::OnSectorListReply, this) },
		{ _TyRequest::MARKET_SECTOR_CONSTITUENTS_QUERY, std::bind_front(&CHQService::OnSectorConstituentsReply, this) },
		{ _TyRequest::MARKET_SECURITIES_QUERY, std::bind_front(&CHQService::OnSecurityListReply, this) },
		{ _TyRequest::MARKET_DEPTH_PUSH, std::bind_front(&CHQService::OnDepthReply, this) },
		{ _TyRequest::MARKET_BARS_QUERY, std::bind_front(&CHQService::OnHistoryReply, this) },
		{ _TyRequest::MARKET_QUOTE_PUSH, std::bind_front(&CHQService::OnQuoteReply, this) },
		{ _TyRequest::MARKET_SUBSCRIBE, std::bind_front(&CHQService::OnSubscriptionAck, this) },
		{ _TyRequest::MARKET_UNSUBSCRIBE, std::bind_front(&CHQService::OnSubscriptionAck, this) }
	};
	m_quoteTable.AddColumn(CDataColumnSchema{ static_cast<_TyDataColumnId>(MarketQuoteColumn::Security), "代码", DataType::String });
	m_quoteTable.AddColumn(CDataColumnSchema{ static_cast<_TyDataColumnId>(MarketQuoteColumn::Name), "名称", DataType::String });
	m_quoteTable.AddColumn(CDataColumnSchema{ static_cast<_TyDataColumnId>(MarketQuoteColumn::LastPrice), "最新价", DataType::Double });
	m_quoteTable.AddColumn(CDataColumnSchema{ static_cast<_TyDataColumnId>(MarketQuoteColumn::Change), "涨跌额", DataType::Double });
	m_quoteTable.AddColumn(CDataColumnSchema{ static_cast<_TyDataColumnId>(MarketQuoteColumn::Percent), "涨跌幅", DataType::Double });
	m_quoteTable.AddColumn(CDataColumnSchema{ static_cast<_TyDataColumnId>(MarketQuoteColumn::PreClose), "昨收", DataType::Double });
	m_quoteTable.AddColumn(CDataColumnSchema{ static_cast<_TyDataColumnId>(MarketQuoteColumn::Volume), "成交量", DataType::Int64 });
	m_quoteTable.AddColumn(CDataColumnSchema{ static_cast<_TyDataColumnId>(MarketQuoteColumn::Status), "状态", DataType::String });
	m_quoteTable.AddColumn(CDataColumnSchema{ static_cast<_TyDataColumnId>(MarketQuoteColumn::Sequence), "序列", DataType::UInt64 });
	m_quoteTable.AddColumn(CDataColumnSchema{ static_cast<_TyDataColumnId>(MarketQuoteColumn::ListingStatus), "证券状态", DataType::String });
	m_quoteTable.AddColumn(CDataColumnSchema{ static_cast<_TyDataColumnId>(MarketQuoteColumn::Market), "市场", DataType::String });
	m_quoteTable.AddColumn(CDataColumnSchema{ static_cast<_TyDataColumnId>(MarketQuoteColumn::PinyinFullAliases), "拼音全称", DataType::String });
	m_quoteTable.AddColumn(CDataColumnSchema{ static_cast<_TyDataColumnId>(MarketQuoteColumn::PinyinShortAliases), "拼音简称", DataType::String });
	m_quoteTable.AddColumn(CDataColumnSchema{ static_cast<_TyDataColumnId>(MarketQuoteColumn::Turnover), "成交额", DataType::Int64 });
}

CHQService::~CHQService()
{
	m_bStopping.store(true);
	m_cv_pendingQuotes.notify_all();
	if (m_quoteWorker.joinable())
	{
		m_quoteWorker.join();
	}
}

void CHQService::Initialize()
{
	if (nullptr == m_pTraderCenter)
	{
		return;
	}
	if (m_bInitialized)
	{
		return;
	}
	m_bInitialized = true;
	m_bStopping.store(false);
	m_quoteWorker = std::thread(&CHQService::QuoteWorkerLoop, this);
	m_pTraderCenter->RegisterStateHandler([this](SessionState state, const std::string&)
	{
		if (SessionState::Ready == state)
		{
			m_runtimeMetrics.m_nLastQuoteSequence.store(0);
			RestoreSubscriptions();
		}
		else if ((SessionState::Disconnected == state) || (SessionState::Reconnecting == state) || (SessionState::Stopping == state))
		{
			{
				std::lock_guard<std::mutex> lock(m_mtx_subscriptions);
				m_confirmedSubscriptions.clear();
				m_cancelingSubscriptions.clear();
				m_subscriptionRequests.clear();
			}
			ExpireHistoryRequests(true);
			{
				std::unique_lock lock(m_mtx_depths);
				for (auto& v : m_depths)
				{
					v.second.m_bStale = true;
				}
			}
			std::vector<CQuote> quotes;
			{
				std::unique_lock lock(m_mtx_quotes);
				quotes.reserve(m_quotes.size());
				for (auto& [strSecurity, quote] : m_quotes)
				{
					quote.m_bStale = true;
					quotes.emplace_back(quote);
				}
			}
			for (const auto& v : quotes)
			{
				EnqueueQuote(v);
			}
		}
	});
}

CHQService::_TyHandlerToken CHQService::AddQuoteHandler(_TyQuoteHandler&& handler)
{
	return m_pump_quote.Subscribe(std::move(handler));
}

void CHQService::RemoveQuoteHandler(_TyHandlerToken token)
{
	m_pump_quote.Unsubscribe(token);
}

CHQService::_TyHandlerToken CHQService::AddDepthHandler(_TyDepthHandler&& handler)
{
	return m_pump_depth.Subscribe(std::move(handler));
}

void CHQService::RemoveDepthHandler(_TyHandlerToken token)
{
	m_pump_depth.Unsubscribe(token);
}

CHQService::_TyHandlerToken CHQService::AddHistoryHandler(_TyHistoryHandler&& handler)
{
	return m_pump_history.Subscribe([handler = std::move(handler)](const CMarketHistoryEvent& event)
	{
		handler(event.m_requestId, event.m_strSecurity, event.m_period, event.m_bars, event.m_strError);
	});
}

void CHQService::RemoveHistoryHandler(_TyHandlerToken token)
{
	m_pump_history.Unsubscribe(token);
}

CHQService::_TyHandlerToken CHQService::AddQuoteTableHandler(_TyQuoteTableHandler&& handler)
{
	return m_pump_quote_table.Subscribe([handler = std::move(handler)](const CQuoteTableEvent& event)
	{
		handler(event.m_view, event.m_changes);
	});
}

void CHQService::RemoveQuoteTableHandler(_TyHandlerToken token)
{
	m_pump_quote_table.Unsubscribe(token);
}

CHQService::_TyHandlerToken CHQService::AddSecurityListHandler(_TySecurityListHandler&& handler)
{
	return m_pump_security_list.Subscribe(std::move(handler));
}

void CHQService::RemoveSecurityListHandler(_TyHandlerToken token)
{
	m_pump_security_list.Unsubscribe(token);
}

CHQService::_TyHandlerToken CHQService::AddMarketOverviewHandler(_TyMarketOverviewHandler&& handler)
{
	return m_pump_market_overview.Subscribe(std::move(handler));
}

void CHQService::RemoveMarketOverviewHandler(_TyHandlerToken token)
{
	m_pump_market_overview.Unsubscribe(token);
}

CHQService::_TyHandlerToken CHQService::AddSectorListHandler(_TySectorListHandler&& handler)
{
	return m_pump_sector_list.Subscribe(std::move(handler));
}

void CHQService::RemoveSectorListHandler(_TyHandlerToken token)
{
	m_pump_sector_list.Unsubscribe(token);
}

CHQService::_TyHandlerToken CHQService::AddSectorConstituentsHandler(_TySectorConstituentsHandler&& handler)
{
	return m_pump_sector_constituents.Subscribe(std::move(handler));
}

void CHQService::RemoveSectorConstituentsHandler(_TyHandlerToken token)
{
	m_pump_sector_constituents.Unsubscribe(token);
}

void CHQService::RegisterSecurity(const CSecurity& info, const CQuote* pInitialQuote)
{
	std::string strKey = info.String();
	if (strKey.empty())
	{
		return;
	}
	bool bRegistered = false;
	{
		std::lock_guard<std::mutex> lock(m_mtx_pendingQuotes);
		m_securityNames.insert_or_assign(strKey, info.m_strName);
		m_securityPinyinFullAliases.insert_or_assign(strKey, JoinAliases(info.m_pinyinFullAliases));
		m_securityPinyinShortAliases.insert_or_assign(strKey, JoinAliases(info.m_pinyinShortAliases));
		m_securityStatuses.insert_or_assign(strKey, info.m_status);
		m_pendingSecurityUpdates.emplace(strKey);
		bRegistered = m_registeredSecurities.emplace(strKey).second;
		if (nullptr != pInitialQuote)
		{
			std::unique_lock quoteLock(m_mtx_quotes);
			const auto mIter = m_quotes.find(strKey);
			if (m_quotes.end() != mIter && (pInitialQuote->m_unlimited || pInitialQuote->m_limit_up > 0 || pInitialQuote->m_limit_down > 0))
			{
				mIter->second.m_limit_up = pInitialQuote->m_limit_up;
				mIter->second.m_limit_down = pInitialQuote->m_limit_down;
				mIter->second.m_unlimited = pInitialQuote->m_unlimited;
			}
			if (m_quotes.end() == mIter || (0 == mIter->second.m_nSequence &&
											   (0.0 < pInitialQuote->m_fLastPrice || 0.0 >= mIter->second.m_fLastPrice)))
			{
				m_quotes.insert_or_assign(strKey, *pInitialQuote);
				m_pendingQuotes.insert_or_assign(strKey, *pInitialQuote);
				bRegistered = false;
			}
		}
		if (bRegistered && nullptr == pInitialQuote && !container::with(m_pendingQuotes, strKey))
		{
			CQuote& quote = container::emplace_back(m_pendingQuotes, strKey, info);
			quote.m_bStale = true;
		}
		else if (!container::with(m_pendingQuotes, strKey))
		{
			CQuote& quote = container::emplace_back(m_pendingQuotes, strKey);
			bool bFind = false;
			{
				std::shared_lock quoteLock(m_mtx_quotes);
				bFind = container::try_vfind(m_quotes, strKey, quote);
			}
			quote.m_security = info;
			if (!bFind)
			{
				quote.m_bStale = true;
			}
		}
	}
	m_cv_pendingQuotes.notify_one();
}

bool CHQService::SubscribeQuote(const CSecurity& info)
{
	std::string strSecurity = info.String();
	request::_TyParams parameters{
		{ "security", strSecurity },
		{ "channel", "quote" }
	};
	return Subscribe("watchlist:" + strSecurity, parameters);
}

bool CHQService::UnsubscribeQuote(const CSecurity& info)
{
	std::string strSecurity = info.String();
	request::_TyParams parameters{
		{ "security", strSecurity },
		{ "channel", "quote" }
	};
	return Unsubscribe("watchlist:" + strSecurity, parameters);
}

bool CHQService::SubscribeQuotes(const std::vector<CSecurity>& securities)
{
	if (securities.empty())
	{
		return true;
	}
	CRequest req = request::Subscription(securities, std::vector<Channel>{ Channel::quote });
	std::lock_guard<std::mutex> lock(m_mtx_subscriptions);
	for (const CSecurity& security : securities)
	{
		std::string strKey = "watchlist:" + security.String();
		m_subscriptions.insert_or_assign(strKey, request::_TyParams{ { "security", security.String() }, { "channel", "quote" } });
		m_cancelingSubscriptions.erase(strKey);
		m_confirmedSubscriptions.erase(strKey);
		m_subscriptionRequests.insert_or_assign(strKey, req.GetId());
	}
	return SendRequest(req);
}

bool CHQService::UnsubscribeQuotes(const std::vector<CSecurity>& securities)
{
	if (securities.empty())
	{
		return true;
	}
	CRequest req = request::UnSubscription(securities, std::vector<Channel>{ Channel::quote });
	std::lock_guard<std::mutex> lock(m_mtx_subscriptions);
	for (const CSecurity& security : securities)
	{
		std::string strKey = "watchlist:" + security.String();
		m_subscriptions.erase(strKey);
		m_cancelingSubscriptions.emplace(strKey);
		m_confirmedSubscriptions.erase(strKey);
		m_subscriptionRequests.insert_or_assign(strKey, req.GetId());
	}
	return SendRequest(req);
}

bool CHQService::SubscribeDepth(const CSecurity& info)
{
	std::string strSecurity = info.String();
	request::_TyParams parameters{
		{ "security", strSecurity },
		{ "channel", "depth" }
	};
	return Subscribe("depth:" + strSecurity, parameters);
}

bool CHQService::UnsubscribeDepth(const CSecurity& info)
{
	std::string strSecurity = info.String();
	request::_TyParams parameters{
		{ "security", strSecurity },
		{ "channel", "depth" }
	};
	return Unsubscribe("depth:" + strSecurity, parameters);
}

bool CHQService::QueryHistory(const CSecurity& info, MarketBarPeriod period, std::int64_t nBeginTime, std::int64_t nEndTime, _TyRequestId* requestId, int tradingDays)
{
	CRequest request = request::QueryMarketBars(info, ChannelName(period), nBeginTime, nEndTime);
	if (MarketBarPeriod::Intraday == period && 0 < tradingDays)
	{
		request.SetExtraData("trading_days", std::to_string(tradingDays));
	}
	if (nullptr != requestId)
	{
		*requestId = request.GetId();
	}
	{
		std::lock_guard<std::mutex> lock(m_mtx_historyRequests);
		m_historyRequests.emplace(request.GetId(), CHistoryRequest{ { request.GetId(), info.String(), period }, std::chrono::steady_clock::now() + std::chrono::seconds(20) });
	}
	if (SendRequest(request))
	{
		return true;
	}
	request.SetErrorInfo(-1, "历史行情请求发送失败");
	OnRequestReply(request);
	return false;
}

bool CHQService::QuerySecurities()
{
	return SendRequest(request::QueryMarketSecurities());
}

bool CHQService::QueryMarketOverview()
{
	CRequest req;
	req.SetType(_TyRequest::MARKET_QUOTE_QUERY);
	req.SetExtraData("view", "market_overview");
	m_latest_market_overview_request.store(req.GetId());
	if (SendRequest(req))
	{
		return true;
	}
	OnMarketOverviewReply(req);
	return false;
}

bool CHQService::QuerySectors(SectorType type)
{
	CRequest req = request::QueryMarketSectors(type);
	m_nLatestSectorListRequest.store(req.GetId());
	if (SendRequest(req))
	{
		return true;
	}
	req.SetErrorInfo(-1, "板块查询请求发送失败");
	OnRequestReply(req);
	return false;
}

bool CHQService::QuerySectorConstituents(SectorType type, const std::string& strSectorCode, std::uint64_t* pRequestId)
{
	CRequest req = request::QueryMarketSectorConstituents(type, strSectorCode);
	if (nullptr != pRequestId)
	{
		*pRequestId = req.GetId();
	}
	m_nLatestSectorConstituentsRequest.store(req.GetId());
	if (SendRequest(req))
	{
		return true;
	}
	req.SetErrorInfo(-1, "成分股查询请求发送失败");
	OnRequestReply(req);
	return false;
}

bool CHQService::Subscribe(const std::string& strKey, const request::_TyParams& param)
{
	if (strKey.empty())
	{
		return false;
	}
	std::lock_guard<std::mutex> lock(m_mtx_subscriptions);
	if (strKey.starts_with("depth:") && 1 < ++m_depth_users[strKey])
	{
		return true;
	}
	const auto mIter = m_subscriptions.find(strKey);
	if (m_subscriptions.end() != mIter && param == mIter->second && m_confirmedSubscriptions.contains(strKey))
	{
		return IsAuthenticated();
	}
	CRequest req = request::Subscription(param);
	m_subscriptions.insert_or_assign(strKey, param);
	m_confirmedSubscriptions.erase(strKey);
	m_cancelingSubscriptions.erase(strKey);
	m_subscriptionRequests.insert_or_assign(strKey, req.GetId());
	return SendRequest(req);
}

bool CHQService::Unsubscribe(const std::string& strKey, const request::_TyParams& param)
{
	std::lock_guard<std::mutex> lock(m_mtx_subscriptions);
	if (strKey.starts_with("depth:"))
	{
		const auto mIter = m_depth_users.find(strKey);
		if (m_depth_users.end() == mIter)
		{
			return false;
		}
		if (0 < --mIter->second)
		{
			return true;
		}
		m_depth_users.erase(mIter);
	}
	if (0 == m_subscriptions.erase(strKey) && !m_cancelingSubscriptions.contains(strKey))
	{
		return false;
	}
	CRequest req = request::UnSubscription(param);
	m_confirmedSubscriptions.erase(strKey);
	m_cancelingSubscriptions.emplace(strKey);
	m_subscriptionRequests.insert_or_assign(strKey, req.GetId());
	return SendRequest(req);
}

void CHQService::RestoreSubscriptions()
{
	std::lock_guard<std::mutex> lock(m_mtx_subscriptions);
	std::vector<CSecurity> quoteSubscriptions;
	quoteSubscriptions.reserve(m_subscriptions.size());
	for (const auto& v : m_subscriptions)
	{
		const std::string& strSecurity = container::vfind(v.second, "security");
		const std::string& strChannel = container::vfind(v.second, "channel");
		CSecurity security = ParseSecurity(strSecurity);
		if (security.IsValid() && ("quote" == strChannel))
		{
			quoteSubscriptions.emplace_back(std::move(security));
		}
		else
		{
			CRequest req = request::Subscription(v.second);
			m_subscriptionRequests.insert_or_assign(v.first, req.GetId());
			SendRequest(req);
		}
	}
	constexpr std::size_t BatchSize = 200;
	for (std::size_t nOffset = 0; quoteSubscriptions.size() > nOffset; nOffset += BatchSize)
	{
		std::size_t nEnd = (std::min)(quoteSubscriptions.size(), nOffset + BatchSize);
		std::vector<CSecurity> batch(quoteSubscriptions.begin() + nOffset, quoteSubscriptions.begin() + nEnd);
		CRequest req = request::Subscription(batch, std::vector<Channel>{ Channel::quote });
		for (const CSecurity& security : batch)
		{
			m_subscriptionRequests.insert_or_assign("watchlist:" + security.String(), req.GetId());
		}
		SendRequest(req);
	}
}

bool CHQService::FindQuote(const CSecurity& info, CQuote& result) const
{
	std::shared_lock lock(m_mtx_quotes);
	return container::try_vfind(m_quotes, info.String(), result);
}

bool CHQService::FindDepth(const CSecurity& info, CMarketDepth& result) const
{
	std::shared_lock lock(m_mtx_depths);
	return container::try_vfind(m_depths, info.String(), result);
}

bool CHQService::FindHistory(const CSecurity& info, MarketBarPeriod period, std::vector<CMarketBar>& result) const
{
	std::shared_lock lock(m_mtx_history);
	return container::try_vfind(m_history, HistoryKey(info.String(), period), result);
}

std::vector<CIndicatorPoint> CHQService::CalculateMovingAverage(const std::vector<CMarketBar>& bars, std::size_t nPeriod) const
{
	std::vector<CIndicatorPoint> values;
	values.reserve(bars.size());
	if (0 == nPeriod)
	{
		return values;
	}

	double fSum = 0.0;
	std::deque<double> window;
	for (const auto& v : bars)
	{
		window.emplace_back(v.m_fClose);
		fSum += v.m_fClose;
		if (nPeriod < window.size())
		{
			fSum -= window.front();
			window.pop_front();
		}
		bool bValid = nPeriod == window.size();
		values.emplace_back(CIndicatorPoint{ v.m_nBeginTime, bValid ? fSum / static_cast<double>(nPeriod) : 0.0, bValid });
	}
	return values;
}

CDataTableView CHQService::GetQuoteTableView() const
{
	return m_quoteTable.GetView();
}

std::vector<CSecurity> CHQService::GetSecurities() const
{
	std::shared_lock lock(m_mtx_securities);
	return m_securities;
}

std::vector<CSectorInfo> CHQService::GetSectors() const
{
	std::shared_lock lock(m_mtx_sectors);
	return m_sectors;
}

CMarketRuntimeMetrics CHQService::GetRuntimeMetrics() const
{
	CMarketRuntimeMetrics metrics;
	metrics.m_nQuoteReceived = m_runtimeMetrics.m_nQuoteReceived.load();
	metrics.m_nQuoteAccepted = m_runtimeMetrics.m_nQuoteAccepted.load();
	metrics.m_nQuoteDuplicates = m_runtimeMetrics.m_nQuoteDuplicates.load();
	metrics.m_nQuoteOutOfOrder = m_runtimeMetrics.m_nQuoteOutOfOrder.load();
	metrics.m_nQuoteSequenceGaps = m_runtimeMetrics.m_nQuoteSequenceGaps.load();
	metrics.m_nQuoteWithoutSequence = m_runtimeMetrics.m_nQuoteWithoutSequence.load();
	metrics.m_nQuoteQueueOverwrites = m_runtimeMetrics.m_nQuoteQueueOverwrites.load();
	metrics.m_nQuoteQueueDrops = m_runtimeMetrics.m_nQuoteQueueDrops.load();
	metrics.m_nPendingQuoteLimit = m_runtimeMetrics.m_nPendingQuoteLimit.load();
	{
		std::lock_guard<std::mutex> lock(m_mtx_pendingQuotes);
		metrics.m_nPendingQuoteCount = m_pendingQuotes.size();
	}
	return metrics;
}

void CHQService::SetPendingQuoteLimit(std::size_t count)
{
	m_runtimeMetrics.m_nPendingQuoteLimit.store((std::max)(std::size_t(1), count));
}

bool CHQService::AcceptQuoteSequence(std::uint64_t sequence)
{
	if (0 == sequence)
	{
		++m_runtimeMetrics.m_nQuoteWithoutSequence;
		return true;
	}
	std::uint64_t previous = m_runtimeMetrics.m_nLastQuoteSequence.load();
	while (true)
	{
		if (sequence == previous)
		{
			++m_runtimeMetrics.m_nQuoteDuplicates;
			return false;
		}
		if (sequence < previous)
		{
			++m_runtimeMetrics.m_nQuoteOutOfOrder;
			return false;
		}
		if (m_runtimeMetrics.m_nLastQuoteSequence.compare_exchange_weak(previous, sequence))
		{
			break;
		}
	}
	if ((0 != previous) && (previous + 1 < sequence))
	{
		m_runtimeMetrics.m_nQuoteSequenceGaps.fetch_add(sequence - previous - 1);
	}
	return true;
}

void CHQService::EnqueueQuote(const CQuote& quote)
{
	std::string strSecurity = quote.m_security.String();
	{
		std::lock_guard<std::mutex> lock(m_mtx_pendingQuotes);
		const auto mIter = m_pendingQuotes.find(strSecurity);
		if (m_pendingQuotes.end() != mIter)
		{
			mIter->second = quote;
			++m_runtimeMetrics.m_nQuoteQueueOverwrites;
		}
		else if (m_runtimeMetrics.m_nPendingQuoteLimit.load() <= m_pendingQuotes.size())
		{
			++m_runtimeMetrics.m_nQuoteQueueDrops;
			return;
		}
		else
		{
			m_pendingQuotes.emplace(std::move(strSecurity), quote);
		}
	}
	m_cv_pendingQuotes.notify_one();
}

void CHQService::QuoteWorkerLoop()
{
	std::chrono::steady_clock::time_point nextExpiry = std::chrono::steady_clock::now();
	while (!m_bStopping.load())
	{
		decltype(m_pendingQuotes) quotes;
		{
			std::unique_lock<std::mutex> lock(m_mtx_pendingQuotes);
			m_cv_pendingQuotes.wait_for(lock, std::chrono::milliseconds(20), [this]()
			{
				return m_bStopping.load();
			});
			quotes.swap(m_pendingQuotes);
		}
		std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
		if (nextExpiry <= now)
		{
			ExpireHistoryRequests(false);
			nextExpiry = now + std::chrono::seconds(1);
		}
		if (!quotes.empty())
		{
			FlushQuotes(quotes);
		}
	}
}

void CHQService::ExpireHistoryRequests(bool disconnected)
{
	std::vector<CMarketHistoryEvent> expired;
	{
		std::lock_guard<std::mutex> lock(m_mtx_historyRequests);
		std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
		for (auto request = m_historyRequests.begin(); m_historyRequests.end() != request;)
		{
			if (disconnected || request->second.m_deadline <= now)
			{
				expired.emplace_back(std::move(request->second.m_event));
				request = m_historyRequests.erase(request);
			}
			else
			{
				++request;
			}
		}
	}
	for (auto& event : expired)
	{
		event.m_strError = disconnected ? "行情连接已断开，历史查询已取消" : "历史行情查询超时";
		m_pump_history.Notify(event);
	}
}

void CHQService::FlushQuotes(std::unordered_map<std::string, CQuote>& quotes)
{
	CDataTableWriter writer = m_quoteTable.BeginWrite();
	for (const auto& v : quotes)
	{
		const CQuote& quote = v.second;
		const std::string& strSecurity = v.first;
		_TyDataRowId rowId = -1;
		if (!container::try_vfind(m_quoteRowIds, strSecurity, rowId))
		{
			rowId = m_nextQuoteRowId++;
			m_quoteRowIds.emplace(strSecurity, rowId);
			std::string strName;
			std::string strListingStatus;
			std::string strPinyinFullAliases;
			std::string strPinyinShortAliases;
			{
				std::lock_guard<std::mutex> lock(m_mtx_pendingQuotes);
				m_pendingSecurityUpdates.erase(strSecurity);
				container::try_vfind(m_securityNames, strSecurity, strName);
				container::try_vfind(m_securityPinyinFullAliases, strSecurity, strPinyinFullAliases);
				container::try_vfind(m_securityPinyinShortAliases, strSecurity, strPinyinShortAliases);
				MarketState status;
				if (container::try_vfind(m_securityStatuses, strSecurity, status))
				{
					strListingStatus = GetMarketStateString(status);
				}
			}
			double fChange = quote.m_fLastPrice - quote.m_fPreClose;
			double fPercent = 0.0 == quote.m_fPreClose ? 0.0 : fChange * 100.0 / quote.m_fPreClose;
			writer.AddRow(rowId, { strSecurity, strName, quote.m_fLastPrice, fChange, fPercent, quote.m_fPreClose, quote.m_nVolume, std::string(quote.m_bStale ? "已延迟" : "交易中"), quote.m_nSequence, strListingStatus, MarketCategory(strSecurity), strPinyinFullAliases, strPinyinShortAliases, quote.m_turnover });
			continue;
		}

		std::string strName;
		std::string strListingStatus;
		std::string strPinyinFullAliases;
		std::string strPinyinShortAliases;
		bool bMetadataChanged = false;
		{
			std::lock_guard<std::mutex> lock(m_mtx_pendingQuotes);
			bMetadataChanged = 0 != m_pendingSecurityUpdates.erase(strSecurity);
			if (bMetadataChanged)
			{
				container::try_vfind(m_securityNames, strSecurity, strName);
				container::try_vfind(m_securityPinyinFullAliases, strSecurity, strPinyinFullAliases);
				container::try_vfind(m_securityPinyinShortAliases, strSecurity, strPinyinShortAliases);
				MarketState status;
				if (container::try_vfind(m_securityStatuses, strSecurity, status))
				{
					strListingStatus = GetMarketStateString(status);
				}
			}
		}
		double fChange = quote.m_fLastPrice - quote.m_fPreClose;
		double fPercent = 0.0 == quote.m_fPreClose ? 0.0 : fChange * 100.0 / quote.m_fPreClose;
		if (bMetadataChanged)
		{
			writer.SetValue(rowId, static_cast<_TyDataColumnId>(MarketQuoteColumn::Name), strName);
			writer.SetValue(rowId, static_cast<_TyDataColumnId>(MarketQuoteColumn::ListingStatus), strListingStatus);
			writer.SetValue(rowId, static_cast<_TyDataColumnId>(MarketQuoteColumn::Market), MarketCategory(strSecurity));
			writer.SetValue(rowId, static_cast<_TyDataColumnId>(MarketQuoteColumn::PinyinFullAliases), strPinyinFullAliases);
			writer.SetValue(rowId, static_cast<_TyDataColumnId>(MarketQuoteColumn::PinyinShortAliases), strPinyinShortAliases);
		}
		writer.SetValue(rowId, static_cast<_TyDataColumnId>(MarketQuoteColumn::Turnover), quote.m_turnover);
		writer.SetValue(rowId, static_cast<_TyDataColumnId>(MarketQuoteColumn::LastPrice), quote.m_fLastPrice);
		writer.SetValue(rowId, static_cast<_TyDataColumnId>(MarketQuoteColumn::Change), fChange);
		writer.SetValue(rowId, static_cast<_TyDataColumnId>(MarketQuoteColumn::Percent), fPercent);
		writer.SetValue(rowId, static_cast<_TyDataColumnId>(MarketQuoteColumn::PreClose), quote.m_fPreClose);
		writer.SetValue(rowId, static_cast<_TyDataColumnId>(MarketQuoteColumn::Volume), quote.m_nVolume);
		writer.SetValue(rowId, static_cast<_TyDataColumnId>(MarketQuoteColumn::Status), std::string(quote.m_bStale ? "已延迟" : "交易中"));
		writer.SetValue(rowId, static_cast<_TyDataColumnId>(MarketQuoteColumn::Sequence), quote.m_nSequence);
	}

	auto [view, changes] = writer.Commit();
	m_pump_quote_table.Notify(CQuoteTableEvent{ std::move(view), std::move(changes) });
}

bool CHQService::OnRequestReply(const CRequest& req)
{
	const auto mIter = m_request_handler.find(req.GetType());
	if (m_request_handler.end() != mIter)
	{
		return mIter->second(req);
	}
	return false;
}

bool CHQService::OnMarketOverviewReply(const CRequest& req)
{
	std::uint64_t requestId = req.GetId();
	if (0 == requestId || !m_latest_market_overview_request.compare_exchange_strong(requestId, 0))
	{
		return false;
	}
	m_pump_market_overview.Notify(req.GetExtraData("market_overview"));
	return true;
}

bool CHQService::OnSectorListReply(const CRequest& req)
{
	std::uint64_t requestId = req.GetId();
	if (0 == requestId || !m_nLatestSectorListRequest.compare_exchange_strong(requestId, 0))
	{
		return false;
	}
	CSectorListEvent ev;
	ev.m_nRequestId = req.GetId();
	ev.m_type = SectorType::industry;
	std::optional<std::pair<int, std::string>> err = req.GetErrorInfo();
	const _TyReqData& message = req.GetData();
	if (err.has_value() && (0 != err->first))
	{
		ev.m_strError = err->second.empty() ? "板块查询失败" : err->second;
	}
	else if (!message.has_sector_list())
	{
		ev.m_strError = "板块响应缺少数据";
	}
	else
	{
		const _TySectorList& data = message.sector_list();
		ev.m_type = static_cast<SectorType>(data.type());
		ev.m_sectors.reserve(data.sectors_size());
		for (const auto& v : data.sectors())
		{
			ev.m_sectors.emplace_back(ParseSector(v, ev.m_type));
		}
		{
			std::unique_lock lock(m_mtx_sectors);
			m_sectors = ev.m_sectors;
		}
	}
	m_pump_sector_list.Notify(ev);
	return true;
}

namespace
{
	CQuote InitialQuote(const CSecurity& security, const _TySecurityInfo& v)
	{
		CQuote initialQuote{ security };
		initialQuote.m_fPreClose = static_cast<double>(v.reference_pre_close()) / 10000.0;
		initialQuote.m_bStale = true;
		initialQuote.m_limit_up = v.limit_up() / 10000.0;
		initialQuote.m_limit_down = v.limit_down() / 10000.0;
		initialQuote.m_unlimited = v.no_price_limit();
		if (v.has_quote())
		{
			const _TyQuoteData& quote = v.quote();
			initialQuote.m_fLastPrice = ScaledPrice(quote.last_price(), quote.price_scale());
			initialQuote.m_fPreClose = ScaledPrice(quote.pre_close(), quote.price_scale());
			initialQuote.m_nVolume = quote.volume();
			initialQuote.m_turnover = quote.turnover();
			initialQuote.m_open = ScaledPrice(quote.open_price(), quote.price_scale());
			initialQuote.m_high = ScaledPrice(quote.high_price(), quote.price_scale());
			initialQuote.m_low = ScaledPrice(quote.low_price(), quote.price_scale());
			initialQuote.m_exchange_time = quote.exchange_time_ms();
			initialQuote.m_bStale = quote.stale();
		}
		return initialQuote;
	}
} // namespace

bool CHQService::OnSectorConstituentsReply(const CRequest& req)
{
	std::uint64_t requestId = req.GetId();
	if (0 == requestId || !m_nLatestSectorConstituentsRequest.compare_exchange_strong(requestId, 0))
	{
		return false;
	}
	CSectorConstituentsEvent ev;
	ev.m_nRequestId = req.GetId();
	std::optional<std::pair<int, std::string>> err = req.GetErrorInfo();
	const _TyReqData& message = req.GetData();
	if (err.has_value() && (0 != err->first))
	{
		ev.m_strError = err->second.empty() ? "成分股查询失败" : err->second;
	}
	else if (!message.has_sector_constituents())
	{
		ev.m_strError = "成分股响应缺少数据";
	}
	else
	{
		const _TySectorConstituents& data = message.sector_constituents();
		SectorType type = static_cast<SectorType>(data.type());
		ev.m_sector = ParseSector(data.sector(), type);
		ev.m_securities.reserve(data.securities_size());
		for (const auto& v : data.securities())
		{
			CSecurity security(v.security().symbol(), v.name(), ToExchange(v.security().exchange()), ParseMarketState(v.status()));
			security.m_pinyinFullAliases.assign(v.pinyin_full_aliases().begin(), v.pinyin_full_aliases().end());
			security.m_pinyinShortAliases.assign(v.pinyin_short_aliases().begin(), v.pinyin_short_aliases().end());
			if (!security.IsValid())
			{
				continue;
			}
			ev.m_securities.emplace_back(security);
			CQuote initialQuote = InitialQuote(security, v);
			RegisterSecurity(security, 0.0 < initialQuote.m_fLastPrice || 0.0 < initialQuote.m_fPreClose ? &initialQuote : nullptr);
		}
	}
	m_pump_sector_constituents.Notify(ev);
	return true;
}

bool CHQService::OnSecurityListReply(const CRequest& req)
{
	const _TyReqData& message = req.GetData();
	if (!message.has_security_list())
	{
		return false;
	}
	const _TySecurityList& data = message.security_list();
	CSecurityListEvent ev;
	ev.m_version = data.version();
	ev.m_securities.reserve(data.securities_size());
	for (const auto& v : data.securities())
	{
		std::string strExchange = ExchangeSuffix(v.security().exchange());
		if (strExchange.empty())
		{
			continue;
		}
		CSecurity security(v.security().symbol(), v.name(), ToExchange(v.security().exchange()), ParseMarketState(v.status()));
		security.m_pinyinFullAliases.assign(v.pinyin_full_aliases().begin(), v.pinyin_full_aliases().end());
		security.m_pinyinShortAliases.assign(v.pinyin_short_aliases().begin(), v.pinyin_short_aliases().end());
		if (Exchange::sse == security.m_hq || Exchange::szse == security.m_hq || Exchange::bse == security.m_hq || Exchange::hkex == security.m_hq)
		{
			CQuote initial = InitialQuote(security, v);
			RegisterSecurity(security, &initial);
		}
		ev.m_securities.emplace_back(std::move(security));
	}
	{
		std::unique_lock lock(m_mtx_securities);
		m_securities = ev.m_securities;
	}
	std::vector<CSecurity> subscriptions;
	subscriptions.reserve(ev.m_securities.size());
	for (const auto& v : ev.m_securities)
	{
		if ((Exchange::sse != v.m_hq) && (Exchange::szse != v.m_hq) && (Exchange::bse != v.m_hq) && (Exchange::hkex != v.m_hq))
		{
			continue;
		}
		if (MarketState::delisted != v.m_status)
		{
			subscriptions.emplace_back(v);
		}
	}
	if (IsAuthenticated())
	{
		constexpr std::size_t BatchSize = 1000;
		std::size_t nSize = subscriptions.size();
		for (std::size_t nOffset = 0; nSize > nOffset; nOffset += BatchSize)
		{
			std::size_t nEnd = (std::min)(nSize, nOffset + BatchSize);
			SubscribeQuotes(std::vector<CSecurity>(subscriptions.begin() + nOffset, subscriptions.begin() + nEnd));
		}
	}
	m_pump_security_list.Notify(ev);
	return true;
}

bool CHQService::OnDepthReply(const CRequest& req)
{
	const _TyReqData& message = req.GetData();
	if (!message.has_depth())
	{
		return false;
	}
	const _TyDepthData& data = message.depth();
	CMarketDepth value;
	value.m_security = CSecurity(data.security().symbol(), ToExchange(data.security().exchange()));
	if (!value.m_security.IsValid())
	{
		return false;
	}
	value.m_nExchangeTime = data.exchange_time_ms();
	value.m_bStale = data.stale();
	value.m_bids.reserve(data.bids_size());
	value.m_asks.reserve(data.asks_size());
	for (const auto& v : data.bids())
	{
		value.m_bids.emplace_back(CPriceLevel{ ScaledPrice(v.price(), v.price_scale()), v.volume() });
	}
	for (const auto& v : data.asks())
	{
		value.m_asks.emplace_back(CPriceLevel{ ScaledPrice(v.price(), v.price_scale()), v.volume() });
	}
	{
		std::unique_lock lock(m_mtx_depths);
		m_depths.insert_or_assign(value.m_security.String(), value);
	}
	m_pump_depth.Notify(value);
	return true;
}

bool CHQService::OnHistoryReply(const CRequest& req)
{
	CMarketHistoryEvent ev;
	{
		std::lock_guard<std::mutex> lock(m_mtx_historyRequests);
		const auto mIter = m_historyRequests.find(req.GetId());
		if (m_historyRequests.end() == mIter)
		{
			return false;
		}
		ev = std::move(mIter->second.m_event);
		m_historyRequests.erase(mIter);
	}
	std::optional<std::pair<int, std::string>> err = req.GetErrorInfo();
	const _TyReqData& message = req.GetData();
	if (err.has_value() && (0 != err->first))
	{
		ev.m_strError = err->second.empty() ? "历史行情查询失败" : err->second;
	}
	else if (!message.has_query_response())
	{
		ev.m_strError = "历史行情响应缺少数据";
	}
	else
	{
		const _TyQueryResponse& data = message.query_response();
		Channel channel = static_cast<Channel>(data.channel());
		if ((ev.m_strSecurity != SecurityName(data.security())) || (ChannelName(ev.m_period) != GetChannelString(channel)))
		{
			ev.m_strError = "历史行情响应与请求不匹配";
		}
		else
		{
			ev.m_bars.reserve(data.bars_size());
			for (const auto& v : data.bars())
			{
				ev.m_bars.emplace_back(CMarketBar{ v.begin_time_ms(), ScaledPrice(v.open_price(), v.price_scale()), ScaledPrice(v.high_price(), v.price_scale()), ScaledPrice(v.low_price(), v.price_scale()), ScaledPrice(v.close_price(), v.price_scale()), v.volume(), v.turnover() });
			}
			std::unique_lock lock(m_mtx_history);
			m_history.insert_or_assign(HistoryKey(ev.m_strSecurity, ev.m_period), ev.m_bars);
		}
	}
	m_pump_history.Notify(ev);
	return true;
}

bool CHQService::OnQuoteReply(const CRequest& req)
{
	const _TyReqData& message = req.GetData();
	if (!message.has_quote())
	{
		return false;
	}
	const _TyQuoteData& quote = message.quote();
	++m_runtimeMetrics.m_nQuoteReceived;
	std::uint64_t sequence = ParseSequence(req.GetExtraData());
	if (!AcceptQuoteSequence(sequence))
	{
		return false;
	}
	if ((0 > quote.price_scale()) || (8 < quote.price_scale()))
	{
		return false;
	}

	CQuote value;
	value.m_security = CSecurity(quote.security().symbol(), ToExchange(quote.security().exchange()));
	if (!value.m_security.IsValid())
	{
		return false;
	}
	value.m_nSequence = sequence;
	value.m_fLastPrice = ScaledPrice(quote.last_price(), quote.price_scale());
	value.m_fPreClose = ScaledPrice(quote.pre_close(), quote.price_scale());
	value.m_nVolume = quote.volume();
	value.m_turnover = quote.turnover();
	value.m_open = ScaledPrice(quote.open_price(), quote.price_scale());
	value.m_high = ScaledPrice(quote.high_price(), quote.price_scale());
	value.m_low = ScaledPrice(quote.low_price(), quote.price_scale());
	value.m_exchange_time = quote.exchange_time_ms();
	value.m_bStale = quote.stale();
	++m_runtimeMetrics.m_nQuoteAccepted;
	{
		std::unique_lock lock(m_mtx_quotes);
		CQuote& cached = m_quotes[value.m_security.String()];
		value.m_limit_up = cached.m_limit_up;
		value.m_limit_down = cached.m_limit_down;
		value.m_unlimited = cached.m_unlimited;
		cached = value;
	}
	EnqueueQuote(value);

	m_pump_quote.Notify(value);
	return true;
}

bool CHQService::OnSubscriptionAck(const CRequest& req)
{
	const _TyReqData& message = req.GetData();
	std::lock_guard<std::mutex> lock(m_mtx_subscriptions);
	if (!message.has_subscription_ack())
	{
		bool bMatched = false;
		for (auto mIter = m_subscriptionRequests.begin(); m_subscriptionRequests.end() != mIter;)
		{
			if (req.GetId() == mIter->second)
			{
				bMatched = true;
				if (_TyRequest::MARKET_UNSUBSCRIBE == req.GetType())
				{
					m_cancelingSubscriptions.erase(mIter->first);
				}
				else
				{
					m_confirmedSubscriptions.erase(mIter->first);
				}
				mIter = m_subscriptionRequests.erase(mIter);
			}
			else
			{
				++mIter;
			}
		}
		return bMatched;
	}
	const _TySubscriptionAck& ack = message.subscription_ack();
	for (const auto& result : ack.results())
	{
		if (hqmarket::market::v1::CHANNEL_QUOTE != result.channel() && hqmarket::market::v1::CHANNEL_DEPTH != result.channel())
		{
			continue;
		}
		CSecurity security(result.security().symbol(), ToExchange(result.security().exchange()));
		std::string strKey = (hqmarket::market::v1::CHANNEL_QUOTE == result.channel() ? "watchlist:" : "depth:") + security.String();
		const auto pending = m_subscriptionRequests.find(strKey);
		if (m_subscriptionRequests.end() == pending || req.GetId() != pending->second)
		{
			continue;
		}
		m_subscriptionRequests.erase(pending);
		bool accepted = result.accepted() && !req.GetErrorInfo().has_value();
		if (_TyRequest::MARKET_UNSUBSCRIBE == req.GetType())
		{
			if (accepted && !m_subscriptions.contains(strKey))
			{
				m_cancelingSubscriptions.erase(strKey);
			}
		}
		else if (m_subscriptions.contains(strKey))
		{
			if (accepted)
			{
				m_confirmedSubscriptions.emplace(strKey);
			}
			else
			{
				m_confirmedSubscriptions.erase(strKey);
			}
		}
	}
	return true;
}

void CHQService::SetTraderCenter(CTraderCenter* pCenter)
{
	m_pTraderCenter = pCenter;
}

bool CHQService::IsAuthenticated() const noexcept
{
	return (nullptr != m_pTraderCenter) && m_pTraderCenter->IsAuthenticated();
}

bool CHQService::SendRequest(const CRequest& request)
{
	return (nullptr != m_pTraderCenter) && m_pTraderCenter->SendRequest(request);
}
