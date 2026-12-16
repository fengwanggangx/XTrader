#pragma once
#include "../../service/hqmarket/defines_hqmarket.h"
#include <QWidget>
#include <optional>

class QLabel;
class QPushButton;
class CMarketDepthWidget;

class CSecurityQuotePanel final : public QWidget
{
public:
	explicit CSecurityQuotePanel(QWidget* parent);
	QPushButton* WatchButton() const;
	void SetSecurity(const CSecurity& security);
	void SetWatchlist(std::optional<bool> included);
	void Update(const CQuote& quote, const CMarketDepth& depth, bool online);

private:
	void UpdateWatchIcon();
	void changeEvent(QEvent* ev) override;

	bool m_included{ false };
	QLabel* m_title;
	QLabel* m_price;
	QLabel* m_change;
	QLabel* m_time;
	QPushButton* m_watch{ nullptr };
	CMarketDepthWidget* m_depth;
	QLabel* m_fields[12];
	int m_precision{ 2 };
};
