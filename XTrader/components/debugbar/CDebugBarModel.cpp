#include "CDebugBarModel.h"
#include <QColor>
#include <QDateTime>

int CDebugBarModel::rowCount(const QModelIndex& parent) const
{
	return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

int CDebugBarModel::columnCount(const QModelIndex& parent) const
{
	return parent.isValid() ? 0 : 6;
}

QVariant CDebugBarModel::headerData(int section, Qt::Orientation orientation, int role) const
{
	if (Qt::Horizontal == orientation && Qt::DisplayRole == role)
	{
		static QStringList headers{ "时间", "类型", "ID", "事件", "请求类型 / 模块", "结果" };
		return headers.value(section);
	}
	return {};
}

const DebugRecord* CDebugBarModel::At(int row) const
{
	return row >= 0 && row < rowCount() ? m_rows[row] : nullptr;
}

const DebugRecord* CDebugBarModel::Related(int row, DebugKind kind) const
{
	const DebugRecord* selected = At(row);
	if (nullptr == selected || selected->m_kind == kind)
	{
		return selected;
	}
	if (0 != selected->m_pair && DebugKind::Log != kind)
	{
		for (const auto& item : m_history)
		{
			if (item.m_pair == selected->m_pair && kind == item.m_kind)
			{
				return &item;
			}
		}
	}
	return nullptr;
}

QVariant CDebugBarModel::data(const QModelIndex& index, int role) const
{
	const DebugRecord* item = At(index.row());
	if (nullptr == item)
	{
		return {};
	}
	int col = index.column();
	if (Qt::ForegroundRole == role)
	{
		if (1 != col && 5 != col)
		{
			return QColor(3 == col ? "#e3eefc" : "#90a9c3");
		}
		if (item->m_level >= 4)
		{
			return QColor("#ff737d");
		}
		if (3 == item->m_level)
		{
			return QColor("#ff994d");
		}
		if (DebugKind::Send == item->m_kind)
		{
			return QColor("#63b0ff");
		}
		if (DebugKind::Receive == item->m_kind)
		{
			return QColor("#45ddbe");
		}
		return QColor(item->m_level < 2 ? "#90a9c3" : "#f0bc68");
	}
	if (Qt::DisplayRole != role && Qt::ToolTipRole != role)
	{
		return {};
	}
	switch (col)
	{
	case 0:
		return QDateTime::fromMSecsSinceEpoch(item->m_time).toString("HH:mm:ss.zzz");
	case 1:
		return DebugKind::Send == item->m_kind ? "↑ 发送" : (DebugKind::Receive == item->m_kind ? "↓ 接收" : "• 日志");
	case 2:
		return DebugKind::Log == item->m_kind ? QString("—") : "#" + QString::number(item->m_id);
	case 3:
		return item->m_event;
	case 4:
		return item->m_module;
	case 5:
		return item->m_result;
	default:
		return {};
	}
}

bool CDebugBarModel::Visible(const DebugRecord& record) const
{
	return m_filters[static_cast<int>(record.m_kind)] && (record.m_level >= 2 || m_filters[3]) && (!record.IsMarketPush() || m_filters[4]) && (_TyRequest::HEARTBEAT != record.m_type || m_filters[5]);
}

void CDebugBarModel::Filter(const std::array<bool, 6>& filters)
{
	beginResetModel();
	m_filters = filters;
	m_rows.clear();
	for (const auto& item : m_history)
	{
		if (Visible(item))
		{
			m_rows.push_back(&item);
		}
	}
	endResetModel();
}

void CDebugBarModel::Clear()
{
	beginResetModel();
	m_bytes = 0;
	m_counts = {};
	m_rows.clear();
	m_history.clear();
	endResetModel();
}

QString CDebugBarModel::Counts() const
{
	return QString("发送  %1　　 接收  %2　　 日志  %3").arg(m_counts[0]).arg(m_counts[1]).arg(m_counts[2]);
}

void CDebugBarModel::Append(std::vector<DebugRecord>&& batch)
{
	for (const auto& item : batch)
	{
		m_bytes += item.Bytes();
	}
	size_t remove = 0;
	int visible = 0;
	while (remove < m_history.size() && (m_history.size() + batch.size() - remove > 10000 || m_bytes > 30000000))
	{
		const DebugRecord& item = m_history[remove++];
		m_bytes -= item.Bytes();
		if (Visible(item))
		{
			++visible;
		}
	}
	if (visible > 0)
	{
		beginRemoveRows({}, 0, visible - 1);
		m_rows.erase(m_rows.begin(), m_rows.begin() + visible);
		endRemoveRows();
	}
	while (remove > 0)
	{
		m_history.pop_front();
		--remove;
	}
	int count = 0;
	for (auto& item : batch)
	{
		++m_counts[static_cast<int>(item.m_kind)];
		if (Visible(item))
		{
			++count;
		}
		m_history.emplace_back(std::move(item));
	}
	if (count > 0)
	{
		beginInsertRows({}, rowCount(), rowCount() + count - 1);
		for (size_t i = m_history.size() - batch.size(); i < m_history.size(); ++i)
		{
			if (Visible(m_history[i]))
			{
				m_rows.push_back(&m_history[i]);
			}
		}
		endInsertRows();
	}
}
