#include "CTcpClient.h"
#include "CNetTools.h"
#include "../basic/CDistributor.h"
#include "../request/request.h"
#include <event2/buffer.h>
#include <event2/bufferevent.h>
#include <utility>
#include <vector>
#include "CNetPool.h"

namespace net
{
	CTcpClient::CTcpClient(const std::string& strAddr, int nPort) : m_dispatcher(std::make_unique<_TyDistributor>()), m_strAddr(strAddr), m_nPort(nPort)
	{
	}

	CTcpClient::~CTcpClient()
	{
		Release();
	}

	void CTcpClient::CBufferEventDeleter::operator()(bufferevent* pEvent) const
	{
		if (nullptr != pEvent)
		{
			bufferevent_free(pEvent);
		}
	}

	int CTcpClient::Initialize()
	{
		if ((nullptr == GetNet()) || m_strAddr.empty() || (0 >= m_nPort) || (65535 < m_nPort))
		{
			return -1;
		}

		int nOptions = BEV_OPT_CLOSE_ON_FREE | BEV_OPT_DEFER_CALLBACKS | BEV_OPT_UNLOCK_CALLBACKS;
		if (net::IsThreadEnable())
		{
			nOptions |= BEV_OPT_THREADSAFE;
		}
		if (nullptr != m_pEvent)
		{
			return 0;
		}

		decltype(m_pEvent) pEvent;
		pEvent.reset(bufferevent_socket_new(GetNet(), -1, nOptions));
		if (nullptr == pEvent)
		{
			return -2;
		}

		sockaddr_in svr{};
		if (!net::FmtAddress(svr, m_nPort, m_strAddr))
		{
			return -3;
		}
		bufferevent_setcb(pEvent.get(), CTcpClient::Read_Callback, nullptr, CTcpClient::Event_Callback, this);
		if (0 != bufferevent_enable(pEvent.get(), EV_READ | EV_WRITE))
		{
			return -4;
		}
		if (0 != bufferevent_socket_connect(pEvent.get(), reinterpret_cast<sockaddr*>(&svr), sizeof(svr)))
		{
			return -5;
		}
		m_pEvent = std::move(pEvent);
		return 0;
	}

	void CTcpClient::Release()
	{
		ShutDown();
		net::_TyConnectionId id = m_id.exchange(-1);
		m_bConnected.store(false);
		if (0 <= id)
		{
			CNetPool::InstancePtr()->CloseAConnection(id);
		}
		m_pEvent.reset();
		if (nullptr != m_dispatcher)
		{
			m_dispatcher->StopAndWait();
		}
	}

	net::_TyConnectionId CTcpClient::GetId() const
	{
		return m_id.load();
	}

	bool CTcpClient::Send(const void* pData, std::size_t nLength)
	{
		net::_TyConnectionId id = m_id.load();
		if ((nullptr == pData) || (0 == nLength) || !m_bConnected.load() || (0 > id))
		{
			return false;
		}
		return CNetPool::InstancePtr()->Send(id, static_cast<const char*>(pData), nLength);
	}

	bool CTcpClient::SendRequest(const CRequest& req)
	{
		net::_TyConnectionId id = m_id.load();
		if (!m_bConnected.load() || (0 > id))
		{
			return false;
		}

		return net::SendRequest(id, req);
	}

	bool CTcpClient::SetReadTimeout(int nSeconds)
	{
		net::_TyConnectionId id = m_id.load();
		return m_bConnected.load() && (0 <= id) && CNetPool::InstancePtr()->SetReadTimeout(id, nSeconds);
	}

	void CTcpClient::RegisterHandler(_TyHandler&& handler)
	{
		if (nullptr != m_dispatcher)
		{
			m_dispatcher->RegisterHandler(std::move(handler));
		}
	}

	void CTcpClient::ClearHandlers()
	{
		if (nullptr != m_dispatcher)
		{
			m_dispatcher->ClearHandlers();
		}
	}

	bool CTcpClient::IsConnected() const
	{
		return m_bConnected.load();
	}

	std::size_t CTcpClient::OnRead(bufferevent* pEvent)
	{
		std::vector<std::unique_ptr<CRequest>> reqs;
		std::size_t sz = net::RequestFromBuffer(reqs, pEvent);
		if (nullptr != m_dispatcher)
		{
			std::vector<CNetEvent> events;
			events.reserve(reqs.size());
			for (auto& v : reqs)
			{
				events.emplace_back(em_event::request);
				auto& ev = events.back();
				ev.m_request = std::move(v);
			}
			m_dispatcher->Dispatch(std::move(events));
		}
		return sz;
	}

	void CTcpClient::OnConnected(bufferevent* pEvent)
	{
		_TyConnectionId id = CNetPool::InstancePtr()->RegisterAConnection(pEvent);
		if (0 > id)
		{
			m_bConnected.store(false);
			m_id.store(-1);
			if (nullptr != m_dispatcher)
			{
				std::vector<CNetEvent> events;
				events.emplace_back(em_event::error);
				events.back().m_error = EVUTIL_SOCKET_ERROR();
				m_dispatcher->Dispatch(std::move(events));
			}
			ShutDown();
			return;
		}
		m_pEvent.release();
		m_id.store(id);
		m_bConnected.store(true);
		if (nullptr != m_dispatcher)
		{
			std::vector<CNetEvent> events;
			events.emplace_back(em_event::connected, id);
			m_dispatcher->Dispatch(std::move(events));
		}
	}

	void CTcpClient::OnEvent(bufferevent* pEvent, short events)
	{
		if (nullptr == pEvent)
		{
			return;
		}
		if (0 == (events & (BEV_EVENT_EOF | BEV_EVENT_ERROR | BEV_EVENT_TIMEOUT)))
		{
			return;
		}

		int socketError = EVUTIL_SOCKET_ERROR();
		_TyConnectionId id = CNetPool::InstancePtr()->CloseAConnection(pEvent);
		m_bConnected.store(false);
		m_id.store(-1);
		if (0 > id)
		{
			bufferevent_disable(pEvent, EV_READ | EV_WRITE);
		}
		if (nullptr != m_dispatcher)
		{
			std::vector<CNetEvent> netEvents;
			if (0 <= id)
			{
				netEvents.emplace_back(em_event::disconnected, id);
				netEvents.back().m_error = 0 != (events & BEV_EVENT_EOF) ? 0 : socketError;
			}
			else
			{
				netEvents.emplace_back(em_event::error);
				netEvents.back().m_error = 0 != socketError ? socketError : -1;
			}
			m_dispatcher->Dispatch(std::move(netEvents));
		}
		ShutDown();
	}
} // namespace net
