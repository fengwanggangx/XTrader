#include "CBootLoader.h"
#include "CTraderCenter.h"
#include "../components/CDataTableModel.h"
#include <QCoreApplication>
#include <QDebug>
#include "../service/strategy/CStrategyService.h"
#include "../service/hqmarket/CHQService.h"
#include "../service/account/CAccountService.h"
#include "../service/watchlist/CWatchlistService.h"
#include "../database/CDBEngine.h"
#include "../database/IDataBase.h"
#include "../network/common_net.h"
#include <ini/CINIHandler.h>
#include <exception>
#include <stdexcept>
#include <utility>

CBootLoader::CBootLoader() = default;

CBootLoader::~CBootLoader()
{
	Finalize();
}

bool CBootLoader::Initialize()
{
	if (m_initialized)
	{
		return true;
	}

	m_error_code = 0;
	m_last_error.clear();
	try
	{
		m_exec = std::filesystem::current_path();
		if (nullptr != QCoreApplication::instance())
		{
			std::filesystem::path appDir = QCoreApplication::applicationDirPath().toStdWString();
			if (!appDir.empty() && std::filesystem::exists(appDir / "sql" / "table_create.sql"))
			{
				m_exec = std::move(appDir);
			}
		}
		if (!net::EnvInitialize())
		{
			m_error_code = 1;
			m_last_error = "Failed to enable libevent thread support";
			return false;
		}
		m_net_initialized = true;

		ini::CINIHandler& hIni = ini::CINIHandler::InstanceRef();
		int nSqlitePoolSize = hIni.GetInt(ini::Config::System, "Sqlite", "pool_size");
		std::string strSqliteDB = hIni.GetString(ini::Config::System, "Sqlite", "db_name");
		if ((nSqlitePoolSize <= 0) || strSqliteDB.empty())
		{
			m_error_code = 2;
			m_last_error = "Sqlite parameters error";
			Finalize();
			return false;
		}

		db::CConnectParam dbParam("", 0, "", "", (m_exec / strSqliteDB).string(), "");
		m_database_initialized = true;
		if (0 != CDBEngine::InstanceRef().Initialize(db::em_database::sqlite, dbParam, nSqlitePoolSize))
		{
			m_error_code = 3;
			m_last_error = "Sqlite initialization failed";
			Finalize();
			return false;
		}
		db::_TyDBPtr db = CDBEngine::InstanceRef().GetDBPtr(db::em_database::sqlite);
		if ((nullptr == db) || (0 != db->ExecSqlFile(m_exec / "sql" / "table_create.sql")))
		{
			m_error_code = 4;
			m_last_error = "Failed to initialize Sqlite tables";
			Finalize();
			return false;
		}

		if (0 != db->ExecSqlFile(m_exec / "sql" / "table_header.sql"))
		{
			qWarning() << "Failed to initialize table_header in the local SQLite database";
		}
		if (!CDataTableModel::LoadHeaderConfig(*db))
		{
			qWarning() << "Failed to read table_header. Using default table layouts";
		}

		m_session = std::make_unique<CSession>();
		m_login_service = std::make_unique<CLoginService>();
		m_strategy_service = std::make_unique<CStrategyService>();
		m_hq_service = std::make_unique<CHQService>();
		m_account_service = std::make_unique<CAccountService>();
		m_watchlist_service = std::make_unique<CWatchlistService>();
		m_ai = std::make_unique<CAIService>();
		m_services = std::make_unique<CTraderServices>(*m_login_service, *m_strategy_service, *m_hq_service, *m_account_service, *m_watchlist_service, m_ai.get());
		m_trader_center = std::make_unique<CTraderCenter>();
		m_trader_center->Initialize(*m_session, *m_services);
		m_login_service->SetTraderCenter(m_trader_center.get());
		m_strategy_service->SetTraderCenter(m_trader_center.get());
		m_hq_service->SetTraderCenter(m_trader_center.get());
		m_account_service->SetTraderCenter(m_trader_center.get());
		m_watchlist_service->SetTraderCenter(m_trader_center.get());
		m_ai->SetTraderCenter(m_trader_center.get());
		m_initialized = true;
		return true;
	}
	catch (const std::exception& error)
	{
		Finalize();
		m_error_code = 5;
		m_last_error = std::string("Service initialization failed: ") + error.what();
		return false;
	}
	catch (...)
	{
		Finalize();
		throw;
	}
}

bool CBootLoader::Run()
{
	if (!m_initialized)
	{
		m_error_code = 4;
		m_last_error = "Boot loader is not initialized";
		return false;
	}
	return true;
}

void CBootLoader::Stop()
{
	if (nullptr != m_session)
	{
		m_session->Stop();
	}
}

void CBootLoader::Finalize()
{
	Stop();
	if (nullptr != m_trader_center)
	{
		m_trader_center->Finalize();
	}
	if (nullptr != m_login_service)
	{
		m_login_service->SetTraderCenter(nullptr);
	}
	if (nullptr != m_strategy_service)
	{
		m_strategy_service->SetTraderCenter(nullptr);
	}
	if (nullptr != m_hq_service)
	{
		m_hq_service->SetTraderCenter(nullptr);
	}
	if (nullptr != m_account_service)
	{
		m_account_service->SetTraderCenter(nullptr);
	}
	if (nullptr != m_watchlist_service)
	{
		m_watchlist_service->SetTraderCenter(nullptr);
	}
	if (nullptr != m_ai)
	{
		m_ai->SetTraderCenter(nullptr);
	}

	m_ai.reset();
	m_trader_center.reset();
	m_services.reset();
	m_account_service.reset();
	m_watchlist_service.reset();
	m_hq_service.reset();
	m_strategy_service.reset();
	m_login_service.reset();
	m_session.reset();
	if (m_database_initialized)
	{
		CDBEngine::InstanceRef().Close(db::em_database::sqlite);
		m_database_initialized = false;
	}
	if (m_net_initialized)
	{
		net::EnvCleanup();
		m_net_initialized = false;
	}
	m_initialized = false;
}

const std::string& CBootLoader::GetLastError() const
{
	return m_last_error;
}

int CBootLoader::GetErrorCode() const
{
	return m_error_code;
}

CTraderServices& CBootLoader::GetServices()
{
	if (nullptr == m_services)
	{
		throw std::logic_error("Boot loader services are not initialized");
	}
	return *m_services;
}
