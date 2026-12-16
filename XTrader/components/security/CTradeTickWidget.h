#pragma once
#include "../CTableData.h"
#include "../../service/hqmarket/defines_hqmarket.h"

class CTradeTickWidget final : public QWidget
{
public:
	explicit CTradeTickWidget(QWidget* parent);
	void Clear();
	void SetState(const QString& text);
	void Append(const std::vector<CMarketTrade>& trades);

private:
	void Publish();
	CDataTable m_data;
	CUITable* m_table;
	class QLabel* m_state;
	std::vector<CMarketTrade> m_trades;
};
