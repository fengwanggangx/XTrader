#pragma once

class CLoginService;
class CStrategyService;
class CHQService;
class CAccountService;
class CWatchlistService;
class CAIService;

struct CTraderServices
{
	CLoginService& m_login;
	CStrategyService& m_strategy;
	CHQService& m_hq;
	CAccountService& m_account;
	CWatchlistService& m_watchlist;
	CAIService* m_ai{ nullptr };
};
