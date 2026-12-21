#ifndef XTRADER_COMPONENTS_CSTRATEGYEDITDIALOG_H
#define XTRADER_COMPONENTS_CSTRATEGYEDITDIALOG_H

#include "../system/CTraderServices.h"

#include "../request/request.pb.h"

#include <QDialog>
#include <memory>
#include "CTableData.h"
#include <map>
#include <tuple>
#include "../request/request.h"
#include "../basic/TMessagePump.h"

QT_BEGIN_NAMESPACE
namespace Ui
{
	class CStrategyEditDialogClass;
}
QT_END_NAMESPACE

class QComboBox;
class QFormLayout;
class QGridLayout;
class QLabel;
class QLineEdit;

class CStrategyEditDialog final : public QDialog
{
	Q_OBJECT

public:
	explicit CStrategyEditDialog(CTraderServices& services, QWidget* pParent = nullptr);
	~CStrategyEditDialog() override;
	void SetStrategy(const request::StrategyInfo& strategy);
	void SetDraft(const request::StrategyInfo& strategy);
	void SetAccountLocked(bool locked);
	request::StrategyInfo GetStrategy() const;

private slots:
	void OnAddParameter();
	void OnRemoveParameter();
	void OnAddSubscription();
	void OnRemoveSubscription();
	void OnAccept();

private:
	void InitializeUI();
	void RefreshAccounts();
	void BuildFields(const std::string& type,
		const std::map<std::string, std::string>& values = {});
	void ResizeToContent();
	void AlignLabelColumns();
	void AddParameterField(const QString& label, QWidget* pField);
	void UpdateSellValueRequired();
	void ShowInvalidCode(_TyDataRowId id);
	void RemoveSubscription(_TyDataRowId id);
	void ApplyEdit(const CTableOperation& operation, CDataTable& table,
		std::vector<CTableRow>& rows, CUITable& widget);

protected:
	bool eventFilter(QObject* pObject, QEvent* pEvent) override;
	void showEvent(QShowEvent* pEvent) override;

private:
	std::unique_ptr<Ui::CStrategyEditDialogClass> m_ui;
	CDataTable m_parameterData;
	CDataTable m_subscriptionData;
	std::vector<CTableRow> m_parameters;
	std::vector<CTableRow> m_subscriptions;
	_TyDataRowId m_nextDraftId{ 1 };
	_TyDataRowId m_pending_invalid_code{ 0 };
	std::map<std::tuple<std::uint64_t, _TyDataRowId, _TyTableColumnId>, std::uint64_t> m_editRequests;
	_TyCallbackId m_accountToken{ 0 };
	_TyAccountIndex m_originalAccount{};
	std::uint64_t m_strategyId{ 0 };
	QComboBox* m_accounts{ nullptr };
	QGridLayout* m_parameterGrid{ nullptr };
	std::vector<QLabel*> m_parameterLabels;
	QLabel* m_pSellRequired{ nullptr };
	int m_nFieldCount{ 0 };
	int m_nLabelWidth{ 0 };
	std::map<std::string, QWidget*> m_fields;
	std::uint64_t m_configRevision{ 0 };

private:
	CTraderServices* m_pServices{ nullptr };
};

#endif
