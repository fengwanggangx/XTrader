#ifndef XTRADER_COMPONENTS_CQUOTETABLEUPDATESTATE_H
#define XTRADER_COMPONENTS_CQUOTETABLEUPDATESTATE_H

#include "../basic/CDatable.h"

#include <mutex>
#include <utility>

class CQuoteTableUpdateState final
{
public:
	void Publish(const CDataTableView& view, const CDataChangeSet& changes)
	{
		std::lock_guard<std::mutex> lock(m_mtx_state);
		if (!m_bPending)
		{
			m_view = view;
			m_changes = changes;
			m_bPending = true;
			return;
		}
		bool bCanMerge = (m_view.GetSourceId() == view.GetSourceId()) && !m_changes.m_bStructureChanged && !changes.m_bStructureChanged;
		m_view = view;
		if (!bCanMerge)
		{
			m_changes = CDataChangeSet{};
			m_changes.m_version = changes.m_version;
			m_changes.m_bStructureChanged = true;
			return;
		}
		m_changes.m_version = changes.m_version;
		m_changes.m_insertedRows.insert(m_changes.m_insertedRows.end(), changes.m_insertedRows.begin(), changes.m_insertedRows.end());
		m_changes.m_deletedRows.insert(m_changes.m_deletedRows.end(), changes.m_deletedRows.begin(), changes.m_deletedRows.end());
		m_changes.m_changedCells.insert(m_changes.m_changedCells.end(), changes.m_changedCells.begin(), changes.m_changedCells.end());
	}

	bool Take(CDataTableView& view, CDataChangeSet& changes)
	{
		std::lock_guard<std::mutex> lock(m_mtx_state);
		if (!m_bPending)
		{
			return false;
		}
		view = std::move(m_view);
		changes = std::move(m_changes);
		m_bPending = false;
		return true;
	}

private:
	std::mutex m_mtx_state;
	CDataTableView m_view;
	CDataChangeSet m_changes;
	bool m_bPending{ false };
};

#endif
