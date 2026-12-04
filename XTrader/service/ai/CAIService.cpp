#include "CAIService.h"

#include "../../request/request.pb.h"
#include "../../system/CTraderCenter.h"

#include <utility>

CAIService::CAIService()
{
	m_timeout.setSingleShot(true);
	connect(&m_timeout, &QTimer::timeout, this, [this]()
	{
		CancelPending();
		request::ai::ChatResponse response;
		response.set_status(request::ai::ChatResponse::FAILED);
		response.set_reply("智能量化请求超时");
		Finish(response);
	});
}

void CAIService::SetTraderCenter(CTraderCenter* pCenter)
{
	m_center = pCenter;
}

void CAIService::SetReplyHandler(_TyReplyHandler&& handler)
{
	m_handler = std::move(handler);
}

bool CAIService::Send(const std::string& text, const _TyAccountIndex& account)
{
	if ((nullptr == m_center) || (0 != m_pending) || text.empty() || (1024 < text.size()))
	{
		return false;
	}

	CRequest req;
	req.SetType(_TyRequest::AI_CHAT);
	if (IsAccountValid(account))
	{
		WriteAccountIdentity(account, req);
	}
	request::ai::ChatRequest chat;
	chat.set_request_id(std::to_string(req.GetId()));
	chat.set_conversation_id(m_conversation);
	chat.set_result_id(m_result);
	chat.set_text(text);
	req.SetData(chat);
	m_pending = req.GetId();
	if (!m_center->SendRequest(req))
	{
		m_pending = 0;
		return false;
	}

	m_timeout.start(15000);
	return true;
}

void CAIService::CancelPending()
{
	if ((0 != m_pending) && (nullptr != m_center))
	{
		CRequest req;
		req.SetType(_TyRequest::AI_CANCEL);
		request::ai::CancelRequest cancel;
		cancel.set_request_id(std::to_string(m_pending));
		cancel.set_conversation_id(m_conversation);
		req.SetData(cancel);
		m_center->SendRequest(req);
	}
	m_pending = 0;
	m_timeout.stop();
}

void CAIService::Reset()
{
	CancelPending();
	m_conversation.clear();
	m_result.clear();
}

bool CAIService::OnRequestReply(const CRequest& req)
{
	return QMetaObject::invokeMethod(this, [this, req]()
	{
		if ((0 == m_pending) || (m_pending != req.GetId()))
		{
			return;
		}
		const _TyReqData& data = req.GetData();
		if (data.has_ai_chat_response())
		{
			Finish(data.ai_chat_response());
			return;
		}

		request::ai::ChatResponse response;
		response.set_status(request::ai::ChatResponse::FAILED);
		std::optional<std::pair<int, std::string>> error = req.GetErrorInfo();
		response.set_reply(error && !error->second.empty() ? error->second : "智能量化响应缺少结果");
		Finish(response);
	}, Qt::QueuedConnection);
}

void CAIService::Finish(const request::ai::ChatResponse& response)
{
	m_pending = 0;
	m_timeout.stop();
	if (!response.conversation_id().empty())
	{
		m_conversation = response.conversation_id();
	}
	if (response.has_result())
	{
		m_result = response.result().result_id();
	}
	if (m_handler)
	{
		m_handler(response);
	}
}
