#ifndef XTRADER_COMPONENTS_CVIEWCONSTITUENTS_H
#define XTRADER_COMPONENTS_CVIEWCONSTITUENTS_H

#include "../system/CTraderServices.h"

#include <QWidget>
#include <memory>
#include <vector>

struct CSectorInfo;
struct CSecurity;

namespace Ui
{
	class CViewConstituentsClass;
}
class CMarketPageController;

class CViewConstituents final : public QWidget
{
public:
	CMarketPageController* Controller() const
	{
		return m_controller.get();
	}
	void RefreshQuoteStatus();
	void Initialize(CTraderServices& services);
	void SetStatus(const QString& sector, const QString& status);
	explicit CViewConstituents(QWidget* pParent = nullptr);
	~CViewConstituents() override;
	void SetSector(const CSectorInfo& sector, const std::vector<CSecurity>& securities);

private:
	std::unique_ptr<Ui::CViewConstituentsClass> m_ui;
	std::unique_ptr<CMarketPageController> m_controller;
	std::vector<CSecurity> m_waiting_for_quotes;

private:
	CTraderServices* m_pServices{ nullptr };
};

#endif
