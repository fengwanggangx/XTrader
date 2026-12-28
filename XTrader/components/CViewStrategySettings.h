#ifndef XTRADER_COMPONENTS_CVIEWSTRATEGYSETTINGS_H
#define XTRADER_COMPONENTS_CVIEWSTRATEGYSETTINGS_H

#include "../system/CTraderServices.h"
#include "../request/request.h"

#include "../service/strategy/CStrategyService.h"
#include <QString>
#include "CTableData.h"
#include "CStrategyDetailPanel.h"
#include <QWidget>
#include <cstdint>
#include <memory>
#include <unordered_map>

namespace Ui
{
	class CViewStrategySettingsClass;
}

namespace request::ai
{
	class StrategyDraft;
}

class CViewTradeAccounts;
class CStrategyFilterProxyModel;
class QLabel;
class QLineEdit;
class QComboBox;

class CViewStrategySettings final : public QWidget
{
	Q_OBJECT
public:
	void Initialize(CTraderServices& services);
	void OpenDraft(const request::ai::StrategyDraft& draft);
	explicit CViewStrategySettings(QWidget* pParent = nullptr);
	~CViewStrategySettings() override;

private:
	std::unique_ptr<Ui::CViewStrategySettingsClass> m_ui;
	void RefreshFilter();
	int SelectedStrategyRow() const;
	void RefreshDetails();
	void RefreshSnapshot();
	void RefreshRows();
	void HandleOperation(const CStrategyService::COperationResult& result);
	void EditStrategy(bool bNew, const request::StrategyInfo* draft = nullptr);
	void DeleteStrategy();
	void ControlStrategy(_TyRequest type);
	void RefreshConnection();
	CDataTable m_instanceTable;
	strategy::CStrategyDetailPanel m_panel;
	QHash<quint64, QList<QStringList>> m_symbols;
	QHash<QString, QString> m_security_names;
	CStrategyService::_TyStrategyList m_strategies;
	CStrategyService::_TyRuntimeMap m_runtimes;
	std::unordered_map<std::uint64_t, QString> m_pendingOperations;
	_TyCallbackId m_nAccountToken{ 0 };
	_TyCallbackId m_nQueryToken{ 0 };
	_TyCallbackId m_nRuntimeToken{ 0 };
	_TyCallbackId m_nOperationToken{ 0 };
	bool m_bConfigStale{ true };
	bool m_bRuntimeStale{ true };
	bool m_bWasConnected{ false };
	int m_refreshTicks{ 0 };
	std::uint64_t m_selectedStrategyId{ 0 };
	std::uint64_t m_snapshotGeneration{ 0 };
	CViewTradeAccounts* m_accounts_page{ nullptr };
	CUITable* m_pInstances{ nullptr };
	CStrategyFilterProxyModel* m_instanceFilter{ nullptr };

	QLineEdit* m_pSearch{ nullptr };
	QComboBox* m_pStatus{ nullptr };

private:
	CTraderServices* m_pServices{ nullptr };
};
#endif
