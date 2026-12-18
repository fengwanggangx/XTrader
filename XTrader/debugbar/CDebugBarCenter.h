#pragma once

#include "../request/request.h"
#include <QString>
#include <chrono>
#include <vector>

enum class DebugKind
{
	Send,
	Receive,
	Log
};

struct DebugRecord
{
	DebugKind m_kind{ DebugKind::Log };
	_TyRequest m_type{ _TyRequest::UNKNOWN };
	_TyRequestId m_id{ 0 };
	uint64_t m_connection{ 0 };
	uint64_t m_pair{ 0 };
	int m_level{ 2 };
	qint64 m_time{ 0 };
	std::chrono::steady_clock::time_point m_tick;
	QString m_module;
	QString m_event;
	QString m_result;
	QString m_detail;

	bool IsMarketPush() const;
	qsizetype Bytes() const;
};

namespace DebugBar
{
	void Stop();
	void Start();
	bool IsEnabled();
	uint64_t Dropped();
	void SetCapture(bool market, bool heartbeat);
	std::vector<DebugRecord> TakeBatch();
	void Record(const CRequest& req, DebugKind kind, uint64_t connection, const char* failure = nullptr) noexcept;
	void Log(int level, std::string_view module, std::string_view message, std::chrono::system_clock::time_point time = std::chrono::system_clock::now()) noexcept;
} // namespace DebugBar
