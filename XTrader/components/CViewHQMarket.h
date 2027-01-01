#ifndef XTRADER_COMPONENTS_CVIEWHQMARKET_H
#define XTRADER_COMPONENTS_CVIEWHQMARKET_H

#include "../system/CTraderServices.h"

#include <QWidget>
#include <QPointer>
#include <array>
#include <memory>
#include "CTableData.h"
#include <map>
#include "../service/hqmarket/CHQService.h"

QT_BEGIN_NAMESPACE
namespace Ui
{
	class CViewHQMarketClass;
}
QT_END_NAMESPACE

class QLabel;
class QHBoxLayout;
enum class SessionState;

class CViewHQMarket final : public QWidget
{
	friend class CReviewRegressionTests;

public:
	void Initialize(CTraderServices& services, QHBoxLayout* statusLayout = nullptr);
	explicit CViewHQMarket(QWidget* pParent = nullptr);
	~CViewHQMarket() override;
	void OpenSecurityTab(const CSecurity& security);

protected:
	void showEvent(QShowEvent* ev) override;

private:
	static void OnSectorListUpdate(QPointer<CViewHQMarket> pInstance, const CSectorListEvent& ev);
	static void OnSectorConstituentsUpdate(QPointer<CViewHQMarket> pInstance, const CSectorConstituentsEvent& ev);
	static void OnSessionStateChanged(QPointer<CViewHQMarket> pInstance, SessionState state, const std::string& strMessage);

private:
	void OnTabChanged(int nIndex);
	void OnSectorOperation(const CTableOperation& operation);

private:
	void PublishSectors();
	void RefreshQuotes();
	void SetupIndexStatus(QHBoxLayout& layout);
	void RequestSectors();
	void RequestMarketOverview();
	void RefreshMarketOverview(const std::string& payload);
	void RefreshSectors(const CSectorListEvent& ev);
	void RefreshConstituents(const CSectorConstituentsEvent& ev);
	void SelectSector(const QString& code);

private:
	CHQService::_TyHandlerToken m_market_overview_token{ 0 };
	CHQService::_TyHandlerToken m_nQuoteTableToken{ 0 };
	CHQService::_TyHandlerToken m_nSectorListToken{ 0 };
	CHQService::_TyHandlerToken m_nSectorConstituentsToken{ 0 };
	std::uint64_t m_nSessionStateToken{ 0 };
	std::shared_ptr<class CQuoteTableUpdateState> m_quoteUpdateState;
	CDataTable m_sector_table_data;
	std::uint64_t m_sector_request_id{ 0 };
	bool m_sector_query_failed{ false };
	std::map<std::string, _TyDataRowId> m_sectorIds;
	_TyDataRowId m_nextSectorId{ 1 };
	std::vector<CSectorInfo> m_sectors;
	QString m_strSelectedSectorCode;
	bool m_bOverviewRequested{ false };
	struct IndexStatus
	{
		QPointer<QLabel> m_quote;
		QPointer<QLabel> m_turnover;
	};
	std::array<IndexStatus, 4> m_index_status;
	bool m_bSecuritiesRequested{ false };
	std::unique_ptr<Ui::CViewHQMarketClass> m_ui;
	int m_nFixedTabCount{ 0 };

private:
	CTraderServices* m_pServices{ nullptr };
};

#endif
