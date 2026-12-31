#ifndef HQMARKET_SYSTEM_CBOOTLOADER_H
#define HQMARKET_SYSTEM_CBOOTLOADER_H

#include "CSession.h"
#include "CTraderCenter.h"
#include "CLoginService.h"
#include "../service/strategy/CStrategyService.h"
#include "../service/hqmarket/CHQService.h"
#include "../service/account/CAccountService.h"
#include "../service/watchlist/CWatchlistService.h"
#include "../service/ai/CAIService.h"

#include <memory>
#include <string>
#include <filesystem>

class CBootLoader final
{
public:
	CBootLoader();
	~CBootLoader();
	CBootLoader(const CBootLoader& arg) = delete;
	CBootLoader& operator=(const CBootLoader& arg) = delete;

	CTraderServices& GetServices();
	bool Initialize();
	bool Run();
	void Stop();
	void Finalize();
	const std::filesystem::path& GetRoot() const;
	const std::string& GetLastError() const;
	int GetErrorCode() const;

private:
	// Owned here; Finalize drains callbacks before releasing dependencies.
	std::unique_ptr<CSession> m_session;
	std::unique_ptr<CLoginService> m_login_service;
	std::unique_ptr<CStrategyService> m_strategy_service;
	std::unique_ptr<CHQService> m_hq_service;
	std::unique_ptr<CAccountService> m_account_service;
	std::unique_ptr<CWatchlistService> m_watchlist_service;
	std::unique_ptr<CAIService> m_ai;
	std::unique_ptr<CTraderServices> m_services;
	std::unique_ptr<CTraderCenter> m_trader_center;
	std::filesystem::path m_exec;
	std::filesystem::path m_path_py_runtime;
	std::filesystem::path m_path_py_scripts;
	std::string m_last_error;
	int m_error_code{ 0 };
	bool m_initialized{ false };
	bool m_net_initialized{ false };
	bool m_database_initialized{ false };
};

#endif
