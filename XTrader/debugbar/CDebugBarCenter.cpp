#include "CDebugBarCenter.h"
#include "../request/request.pb.h"
#include <QRegularExpression>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <thread>

#ifdef GetMessage
#undef GetMessage
#endif

bool DebugRecord::IsMarketPush() const
{
	return _TyRequest::MARKET_QUOTE_PUSH == m_type || _TyRequest::MARKET_DEPTH_PUSH == m_type;
}

qsizetype DebugRecord::Bytes() const
{
	return sizeof(DebugRecord) + 128 + 2 * (m_detail.capacity() + m_module.capacity() + m_event.capacity() + m_result.capacity());
}

namespace
{
	QString EventName(_TyRequest t, const QString& fallback)
	{
		switch (t)
		{
		case _TyRequest::HEARTBEAT:
			return "心跳";
		case _TyRequest::AUTH_LOGIN:
			return "登录认证";
		case _TyRequest::AUTH_REGISTER:
			return "注册";
		case _TyRequest::MARKET_SUBSCRIBE:
			return "订阅行情";
		case _TyRequest::MARKET_UNSUBSCRIBE:
			return "取消订阅";
		case _TyRequest::MARKET_QUOTE_QUERY:
			return "查询行情";
		case _TyRequest::MARKET_BARS_QUERY:
			return "查询 K 线";
		case _TyRequest::MARKET_SECTORS_QUERY:
			return "查询板块";
		case _TyRequest::MARKET_SECTOR_CONSTITUENTS_QUERY:
			return "查询板块成分股";
		case _TyRequest::MARKET_SECURITIES_QUERY:
			return "查询证券列表";
		case _TyRequest::MARKET_QUOTE_PUSH:
			return "行情推送";
		case _TyRequest::MARKET_DEPTH_PUSH:
			return "深度行情推送";
		case _TyRequest::MARKET_STOCK_SCREEN_QUERY:
			return "选股查询";
		case _TyRequest::TRADE_ORDER_SUBMIT:
			return "提交委托";
		case _TyRequest::TRADE_ORDER_CANCEL:
			return "撤单";
		case _TyRequest::TRADE_POSITION_QUERY:
			return "查询持仓";
		case _TyRequest::TRADE_FUNDS_QUERY:
			return "查询资金";
		case _TyRequest::TRADE_ORDER_QUERY:
			return "查询委托";
		case _TyRequest::TRADE_DEAL_QUERY:
			return "查询成交";
		case _TyRequest::TRADE_ACCOUNT_LOGIN:
			return "交易登录";
		case _TyRequest::TRADE_ACCOUNT_LIST_QUERY:
			return "查询交易账户";
		case _TyRequest::STRATEGY_QUERY:
			return "查询策略";
		case _TyRequest::STRATEGY_RUNTIME_QUERY:
			return "查询策略状态";
		case _TyRequest::WATCHLIST_QUERY:
			return "查询自选股";
		case _TyRequest::AI_CHAT:
			return "AI 对话";
		default:
			return fallback;
		}
	}

	QString SafeText(std::string_view input)
	{
		if (input.size() > 4096)
		{
			return "[长文本已隐藏]";
		}
		QString value = QString::fromUtf8(input.data(), input.size());
		static QRegularExpression sensitive(QStringLiteral("pass|pwd|token|secret|authorization|bearer|cookie|account|user|credential|session|key|密码|口令|账号|帐号|密钥|令牌|[0-9]{7,}"), QRegularExpression::CaseInsensitiveOption);
		return sensitive.match(value).hasMatch() ? QStringLiteral("[敏感内容已隐藏]") : value;
	}

	// 只访问有限数量的字段，不复制整个应答或展开原始报文。
	void Snapshot(const google::protobuf::Message& message, QString& output, int& rows, int depth)
	{
		using _TyField = google::protobuf::FieldDescriptor;
		const google::protobuf::Descriptor* descriptor = message.GetDescriptor();
		const google::protobuf::Reflection* reflection = message.GetReflection();
		for (int i = 0; i < descriptor->field_count(); ++i)
		{
			if (rows >= 20)
			{
				return;
			}
			const _TyField* field = descriptor->field(i);
			if (field->is_map() || (!field->is_repeated() && !reflection->HasField(message, field)))
			{
				continue;
			}
			QString name = QString::fromLatin1(field->name().data(), field->name().size());
			QString label = QString(depth * 2, ' ') + name;
			if (field->is_repeated())
			{
				int count = reflection->FieldSize(message, field);
				if (0 == count)
				{
					continue;
				}
				output += label + "  [" + QString::number(count) + " 项]\n";
				++rows;
				if (depth < 2 && _TyField::CPPTYPE_MESSAGE == field->cpp_type())
				{
					for (int j = 0; j < count && rows < 20; ++j)
					{
						Snapshot(reflection->GetRepeatedMessage(message, field, j), output, rows, depth + 1);
						if (j >= 19)
						{
							break;
						}
					}
				}
				continue;
			}
			++rows;
			output += label + "    ";
			QString value = "***";
			switch (field->cpp_type())
			{
			case _TyField::CPPTYPE_MESSAGE:
				output += "\n";
				if (depth < 2)
				{
					Snapshot(reflection->GetMessage(message, field), output, rows, depth + 1);
				}
				continue;
			case _TyField::CPPTYPE_STRING:
				if ("code" == name || "exchange" == name || "security" == name)
				{
					std::string scratch;
					const std::string& text = reflection->GetStringReference(message, field, &scratch);
					if (text.size() <= 32)
					{
						value = QString::fromStdString(text);
					}
				}
				break;
			case _TyField::CPPTYPE_ENUM:
				value = QString::number(reflection->GetEnumValue(message, field));
				break;
			case _TyField::CPPTYPE_BOOL:
				value = reflection->GetBool(message, field) ? "true" : "false";
				break;
			default:
				if (!name.contains("account") && !name.contains("user") && !name.contains("password") && !name.contains("token") && !name.contains("phone"))
				{
					switch (field->cpp_type())
					{
					case _TyField::CPPTYPE_INT32:
						value = QString::number(reflection->GetInt32(message, field));
						break;
					case _TyField::CPPTYPE_INT64:
						value = QString::number(reflection->GetInt64(message, field));
						break;
					case _TyField::CPPTYPE_UINT32:
						value = QString::number(reflection->GetUInt32(message, field));
						break;
					case _TyField::CPPTYPE_UINT64:
						value = QString::number(reflection->GetUInt64(message, field));
						break;
					case _TyField::CPPTYPE_DOUBLE:
						value = QString::number(reflection->GetDouble(message, field));
						break;
					case _TyField::CPPTYPE_FLOAT:
						value = QString::number(reflection->GetFloat(message, field));
						break;
					default:
						break;
					}
				}
			}
			output += value + "\n";
		}
	}

	QString Detail(const _TyReqData& data)
	{
		QString text;
		int rows = 0;
		for (const auto& entry : data.extra())
		{
			if (rows >= 20)
			{
				break;
			}
			++rows;
			const std::string& key = entry.first;
			if ("security" == key || "channel" == key || "sector_type" == key || "sector_code" == key || "strategy_id" == key || "begin_time_ms" == key || "end_time_ms" == key || "client_time_ms" == key)
			{
				text += QString::fromStdString(key) + "    " + (entry.second.size() <= 64 ? QString::fromStdString(entry.second) : QStringLiteral("[已截断]")) + "\n";
			}
			else
			{
				text += "extra    ***\n";
			}
		}
		if (request::RequestData::PAYLOAD_NOT_SET != data.payload_case())
		{
			const google::protobuf::Message& payload = data.GetReflection()->GetMessage(data, data.GetDescriptor()->FindFieldByNumber(data.payload_case()));
			text += "payload    " + QString::fromLatin1(payload.GetDescriptor()->name().data(), payload.GetDescriptor()->name().size()) + "\n";
			Snapshot(payload, text, rows, 0);
		}
		if (rows >= 20)
		{
			text += "… 明细上限 20 项\n";
		}
		return text;
	}

	struct Pending
	{
		uint64_t m_connection;
		_TyRequest m_type;
		uint64_t m_pair;
		std::chrono::steady_clock::time_point m_tick;
	};

	class CDebugBarWorker
	{
	public:
		std::atomic<int> m_capture{ 0 };
		std::atomic<uint64_t> m_dropped{ 0 };
		std::chrono::system_clock::time_point m_start = std::chrono::system_clock::now();

		void Start()
		{
			m_thread = std::thread(&CDebugBarWorker::Run, this);
		}

		~CDebugBarWorker()
		{
			Stop();
		}

		void Stop()
		{
			{
				std::lock_guard lock(m_queue_mutex);
				m_stopped = true;
			}
			m_ready.notify_one();
			if (m_thread.joinable())
			{
				m_thread.join();
			}
		}

		bool Accept(const DebugRecord& record) const
		{
			int flags = m_capture.load();
			if (record.IsMarketPush())
			{
				return 0 != (flags & 1);
			}
			return _TyRequest::HEARTBEAT != record.m_type || 0 != (flags & 2);
		}

		void Push(DebugRecord&& record)
		{
			bool low = record.IsMarketPush() || _TyRequest::HEARTBEAT == record.m_type || record.m_level < 2;
			int limit = record.m_level >= 4 ? 10000 : (low ? 8000 : 9600);
			{
				std::lock_guard lock(m_queue_mutex);
				if (m_stopped || !Accept(record))
				{
					return;
				}
				qsizetype bytes = record.Bytes() + 512;
				if (m_in.size() + m_out.size() >= static_cast<size_t>(limit) || m_bytes + bytes > limit * 3000)
				{
					++m_dropped;
					return;
				}
				m_in.emplace_back(std::move(record));
				m_bytes += bytes;
			}
			m_ready.notify_one();
		}

		std::vector<DebugRecord> Take()
		{
			std::vector<DebugRecord> batch;
			std::lock_guard lock(m_queue_mutex);
			size_t size = (std::min)(m_out.size(), size_t{ 200 });
			batch.reserve(size);
			while (batch.size() < size)
			{
				m_bytes -= m_out.front().Bytes();
				batch.emplace_back(std::move(m_out.front()));
				m_out.pop_front();
			}
			return batch;
		}

	private:
		void Process(DebugRecord& record)
		{
			if (DebugKind::Log == record.m_kind)
			{
				return;
			}
			record.m_event = EventName(record.m_type, record.m_module);
			record.m_detail = QString("%1\nid    %2\ntype    %3\n").arg(record.m_module).arg(record.m_id).arg(static_cast<int>(record.m_type)) + record.m_detail;
			record.m_detail.squeeze();
			if (0 == record.m_id)
			{
				if (record.m_result.isEmpty())
				{
					record.m_result = "推送";
				}
				return;
			}
			if (DebugKind::Send == record.m_kind)
			{
				record.m_pair = ++m_sequence;
				if (m_pending.size() >= 10000)
				{
					m_pending.erase(m_pending.begin());
				}
				m_pending.insert_or_assign(record.m_id, Pending{ record.m_connection, record.m_type, record.m_pair, record.m_tick });
				return;
			}
			const auto mIter = m_pending.find(record.m_id);
			if (m_pending.end() != mIter && record.m_connection == mIter->second.m_connection && record.m_type == mIter->second.m_type)
			{
				record.m_pair = mIter->second.m_pair;
				qint64 elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(record.m_tick - mIter->second.m_tick).count();
				QString duration = QString::number(elapsed) + " ms";
				record.m_detail += "耗时    " + duration + "\n";
				if (record.m_result.isEmpty())
				{
					record.m_result = duration;
				}
				m_pending.erase(mIter);
			}
			else if (record.m_result.isEmpty())
			{
				record.m_result = "—";
			}
		}

		void Run()
		{
			for (;;)
			{
				std::unique_lock lock(m_queue_mutex);
				m_ready.wait(lock, [this]()
				{
					return m_stopped || !m_in.empty();
				});
				if (m_stopped)
				{
					return;
				}
				DebugRecord record = std::move(m_in.front());
				m_in.pop_front();
				qsizetype reserved = record.Bytes() + 512;
				lock.unlock();
				Process(record);
				lock.lock();
				m_bytes += record.Bytes() - reserved;
				m_out.emplace_back(std::move(record));
			}
		}

		std::mutex m_queue_mutex;
		std::condition_variable m_ready;
		std::thread m_thread;
		bool m_stopped{ false };
		qsizetype m_bytes{ 0 };
		uint64_t m_sequence{ 0 };
		std::deque<DebugRecord> m_in, m_out;
		std::unordered_map<_TyRequestId, Pending> m_pending;
	};

	std::atomic<std::shared_ptr<CDebugBarWorker>> active;
	std::atomic<bool> enabled{ false };
} // namespace

namespace DebugBar
{
	bool IsEnabled()
	{
		return enabled.load();
	}
	void Stop()
	{
		enabled.store(false);
		std::shared_ptr<CDebugBarWorker> worker = active.exchange(nullptr);
		if (nullptr != worker)
		{
			worker->Stop();
		}
	}

	void Start()
	{
		Stop();
		std::shared_ptr<CDebugBarWorker> worker = std::make_shared<CDebugBarWorker>();
		worker->Start();
		active.store(std::move(worker));
		enabled.store(true);
	}

	uint64_t Dropped()
	{
		std::shared_ptr<CDebugBarWorker> worker = active.load();
		return nullptr != worker ? worker->m_dropped.load() : 0;
	}

	void SetCapture(bool market, bool heartbeat)
	{
		std::shared_ptr<CDebugBarWorker> worker = active.load();
		if (nullptr != worker)
		{
			worker->m_capture.store((market ? 1 : 0) | (heartbeat ? 2 : 0));
		}
	}

	std::vector<DebugRecord> TakeBatch()
	{
		std::shared_ptr<CDebugBarWorker> worker = active.load();
		if (nullptr != worker)
		{
			return worker->Take();
		}
		return {};
	}

	void Record(const CRequest& req, DebugKind kind, uint64_t connection, const char* failure) noexcept
	try
	{
		if (!IsEnabled())
		{
			return;
		}
		std::shared_ptr<CDebugBarWorker> worker = active.load();
		if (nullptr == worker)
		{
			return;
		}
		DebugRecord record;
		record.m_type = req.GetType();
		if (!worker->Accept(record))
		{
			return;
		}
		record.m_tick = std::chrono::steady_clock::now();
		record.m_time = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
		record.m_kind = kind;
		record.m_connection = connection;
		record.m_id = req.GetId();
		record.m_module = QString::fromStdString(req.GetTypeName());
		const _TyReqData& data = req.GetData();
		if (DebugKind::Receive == kind)
		{
			record.m_detail = QString("error_code    %1\nerror_message    %2\n").arg(data.error_code()).arg(SafeText(data.error_message()));
			if (nullptr != failure || 0 != data.error_code())
			{
				record.m_level = 4;
				record.m_result = nullptr != failure ? QString::fromUtf8(failure) : QString("错误 %1").arg(data.error_code());
				record.m_detail += record.m_result + "\n";
			}
		}
		record.m_detail += Detail(data);
		worker->Push(std::move(record));
	}
	catch (...)
	{
	}

	void Log(int level, std::string_view module, std::string_view message, std::chrono::system_clock::time_point time) noexcept
	try
	{
		if (!IsEnabled())
		{
			return;
		}
		std::shared_ptr<CDebugBarWorker> worker = active.load();
		if (nullptr == worker || time < worker->m_start)
		{
			return;
		}
		DebugRecord record;
		record.m_level = level;
		record.m_time = std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count();
		record.m_module = QString::fromUtf8(module.data(), (std::min)(module.size(), size_t{ 64 }));
		record.m_detail = SafeText(message);
		record.m_event = record.m_detail.left(160).simplified();
		static QStringList levels{ "TRACE", "DEBUG", "INFO", "WARN", "ERROR", "CRITICAL" };
		record.m_result = levels.value(level);
		worker->Push(std::move(record));
	}
	catch (...)
	{
	}
} // namespace DebugBar
