#pragma once
#include "../system/CTraderServices.h"
#include "../service/account/CAccountService.h"
#include <QWidget>
#include <array>
#include <functional>
#include <set>
#include <map>
#include "CTableData.h"

class QTableWidget;
class QLabel;
class QPushButton;

class CViewTradeAccounts final : public QWidget
{
	friend class CTradeAccountUiTests;

public:
	using _TyStrategyRows = std::map<_TyAccountIndex, std::vector<CTableRow>>;

	explicit CViewTradeAccounts(CTraderServices& services, QWidget* parent = nullptr);
	~CViewTradeAccounts() override;
	void SetStrategies(_TyStrategyRows&& rows, const QHash<quint64, QList<QStringList>>& symbols);
	void SetStrategyNavigation(std::function<void(std::uint64_t)>&& handler);

protected:
	void showEvent(QShowEvent* event) override;

private:
	void Refresh();
	void RefreshRows();
	void RefreshSelection();
	void ClearDetails();
	void ClearFunds();
	void ShowFunds(const request::TradeAccountInfo& funds, std::uint64_t version);
	void RefreshButtons();
	void RefreshChecks();
	void RemoveCheckedAccounts();
	void EditAccount(bool bNew);
	void Operate(_TyRequest type, const _TyAccountIndex& account);
	void HandleTableOperation(const CTableOperation& operation);
	void HandleResult(const CAccountService::CResult& result);
	void RefreshStrategies();
	void RefreshSecurities();
	const request::TradeAccountRecord* SelectedAccount() const;
	QPushButton* m_add{ nullptr };
	QPushButton* m_remove{ nullptr };
	QLabel* m_heading{ nullptr };
	QLabel* m_notice{ nullptr };
	QLabel* m_checkedCount{ nullptr };
	CUITable* m_strategies{ nullptr };
	CUITable* m_accountTableView{ nullptr };
	CDataTable m_accountTable;
	CDataTable m_strategyTable;
	_TyStrategyRows m_strategy_rows;
	QTableWidget* m_securities{ nullptr };
	QHash<quint64, QList<QStringList>> m_symbols;
	std::map<_TyAccountIndex, _TyDataRowId> m_rowIds;
	_TyDataRowId m_nextRowId{ 1 };
	std::set<_TyAccountIndex> m_checkedAccounts;
	std::set<std::uint64_t> m_removeIds;
	std::array<QLabel*, 4> m_funds{};
	std::vector<request::TradeAccountRecord> m_accounts;
	_TyAccountIndex m_selectedIndex{};
	std::uint64_t m_operationId{ 0 };
	std::uint64_t m_snapshotId{ 0 };
	std::uint64_t m_fundsVersion{ 0 };
	_TyCallbackId m_accountToken{ 0 };
	std::function<void(std::uint64_t)> m_navigate;

private:
	CTraderServices* m_pServices{ nullptr };
};
