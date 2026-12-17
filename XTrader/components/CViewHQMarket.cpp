#include "security/CViewSecurity.h"
#include "CViewHQMarket.h"
#include "CUIStyle.h"
#include <QHBoxLayout>
#include "CQuoteTableUpdateState.h"
#include "CMarketPageController.h"
#include "../system/CSession.h"
#include "ui_CViewHQMarket.h"

#include <QDateTime>
#include <QHeaderView>
#include <QScrollBar>
#include <QJsonDocument>
#include <QJsonObject>
#include <QShowEvent>
#include <QTimeZone>
#include <QMetaObject>
#include <QPushButton>
#include <QTabBar>
#include "CTableData.h"
#include <QTimer>
#include <algorithm>
#include <functional>

namespace
{
	const std::array<CSecurity, 4> OverviewIndices{
		CSecurity("000001", Exchange::sse),
		CSecurity("399001", Exchange::szse),
		CSecurity("399006", Exchange::szse),
		CSecurity("000688", Exchange::sse)
	};
}

CViewHQMarket::CViewHQMarket(QWidget* pParent) : QWidget(pParent), m_ui(std::make_unique<Ui::CViewHQMarketClass>())
{
}

void CViewHQMarket::Initialize(CTraderServices& services, QHBoxLayout* statusLayout)
{
	if (nullptr != m_pServices)
	{
		return;
	}
	m_pServices = &services;
	m_ui->setupUi(this);
	UIStyle::SetupSearchField(*m_ui->sectorSearch);
	DefineTable(m_sector_table_data, { { 1, "板块名称", DataType::String }, { 2, "涨跌幅", DataType::String } });
	PublishTable(m_sector_table_data, *m_ui->sectorTable, {});
	CTablePresentation presentation;
	presentation.m_columns = { { 1, "板块名称" }, { 2, "涨跌幅 ↓", Qt::AlignRight | Qt::AlignVCenter } };
	m_ui->sectorTable->DataModel()->SetPresentation(std::move(presentation));
	m_ui->watchlistPage->Initialize(services);
	m_ui->indexPage->Initialize(services, MarketTableMode::Index);
	m_ui->asharePage->Initialize(services, MarketTableMode::AShare);
	m_ui->hongKongPage->Initialize(services, MarketTableMode::HongKong);
	m_ui->constituentsPage->Initialize(services);
	for (CMarketPageController* controller : { m_ui->watchlistPage->Controller(), m_ui->indexPage->Controller(), m_ui->asharePage->Controller(), m_ui->hongKongPage->Controller(), m_ui->constituentsPage->Controller() })
	{
		connect(controller, &CMarketPageController::SecurityDetailRequested, this, &CViewHQMarket::OpenSecurityTab);
	}
	m_ui->marketTabs->tabBar()->setDrawBase(false);
	m_ui->marketTabs->tabBar()->setExpanding(false);
	m_ui->marketTabs->tabBar()->setUsesScrollButtons(true);
	m_nFixedTabCount = m_ui->marketTabs->count();
	connect(m_ui->marketTabs, &QTabWidget::tabCloseRequested, this, [this](int nIndex)
	{
		if (m_nFixedTabCount > nIndex)
		{
			return;
		}
		bool bCurrent = m_ui->marketTabs->currentIndex() == nIndex;
		QWidget* pPage = m_ui->marketTabs->widget(nIndex);
		m_ui->marketTabs->removeTab(nIndex);
		pPage->deleteLater();
		if (bCurrent)
		{
			m_ui->marketTabs->setCurrentIndex(m_ui->marketTabs->count() > m_nFixedTabCount ? (std::min)(nIndex, m_ui->marketTabs->count() - 1) : 3);
		}
	});
	m_ui->sectorTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	m_ui->sectorTable->horizontalHeader()->setFixedHeight(24);
	m_ui->sectorTable->sortByColumn(-1, Qt::AscendingOrder);
	connect(m_ui->sectorSearch, &QLineEdit::textChanged, this, [this]()
	{
		PublishSectors();
	});

	CHQService& service = m_pServices->m_hq;
	service.Initialize();

	if (nullptr != statusLayout)
	{
		SetupIndexStatus(*statusLayout);
	}
	QPointer<CViewHQMarket> pInstance(this);
	m_quoteUpdateState = std::make_shared<CQuoteTableUpdateState>();
	std::shared_ptr<CQuoteTableUpdateState> quoteUpdateState = m_quoteUpdateState;
	m_nQuoteTableToken = service.AddQuoteTableHandler([quoteUpdateState](const CDataTableView& view, const CDataChangeSet& changes)
	{
		quoteUpdateState->Publish(view, changes);
	});
	QTimer* pQuoteTimer = new QTimer(this);
	pQuoteTimer->setInterval(250);
	connect(pQuoteTimer, &QTimer::timeout, this, [this]()
	{
		CDataTableView view;
		CDataChangeSet changes;
		if (m_quoteUpdateState->Take(view, changes))
		{
			RefreshQuotes();
			m_ui->constituentsPage->RefreshQuoteStatus();
		}
	});
	pQuoteTimer->start();
	for (const auto& security : OverviewIndices)
	{
		service.SubscribeQuote(security);
	}
	RefreshQuotes();
	m_market_overview_token = service.AddMarketOverviewHandler([pInstance](const std::string& payload)
	{
		if (!pInstance.isNull())
		{
			QMetaObject::invokeMethod(pInstance.data(), [pInstance, payload]()
			{
				if (!pInstance.isNull())
				{
					pInstance->RefreshMarketOverview(payload);
				}
			}, Qt::QueuedConnection);
		}
	});
	QTimer* overviewTimer = new QTimer(this);
	overviewTimer->setInterval(10000);
	connect(overviewTimer, &QTimer::timeout, this, &CViewHQMarket::RequestMarketOverview);
	overviewTimer->start();
	QTimer* sectorTimer = new QTimer(this);
	sectorTimer->setInterval(60000);
	connect(sectorTimer, &QTimer::timeout, this, [this]()
	{
		if (isVisible() && 0 == m_ui->marketTabs->currentIndex())
		{
			m_bOverviewRequested = false;
			RequestSectors();
		}
	});
	sectorTimer->start();
	m_nSectorListToken = service.AddSectorListHandler(std::bind_front(&CViewHQMarket::OnSectorListUpdate, pInstance));
	m_nSectorConstituentsToken = service.AddSectorConstituentsHandler(std::bind_front(&CViewHQMarket::OnSectorConstituentsUpdate, pInstance));
	m_pServices->m_login.RegisterStateHandler(std::bind_front(&CViewHQMarket::OnSessionStateChanged, pInstance));

	connect(m_ui->marketTabs, &QTabWidget::currentChanged, this, &CViewHQMarket::OnTabChanged);
	connect(m_ui->sectorTable, &CUITable::OperationRequested, this, &CViewHQMarket::OnSectorOperation);
	OnTabChanged(m_ui->marketTabs->currentIndex());
}

void CViewHQMarket::OnSectorListUpdate(QPointer<CViewHQMarket> pInstance, const CSectorListEvent& ev)
{
	if (pInstance.isNull())
	{
		return;
	}
	QMetaObject::invokeMethod(pInstance.data(), [pInstance, ev]()
	{
		if (!pInstance.isNull())
		{
			pInstance->RefreshSectors(ev);
		}
	}, Qt::QueuedConnection);
}

void CViewHQMarket::OnSectorConstituentsUpdate(QPointer<CViewHQMarket> pInstance, const CSectorConstituentsEvent& ev)
{
	if (pInstance.isNull())
	{
		return;
	}
	QMetaObject::invokeMethod(pInstance.data(), [pInstance, ev]()
	{
		if (!pInstance.isNull())
		{
			pInstance->RefreshConstituents(ev);
		}
	}, Qt::QueuedConnection);
}

void CViewHQMarket::OnSessionStateChanged(QPointer<CViewHQMarket> pInstance, SessionState state, const std::string&)
{
	if ((SessionState::Ready != state) || pInstance.isNull())
	{
		return;
	}
	QMetaObject::invokeMethod(pInstance.data(), [pInstance]()
	{
		if (pInstance.isNull())
		{
			return;
		}
		int nIndex = pInstance->m_ui->marketTabs->currentIndex();
		if (0 == nIndex)
		{
			pInstance->m_bOverviewRequested = false;
			pInstance->OnTabChanged(0);
			if (pInstance->m_sector_query_failed)
			{
				pInstance->SelectSector(pInstance->m_strSelectedSectorCode);
			}
		}
		else if ((1 == nIndex) || (2 == nIndex) || (3 == nIndex) || (4 == nIndex))
		{
			pInstance->m_bSecuritiesRequested = false;
			pInstance->OnTabChanged(nIndex);
		}
	}, Qt::QueuedConnection);
}

CViewHQMarket::~CViewHQMarket()
{
	if (nullptr == m_pServices)
	{
		return;
	}
	m_pServices->m_hq.RemoveMarketOverviewHandler(m_market_overview_token);
	m_pServices->m_hq.RemoveQuoteTableHandler(m_nQuoteTableToken);
	m_pServices->m_hq.RemoveSectorListHandler(m_nSectorListToken);
	m_pServices->m_hq.RemoveSectorConstituentsHandler(m_nSectorConstituentsToken);
}

void CViewHQMarket::OnTabChanged(int idx)
{
	if (0 == idx) // 概览
	{
		RequestMarketOverview();
		if (!m_bSecuritiesRequested)
		{
			m_bSecuritiesRequested = m_pServices->m_hq.QuerySecurities();
		}
		m_bOverviewRequested = false;
		RequestSectors();
	}
	else if ((1 == idx) || (2 == idx) || (3 == idx) || (4 == idx)) // 自选、指数、A股、港股
	{
		if (!m_bSecuritiesRequested)
		{
			m_bSecuritiesRequested = true;
			m_pServices->m_hq.QuerySecurities();
		}
	}
	else
	{
		m_bOverviewRequested = false;
	}
}

void CViewHQMarket::OnSectorOperation(const CTableOperation& operation)
{
	if (TableOperationKind::Click != operation.m_kind && TableOperationKind::Activate != operation.m_kind)
	{
		return;
	}
	if (m_sector_table_data.GetView().GetSourceId() != operation.m_generation)
	{
		return;
	}
	for (const auto& sector : m_sectors)
	{
		const auto mIter = m_sectorIds.find(sector.m_strCode);
		if (m_sectorIds.end() != mIter && mIter->second == operation.m_rowId)
		{
			SelectSector(QString::fromStdString(sector.m_strCode));
			return;
		}
	}
}

void CViewHQMarket::showEvent(QShowEvent* ev)
{
	QWidget::showEvent(ev);
	RequestMarketOverview();
}

void CViewHQMarket::RequestMarketOverview()
{
	if (nullptr != m_pServices && isVisible() && 0 == m_ui->marketTabs->currentIndex() && m_pServices->m_hq.IsAuthenticated())
	{
		m_pServices->m_hq.QueryMarketOverview();
	}
}

void CViewHQMarket::RefreshMarketOverview(const std::string& payload)
{
	QJsonObject data = QJsonDocument::fromJson(QByteArray::fromStdString(payload)).object();
	QString status = data.value("status").toString();
	QList<QLabel*> counts{ m_ui->metric1Value, m_ui->metric2Value, m_ui->metric3Value, m_ui->metric4Value, m_ui->metric5Value };
	QStringList fields{ "rising", "falling", "flat", "limit_up", "limit_down" };
	bool available = "complete" == status || "partial" == status;
	for (qsizetype index = 0; index < counts.size(); ++index)
	{
		QJsonValue value = data.value(fields.at(index));
		counts.at(index)->setText(available && value.isDouble() ? QString::number(value.toInteger()) : "--");
	}
	QJsonValue turnover = data.value("turnover_cents");
	m_ui->metric0Value->setText(available && turnover.isDouble() ? QString("%1 亿").arg(turnover.toDouble() / 10000000000.0, 0, 'f', 2) : "--");
	QString label = "行情概况不可用";
	if (available)
	{
		QString time = QDateTime::fromMSecsSinceEpoch(data.value("snapshot_time_ms").toInteger(), QTimeZone(8 * 3600)).toString("yyyy-MM-dd HH:mm:ss");
		label = "partial" == status
					? QString("部分覆盖 %1/%2 · %3").arg(data.value("valid").toInteger() + data.value("halted").toInteger()).arg(data.value("expected").toInteger()).arg(time)
					: QString("%1 · %2").arg(data.value("historical").toBool() ? "历史快照" : "完整快照", time);
	}
	else if ("preparing" == status)
	{
		label = "准备中";
	}
	m_ui->summaryBadge->setText(label);
}

void CViewHQMarket::RequestSectors()
{
	if (m_bOverviewRequested)
	{
		return;
	}
	if (!m_pServices->m_login.IsAuthenticated())
	{
		m_ui->sectorState->setText("等待行情服务连接");
		m_ui->sectorState->show();
		return;
	}
	m_bOverviewRequested = true;
	if (m_sectors.empty())
	{
		m_ui->sectorState->setText("正在加载行业板块…");
		m_ui->sectorState->show();
	}
	m_pServices->m_hq.QuerySectors(SectorType::industry);
}

void CViewHQMarket::RefreshSectors(const CSectorListEvent& ev)
{
	if (!ev.m_strError.empty())
	{
		m_bOverviewRequested = false;
		m_ui->sectorState->setText(QString::fromStdString(ev.m_strError));
		m_ui->sectorState->show();
		return;
	}

	m_sectors = ev.m_sectors;
	std::stable_sort(m_sectors.begin(), m_sectors.end(), [](const CSectorInfo& left, const CSectorInfo& right)
	{
		return left.m_change_available != right.m_change_available ? left.m_change_available : left.m_fChangePercent > right.m_fChangePercent;
	});
	PublishSectors();
	if (m_sectors.empty())
	{
		m_strSelectedSectorCode.clear();
		m_sector_request_id = 0;
		m_ui->constituentsPage->SetStatus({}, QStringLiteral("暂无行业板块数据"));
		return;
	}
	const auto vIter = std::find_if(m_sectors.begin(), m_sectors.end(), [this](const CSectorInfo& sector)
	{
		return m_strSelectedSectorCode == QString::fromStdString(sector.m_strCode);
	});
	if (m_sectors.end() == vIter)
	{
		SelectSector(QString::fromStdString(m_sectors.front().m_strCode));
	}
}

void CViewHQMarket::PublishSectors()
{
	QString query = m_ui->sectorSearch->text().trimmed();
	std::vector<CTableRow> rows;
	std::map<std::pair<_TyDataRowId, _TyTableColumnId>, CTableCell> cells;
	rows.reserve(m_sectors.size());
	_TyDataRowId selectedId = 0;
	for (const auto& sector : m_sectors)
	{
		QString name = QString::fromStdString(sector.m_strName);
		QString code = QString::fromStdString(sector.m_strCode);
		if (!name.contains(query, Qt::CaseInsensitive) && !code.contains(query, Qt::CaseInsensitive))
		{
			continue;
		}
		const auto [mIter, inserted] = m_sectorIds.try_emplace(sector.m_strCode, m_nextSectorId);
		if (inserted)
		{
			++m_nextSectorId;
		}
		if (m_strSelectedSectorCode == code)
		{
			selectedId = mIter->second;
		}
		QString percent = "—";
		CTableCell& cell = cells[{ mIter->second, 2 }];
		if (sector.m_change_available)
		{
			percent = QStringLiteral("%1%2%").arg(0.0 < sector.m_fChangePercent ? "+" : "", QString::number(sector.m_fChangePercent, 'f', 2));
			if (0.0 < sector.m_fChangePercent)
			{
				cell.m_foreground = UIStyle::PriceUp;
			}
			else if (0.0 > sector.m_fChangePercent)
			{
				cell.m_theme_color = UIStyle::PriceDown;
			}
		}
		rows.push_back({ mIter->second, { sector.m_strName, percent.toStdString() } });
	}
	QScrollBar* scrollBar = m_ui->sectorTable->verticalScrollBar();
	int scrollPosition = scrollBar->value();
	PublishTable(m_sector_table_data, *m_ui->sectorTable, rows);
	m_ui->sectorTable->DataModel()->SetCells(std::move(cells));
	m_ui->sectorTable->SelectRowId(selectedId);
	scrollBar->setValue(scrollPosition);
	m_ui->sectorState->setText(rows.empty() ? QStringLiteral("暂无匹配的行业板块") : QString());
	m_ui->sectorState->setVisible(rows.empty());
}

void CViewHQMarket::SelectSector(const QString& code)
{
	if (m_strSelectedSectorCode == code && !m_sector_query_failed)
	{
		return;
	}
	const auto vIter = std::find_if(m_sectors.begin(), m_sectors.end(), [&code](const CSectorInfo& sector)
	{
		return code == QString::fromStdString(sector.m_strCode);
	});
	if (m_sectors.end() == vIter)
	{
		return;
	}
	m_strSelectedSectorCode = code;
	m_sector_query_failed = false;
	PublishSectors();
	m_ui->constituentsPage->SetStatus(QString::fromStdString(vIter->m_strName), QStringLiteral("正在加载成分股…"));
	m_pServices->m_hq.QuerySectorConstituents(SectorType::industry, vIter->m_strCode, &m_sector_request_id);
}

void CViewHQMarket::RefreshConstituents(const CSectorConstituentsEvent& ev)
{
	if (m_sector_request_id != ev.m_nRequestId)
	{
		return;
	}
	if (!ev.m_strError.empty())
	{
		m_sector_query_failed = true;
		m_ui->constituentsPage->SetStatus({}, QString::fromStdString(ev.m_strError));
		return;
	}
	if (m_strSelectedSectorCode != QString::fromStdString(ev.m_sector.m_strCode))
	{
		return;
	}
	m_ui->constituentsPage->SetSector(ev.m_sector, ev.m_securities);
}

void CViewHQMarket::SetupIndexStatus(QHBoxLayout& layout)
{
	QStringList names{ "沪", "深", "创", "科" };
	QWidget* parent = layout.parentWidget();
	layout.setSpacing(4);
	for (std::size_t i = 0; i < m_index_status.size(); ++i)
	{
		if (0 != i)
		{
			QFrame* divider = new QFrame(parent);
			divider->setObjectName("indexDivider");
			divider->setFixedSize(1, 16);
			layout.addWidget(divider);
		}
		QHBoxLayout* group = new QHBoxLayout();
		layout.addLayout(group, 1);
		group->setSpacing(8);
		group->addStretch();
		group->addWidget(new QLabel(names.at(i), parent));
		IndexStatus& status = m_index_status[i];
		status.m_quote = new QLabel(parent);
		status.m_quote->setProperty("overviewChange", true);
		status.m_turnover = new QLabel(parent);
		status.m_turnover->setObjectName("indexTurnover");
		group->addWidget(status.m_quote);
		group->addWidget(status.m_turnover);
		group->addStretch();
	}
}

void CViewHQMarket::RefreshQuotes()
{
	std::array prices{ m_ui->shanghaiPrice, m_ui->shenzhenPrice, m_ui->chinextPrice, m_ui->starPrice };
	std::array changes{ m_ui->shanghaiChange, m_ui->shenzhenChange, m_ui->chinextChange, m_ui->starChange };
	for (std::size_t i = 0; i < OverviewIndices.size(); ++i)
	{
		CQuote quote;
		bool valid = m_pServices->m_hq.FindQuote(OverviewIndices[i], quote) && !quote.m_bStale && 0.0 < quote.m_fLastPrice && 0.0 < quote.m_fPreClose;
		double change = quote.m_fLastPrice - quote.m_fPreClose;
		QString sign = 0.0 < change ? "+" : "";
		QString price = valid ? QString::number(quote.m_fLastPrice, 'f', 2) : "--";
		QString delta = valid ? sign + QString::number(change, 'f', 2) : "--";
		QString percent = valid ? sign + QString::number(change * 100.0 / quote.m_fPreClose, 'f', 2) + "%" : "--";
		prices[i]->setText(price);
		changes[i]->setText(valid ? percent + "  " + delta : "--");
		IndexStatus& status = m_index_status[i];
		if (!status.m_quote.isNull() && !status.m_turnover.isNull())
		{
			status.m_quote->setText(price + "    " + delta + "    " + percent);
			status.m_turnover->setText(valid ? QString::number(quote.m_turnover / 10000000000.0, 'f', 0) + "亿" : "--");
		}
		QVariant rising = valid && 0.0 != change ? QVariant(0.0 < change) : QVariant();
		for (QLabel* label : { prices[i], changes[i], status.m_quote.data() })
		{
			if (nullptr != label && rising != label->property("rising"))
			{
				label->setProperty("rising", rising);
				UIStyle::Refresh(*label);
			}
		}
	}
}

void CViewHQMarket::OpenSecurityTab(const CSecurity& security)
{
	if (nullptr == m_pServices || !security.IsValid())
	{
		return;
	}
	QString strKey = QString::fromStdString(security.String());
	for (int nIndex = m_nFixedTabCount; m_ui->marketTabs->count() > nIndex; ++nIndex)
	{
		if (strKey == m_ui->marketTabs->widget(nIndex)->property("securityKey").toString())
		{
			m_ui->marketTabs->setCurrentIndex(nIndex);
			return;
		}
	}
	CViewSecurity* pPage = new CViewSecurity(m_ui->marketTabs);
	pPage->Initialize(*m_pServices, security);
	pPage->setProperty("securityKey", strKey);
	int nIndex = m_ui->marketTabs->addTab(pPage, QString::fromStdString(security.m_strCode + " " + security.m_strName));
	QPushButton* pClose = new QPushButton(m_ui->marketTabs->tabBar());
	pClose->setIcon(UIStyle::WindowIcon());
	pClose->setObjectName("closeButton");
	pClose->setIconSize(QSize(16, 16));
	pClose->setFixedSize(22, 22);
	pClose->setToolTip(QStringLiteral("关闭证券页"));
	m_ui->marketTabs->tabBar()->setTabButton(nIndex, QTabBar::RightSide, pClose);
	connect(pClose, &QPushButton::clicked, m_ui->marketTabs, [this, pPage]()
	{
		m_ui->marketTabs->tabCloseRequested(m_ui->marketTabs->indexOf(pPage));
	});
	m_ui->marketTabs->setCurrentIndex(nIndex);
}
