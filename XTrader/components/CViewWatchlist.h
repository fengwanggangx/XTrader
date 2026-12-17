#ifndef XTRADER_COMPONENTS_CVIEWWATCHLIST_H
#define XTRADER_COMPONENTS_CVIEWWATCHLIST_H

#include "../system/CTraderServices.h"
#include "../basic/TMessagePump.h"

#include <QWidget>
#include <memory>

namespace Ui
{
	class CViewWatchlistClass;
}
class CMarketPageController;

class CViewWatchlist final : public QWidget
{
public:
	CMarketPageController* Controller() const
	{
		return m_controller.get();
	}
	void Initialize(CTraderServices& services);
	explicit CViewWatchlist(QWidget* pParent = nullptr);
	~CViewWatchlist() override;

private:
	void showEvent(QShowEvent* pEvent) override;
	bool eventFilter(QObject* object, QEvent* ev) override;
	void UpdateAddIcon(bool hovered);

	std::unique_ptr<Ui::CViewWatchlistClass> m_ui;
	std::unique_ptr<CMarketPageController> m_controller;
	bool m_bLayoutInitialized{ false };
	_TyCallbackId m_watchlistToken{ 0 };

private:
	CTraderServices* m_pServices{ nullptr };
};

#endif
