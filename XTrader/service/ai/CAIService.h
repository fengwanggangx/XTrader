#pragma once

#include "../../request/request.h"

#include <QObject>
#include <QTimer>
#include <string>

class CTraderCenter;

class CAIService final : public QObject
{
public:
	using _TyReplyHandler = std::function<void(const request::ai::ChatResponse&)>;

	CAIService();
	void Reset();
	void SetTraderCenter(CTraderCenter* pCenter);
	void SetReplyHandler(_TyReplyHandler&& handler);
	bool Send(const std::string& text, const _TyAccountIndex& account = {});
	bool OnRequestReply(const CRequest& req);

private:
	void Finish(const request::ai::ChatResponse& response);
	void CancelPending();

	CTraderCenter* m_center{ nullptr };
	QTimer m_timeout;
	_TyReplyHandler m_handler;
	_TyRequestId m_pending{ 0 };
	std::string m_conversation;
	std::string m_result;
};
