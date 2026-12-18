#pragma once
#include "../../debugbar/CDebugBarCenter.h"
#include <QAbstractTableModel>
#include <deque>
#include <array>

class CDebugBarModel final : public QAbstractTableModel
{
public:
	void Clear();
	QString Counts() const;
	void Append(std::vector<DebugRecord>&& batch);
	void Filter(const std::array<bool, 6>& filters);
	const DebugRecord* At(int row) const;
	const DebugRecord* Related(int row, DebugKind kind) const;
	int rowCount(const QModelIndex& parent = {}) const override;
	int columnCount(const QModelIndex& parent = {}) const override;
	QVariant data(const QModelIndex& index, int role) const override;
	QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
	bool Visible(const DebugRecord& record) const;

	qsizetype m_bytes{ 0 };
	std::array<int, 3> m_counts{};
	std::array<bool, 6> m_filters{};
	std::deque<DebugRecord> m_history;
	std::deque<const DebugRecord*> m_rows;
};
