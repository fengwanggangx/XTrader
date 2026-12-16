#include "CTradeTickWidget.h"
#include "ui_CTradeTickWidget.h"
#include <QHeaderView>
#include <QDateTime>
#include <QLabel>
#include <unordered_set>

CTradeTickWidget::CTradeTickWidget(QWidget* parent) : QWidget(parent)
{
	Ui::CTradeTickWidget ui;
	ui.setupUi(this);
	m_table = new CUITable(this);
	ui.body->addWidget(m_table);
	m_state = new QLabel(m_table->viewport());
	m_state->setAlignment(Qt::AlignCenter);
	QVBoxLayout* overlay = new QVBoxLayout(m_table->viewport());
	overlay->addWidget(m_state);
	m_table->setSortingEnabled(false);
	m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	DefineTable(m_data, { { 1, "时间", DataType::String }, { 2, "成交价", DataType::String }, { 3, "成交量", DataType::String }, { 4, "方向", DataType::String } });
	Clear();
	CTablePresentation info;
	info.m_columns = { { 1, "时间" }, { 2, "成交价" }, { 3, "成交量" }, { 4, "方向" } };
	m_table->DataModel()->SetPresentation(std::move(info));
	setMinimumHeight(130);
}

void CTradeTickWidget::Clear()
{
	m_trades.clear();
	Publish();
	SetState("逐笔成交暂未接入");
}

void CTradeTickWidget::SetState(const QString& text)
{
	m_state->setText(text);
	m_state->setVisible(!text.isEmpty());
}

void CTradeTickWidget::Append(const std::vector<CMarketTrade>& trades)
{
	std::unordered_set<std::string> seen;
	for (const auto& v : m_trades)
	{
		seen.emplace(v.m_id);
	}
	for (const auto& v : trades)
	{
		if (!v.m_id.empty() && seen.emplace(v.m_id).second)
		{
			m_trades.emplace_back(v);
		}
	}
	std::stable_sort(m_trades.begin(), m_trades.end(), [](const CMarketTrade& left, const CMarketTrade& right)
	{
		return left.m_time > right.m_time;
	});
	if (m_trades.size() > 1000)
	{
		m_trades.resize(1000);
	}
	SetState(m_trades.empty() ? "暂无成交" : "");
	Publish();
}

void CTradeTickWidget::Publish()
{
	std::vector<CTableRow> rows;
	rows.reserve(m_trades.size());
	for (const auto& v : m_trades)
	{
		rows.push_back({ static_cast<_TyDataRowId>(rows.size() + 1), { QDateTime::fromMSecsSinceEpoch(v.m_time).toString("HH:mm:ss").toStdString(), QString::number(v.m_price, 'f', Exchange::hkex == v.m_security.m_hq ? 3 : 2).toStdString(), std::to_string(v.m_volume), std::string(v.m_direction > 0 ? "买入" : v.m_direction < 0 ? "卖出"
																																																																																	   : "--") } });
	}
	PublishTable(m_data, *m_table, rows);
}
