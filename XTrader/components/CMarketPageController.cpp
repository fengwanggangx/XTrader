#include "CMarketPageController.h"
#include "CUITable.h"
#include "../system/CSession.h"
#include "CDataTableModel.h"
#include "CQuoteTableUpdateState.h"
#include "CUICurve.h"
#include "../service/watchlist/CWatchlistService.h"

#include <QAbstractButton>
#include <QAction>
#include <QButtonGroup>
#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QIcon>
#include <QPainter>
#include <QMenu>
#include "CMessageDialog.h"
#include <QMetaObject>
#include <QPushButton>
#include <QPointer>
#include <QSortFilterProxyModel>
#include <QStyle>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QWidget>
#include <algorithm>
#include <map>
#include <set>
#include <iterator>

namespace
{
	void MergeBars(std::vector<CMarketBar>& destination, const std::vector<CMarketBar>& source)
	{
		std::map<std::int64_t, CMarketBar> values;
		for (const CMarketBar& bar : destination)
		{
			values.insert_or_assign(bar.m_nBeginTime, bar);
		}
		for (const CMarketBar& bar : source)
		{
			values.insert_or_assign(bar.m_nBeginTime, bar);
		}
		destination.clear();
		destination.reserve(values.size());
		for (const auto& value : values)
		{
			destination.emplace_back(value.second);
		}
	}

	bool IsTradingTime(const QDateTime& value, bool hk)
	{
		int nDay = value.date().dayOfWeek();
		if ((Qt::Saturday == nDay) || (Qt::Sunday == nDay))
		{
			return false;
		}
		QTime time = value.time();
		return ((QTime(9, 30) <= time) && ((hk ? QTime(12, 1) : QTime(11, 31)) >= time)) || ((QTime(13, 0) <= time) && ((hk ? QTime(16, 1) : QTime(15, 1)) >= time));
	}

} // namespace

class CMarketFilterProxyModel final : public QSortFilterProxyModel
{
public:
	explicit CMarketFilterProxyModel(QObject* parent) : QSortFilterProxyModel(parent)
	{
		setDynamicSortFilter(false);
	}
	int m_hq{ -1 };
	const std::unordered_set<std::string>* m_watchlist{ nullptr };
	const std::unordered_set<std::string>* m_constituents{ nullptr };
	void Refresh()
	{
		invalidateFilter();
	}

protected:
	bool filterAcceptsRow(int nRow, const QModelIndex& parent) const override
	{
		QString strCode = sourceModel()->index(nRow, 0, parent).data(TableRawValueRole).toString();
		if ((nullptr != m_watchlist) && !m_watchlist->contains(strCode.toStdString()))
		{
			return false;
		}
		if ((nullptr != m_constituents) && !m_constituents->contains(strCode.toStdString()))
		{
			return false;
		}
		QString strMarket = sourceModel()->index(nRow, 10, parent).data().toString();
		if (0 == m_hq)
		{
			return ("沪A" == strMarket) || ("深A" == strMarket) || ("创业板" == strMarket) || ("科创板" == strMarket);
		}
		if (4 == m_hq)
		{
			return "指数" == strMarket;
		}
		if (5 == m_hq)
		{
			return "港股" == strMarket;
		}
		return (0 > m_hq) || (1 == m_hq && "北交所" == strMarket) || (2 == m_hq && "创业板" == strMarket) || (3 == m_hq && "科创板" == strMarket);
	}
};

CMarketPageController::CMarketPageController(CTraderServices& services, MarketTableMode mode, CUITable* pTable, QObject* pParent)
	: QObject(pParent), m_mode(mode), m_table(pTable)
{
	m_pServices = &services;
	m_model = new CDataTableModel(this);
	m_proxy = new CMarketFilterProxyModel(this);
	m_proxy->setSourceModel(m_model);
	if (MarketTableMode::Constituents == mode)
	{
		m_proxy->m_constituents = &m_constituents;
	}
	if (MarketTableMode::Watchlist == mode)
	{
		m_proxy->m_watchlist = &m_watchlist;
	}
	m_table->setModel(m_proxy);
	QString headerTable;
	switch (mode)
	{
	case MarketTableMode::Watchlist:
		headerTable = QStringLiteral("market_watchlist");
		break;
	case MarketTableMode::AShare:
		headerTable = QStringLiteral("market_a_share");
		break;
	case MarketTableMode::Constituents:
		headerTable = QStringLiteral("sector_constituents");
		break;
	case MarketTableMode::Index:
		headerTable = QStringLiteral("market_index");
		break;
	case MarketTableMode::HongKong:
		headerTable = QStringLiteral("market_hong_kong");
		break;
	}
	QList<_TyTableColumnId> hiddenColumns{ 6, 8, 9, 10, 11, 12, 13 };
	hiddenColumns.append({ 4, 7 });
	if (MarketTableMode::Constituents != mode)
	{
		hiddenColumns.append(static_cast<_TyTableColumnId>(MarketQuoteColumn::Turnover));
	}
	m_table->SetHeaderTable(headerTable, std::move(hiddenColumns));
	m_quoteUpdateState = std::make_shared<CQuoteTableUpdateState>();
	QTimer* pQuoteTimer = new QTimer(this);
	pQuoteTimer->setInterval(250);
	connect(pQuoteTimer, &QTimer::timeout, this, [this]()
	{
		CDataTableView view;
		CDataChangeSet changes;
		if (m_quoteUpdateState->Take(view, changes))
		{
			OnQuoteTableUpdate(view, changes);
		}
	});
	pQuoteTimer->start();
	connect(m_table, &CUITable::OperationRequested, this, [this](const CTableOperation& operation)
	{
		if (TableOperationKind::Selection == operation.m_kind)
		{
			RefreshSelection();
		}
		else if (TableOperationKind::ResultsChanged == operation.m_kind)
		{
			EnsureSelection();
		}
	});
	connect(m_table, &CUITable::ContextMenuRequested, this, [this](_TyDataRowId rowId, _TyTableColumnId, const QPoint& globalPos)
	{
		ShowSecurityMenu(rowId, globalPos);
	});
	BindService();
	m_pHistoryTimer = new QTimer(this);
	m_pHistoryTimer->setInterval(60000);
	connect(m_pHistoryTimer, &QTimer::timeout, this, [this]()
	{
		RefreshMinuteHistory();
	});
	m_pHistoryTimer->start();
}

void CMarketPageController::ShowSecurityMenu(_TyDataRowId rowId, const QPoint& globalPos)
{
	CSecurity security = GetSecurity(rowId);
	if (!security.IsValid())
	{
		return;
	}
	std::string key = security.String();
	CWatchlistService& watchlist = m_pServices->m_watchlist;
	std::optional<bool> included = watchlist.Contains(key);
	QMenu menu;
	menu.setObjectName("marketContextMenu");
	QAction* add = menu.addAction(QIcon(":/market/add.svg"), "加入自选");
	QAction* remove = menu.addAction(QIcon(":/market/minus.svg"), "删除自选");
	menu.addAction(QIcon(":/market/right_arrow.svg"), "股票详情")->setEnabled(false);
	add->setVisible(MarketTableMode::Watchlist != m_mode);
	add->setEnabled(included.has_value() && !*included);
	remove->setEnabled(included.value_or(false));
	QPointer<CMarketPageController> self(this);
	QAction* chosen = menu.exec(globalPos);
	if (self.isNull() || (chosen != add && chosen != remove))
	{
		return;
	}
	if (included != watchlist.Contains(key) || !m_pServices->m_login.IsAuthenticated())
	{
		CMessageDialog::Show(m_table, "自选列表状态已变化，请重新打开菜单", "自选股");
		return;
	}
	bool sent = chosen == add ? watchlist.Add({ key }) : watchlist.Remove({ key });
	if (!sent)
	{
		CMessageDialog::Show(m_table, "连接不可用，自选操作未发送", "自选股");
	}
}

CMarketPageController::~CMarketPageController()
{
	CHQService& service = m_pServices->m_hq;
	if (0 != m_quoteTableToken)
	{
		service.RemoveQuoteTableHandler(m_quoteTableToken);
		m_quoteTableToken = 0;
	}
	if (0 != m_historyToken)
	{
		service.RemoveHistoryHandler(m_historyToken);
		m_historyToken = 0;
	}
	if (nullptr != m_table)
	{
		QSignalBlocker tableSignals(m_table);
		m_table->setModel(nullptr);
	}
}

void CMarketPageController::SetCharts(QLabel* pTitle, QLabel* pPrice, QLabel* pState, CUICurve* pIntraday, CUICurve* pCandles)
{
	m_stockTitle = pTitle;
	m_price = pPrice;
	m_chartState = pState;
	m_chartState->setTextFormat(Qt::PlainText);
	m_chartState->setMinimumWidth(0);
	m_chartState->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
	m_chartErrorInfo = m_chartState->parentWidget()->findChild<QLabel*>("chartErrorInfo");
	if (nullptr != m_chartErrorInfo)
	{
		m_chartErrorInfo->setFixedSize(16, 16);
		QPixmap icon = QIcon(":/market/info_circle.svg").pixmap(16, 16);
		QPainter painter(&icon);
		painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
		painter.fillRect(icon.rect(), QColor("#7b91ac"));
		painter.end();
		m_chartErrorInfo->setPixmap(icon);
		m_chartErrorInfo->setAccessibleName("错误详情");
		m_chartErrorInfo->hide();
	}
	m_intraday = pIntraday;
	m_candles = pCandles;
	m_intraday->SetMode(CurveMode::Intraday);
	RefreshSelection();
}

void CMarketPageController::SetChartState(const QString& text, const QString& detail)
{
	m_chartState->setText(text);
	m_chartState->setToolTip(QString());
	if (nullptr != m_chartErrorInfo)
	{
		m_chartErrorInfo->setToolTip(detail.isEmpty() ? QString() : QString("<qt>%1</qt>").arg(detail.toHtmlEscaped()));
		m_chartErrorInfo->setVisible(!detail.isEmpty());
	}
}

QWidget* CMarketPageController::CreateIntradayControls(QWidget* pParent)
{
	QWidget* pControls = new QWidget(pParent);
	pControls->setObjectName("intradayPeriodBar");
	pControls->setAttribute(Qt::WA_StyledBackground, true);
	pControls->setFixedHeight(30);
	QHBoxLayout* pLayout = new QHBoxLayout(pControls);
	pLayout->setContentsMargins(0, 1, 0, 1);
	pLayout->setSpacing(0);
	QButtonGroup* pGroup = new QButtonGroup(pControls);
	pGroup->setExclusive(true);
	for (int nDays = 1; 5 >= nDays; ++nDays)
	{
		QPushButton* pButton = new QPushButton(QString("%1日").arg(nDays), pControls);
		pButton->setCheckable(true);
		pButton->setProperty("chartPeriodButton", true);
		pButton->setProperty("selected", 1 == nDays);
		pButton->setFixedSize(48, 28);
		pGroup->addButton(pButton, nDays);
		pLayout->addWidget(pButton);
		if (1 == nDays)
		{
			pButton->setChecked(true);
		}
	}
	QToolButton* pMore = new QToolButton(pControls);
	pMore->setObjectName("intradayMoreButton");
	pMore->setText("6日");
	pMore->setProperty("selected", false);
	pMore->setPopupMode(QToolButton::InstantPopup);
	pMore->setFixedSize(58, 28);
	connect(pGroup, &QButtonGroup::idClicked, this, [this, pGroup, pMore](int nDays)
	{
		for (QAbstractButton* pButton : pGroup->buttons())
		{
			pButton->setProperty("selected", pGroup->id(pButton) == nDays);
			pButton->style()->unpolish(pButton);
			pButton->style()->polish(pButton);
		}
		pMore->setProperty("selected", false);
		pMore->style()->unpolish(pMore);
		pMore->style()->polish(pMore);
		SetIntradayDays(nDays);
	});
	QMenu* pMenu = new QMenu(pMore);
	pMenu->setObjectName("intradayDaysMenu");
	connect(pMenu, &QMenu::aboutToShow, pMore, [pMenu, pMore]()
	{
		pMenu->setFixedWidth(pMore->width());
	});
	for (int nDays = 6; 10 >= nDays; ++nDays)
	{
		QAction* pAction = pMenu->addAction(QString("%1日").arg(nDays));
		connect(pAction, &QAction::triggered, this, [this, pGroup, pMore, nDays]()
		{
			pGroup->setExclusive(false);
			for (QAbstractButton* pButton : pGroup->buttons())
			{
				pButton->setChecked(false);
				pButton->setProperty("selected", false);
				pButton->style()->unpolish(pButton);
				pButton->style()->polish(pButton);
			}
			pGroup->setExclusive(true);
			pMore->setText(QString("%1日").arg(nDays));
			pMore->setProperty("selected", true);
			pMore->style()->unpolish(pMore);
			pMore->style()->polish(pMore);
			SetIntradayDays(nDays);
		});
	}
	pMore->setMenu(pMenu);
	pLayout->addWidget(pMore);
	pLayout->addStretch(1);
	return pControls;
}

void CMarketPageController::SetIntradayDays(int nDays)
{
	m_nIntradayDays = (std::clamp)(nDays, 1, 10);
	if (nullptr != m_intraday)
	{
		m_intraday->SetIntradayDays(m_nIntradayDays);
		if (m_intraday->AvailableTradingDays() < m_nIntradayDays)
		{
			RequestIntraday(false);
		}
		UpdateIntradayState();
	}
}

QString CMarketPageController::AddWatchlist(const QString& strInput)
{
	if (0 == m_model->rowCount())
	{
		return "证券清单尚未加载，请稍后重试";
	}
	QStringList inputs = strInput.split(QRegularExpression("[,，;；\\s]+"), Qt::SkipEmptyParts);
	if (inputs.isEmpty())
	{
		return "请输入证券代码或名称";
	}
	std::vector<std::string> securities;
	std::unordered_set<std::string> unique;
	int nRowCount = m_model->rowCount();
	for (const QString& strItem : inputs)
	{
		std::vector<std::string> matches;
		for (int nRow = 0; nRowCount > nRow; ++nRow)
		{
			QString strKey = m_model->index(nRow, 0).data(TableRawValueRole).toString();
			QString strName = m_model->index(nRow, 1).data().toString();
			QString strPinyinFullAliases = m_model->index(nRow, static_cast<int>(MarketQuoteColumn::PinyinFullAliases) - 1).data().toString();
			QString strPinyinShortAliases = m_model->index(nRow, static_cast<int>(MarketQuoteColumn::PinyinShortAliases) - 1).data().toString();
			if ((0 == QString::compare(strKey, strItem, Qt::CaseInsensitive)) || (strKey.section('.', 0, 0) == strItem) || strName.contains(strItem, Qt::CaseInsensitive) || strPinyinFullAliases.contains(strItem, Qt::CaseInsensitive) || strPinyinShortAliases.contains(strItem, Qt::CaseInsensitive))
			{
				matches.emplace_back(strKey.toStdString());
			}
		}
		if (matches.empty())
		{
			return "未找到匹配的证券：" + strItem;
		}
		if (1 != matches.size())
		{
			return "匹配到多个证券，请输入完整市场代码：" + strItem;
		}
		if (unique.emplace(matches.front()).second)
		{
			securities.emplace_back(matches.front());
		}
	}
	return m_pServices->m_watchlist.Add(securities) ? QString() : QString("连接不可用，添加失败");
}

QString CMarketPageController::RemoveSelectedWatchlist()
{
	CSecurity security = GetSecurity(m_table->SelectedRowId());
	if (!security.IsValid() || !m_watchlist.contains(security.String()))
	{
		return "请先选择要删除的自选证券";
	}
	return m_pServices->m_watchlist.Remove({ security.String() }) ? QString() : QString("连接不可用，删除失败");
}

void CMarketPageController::SetWatchlist(const std::vector<std::string>& securities)
{
	m_watchlist.clear();
	m_watchlist.insert(securities.begin(), securities.end());
	m_proxy->Refresh();
	m_table->Update();
}

void CMarketPageController::BindService()
{
	CHQService& service = m_pServices->m_hq;
	service.Initialize();
	std::shared_ptr<CQuoteTableUpdateState> quoteUpdateState = m_quoteUpdateState;
	m_quoteTableToken = service.AddQuoteTableHandler([quoteUpdateState](const CDataTableView& view, const CDataChangeSet& changes)
	{
		quoteUpdateState->Publish(view, changes);
	});
	QPointer<CMarketPageController> safeThis(this);
	m_historyToken = service.AddHistoryHandler([safeThis](std::uint64_t nId, const std::string& strSecurity, MarketBarPeriod period, const std::vector<CMarketBar>& bars, const std::string& strError)
	{
		if (safeThis.isNull())
		{
			return;
		}
		QMetaObject::invokeMethod(safeThis.data(), [safeThis, nId, strSecurity, period, bars, strError]()
		{
			if (!safeThis.isNull())
			{
				safeThis->HandleHistory(nId, strSecurity, period, bars, strError);
			}
		}, Qt::QueuedConnection);
	});
	OnQuoteTableUpdate(service.GetQuoteTableView(), CDataChangeSet{});
	m_pServices->m_login.RegisterStateHandler([safeThis](SessionState state, const std::string& strMessage)
	{
		if (!safeThis.isNull())
		{
			QMetaObject::invokeMethod(safeThis.data(), [safeThis, state, strMessage]()
			{
				if (safeThis.isNull())
				{
					return;
				}
				if (SessionState::Ready == state)
				{
					safeThis->m_selectedSecurity.clear();
					safeThis->RefreshSelection();
				}
				else if (nullptr != safeThis->m_chartState)
				{
					safeThis->SetChartState("连接不可用", QString::fromStdString(strMessage));
					safeThis->m_intraday_request_id = 0;
					safeThis->m_minuteRequestId = 0;
					safeThis->m_dayRequestId = 0;
					safeThis->m_intraday->Clear();
					safeThis->m_candles->Clear();
				}
			}, Qt::QueuedConnection);
		}
	});
}

void CMarketPageController::SetConstituents(const std::vector<CSecurity>& securities)
{
	m_constituents.clear();
	m_constituents.reserve(securities.size());
	for (const auto& security : securities)
	{
		m_constituents.emplace(security.String());
	}
	m_proxy->Refresh();
	m_table->Update();
	EnsureSelection();
}

void CMarketPageController::SetMarket(int nIndex)
{
	m_proxy->m_hq = nIndex;
	m_proxy->Refresh();
	m_table->Update();
	EnsureSelection();
}

void CMarketPageController::EnsureSelection()
{
	if (!m_table->currentIndex().isValid() && (0 < m_table->ResultCount()))
	{
		m_table->selectRow(0);
	}
	RefreshSelection();
}

CSecurity CMarketPageController::GetSecurity(_TyDataRowId rowId) const
{
	_TyDataValue code;
	_TyDataValue name;
	const CDataTableView& view = m_model->GetView();
	if (!view.GetValueById(rowId, static_cast<_TyDataColumnId>(MarketQuoteColumn::Security), code) || !view.GetValueById(rowId, static_cast<_TyDataColumnId>(MarketQuoteColumn::Name), name))
	{
		return CSecurity();
	}
	CSecurity security = ParseSecurity(std::get<std::string>(code));
	security.m_strName = std::get<std::string>(name);
	return security;
}

void CMarketPageController::RefreshPresentation(const CDataTableView& view, const CDataChangeSet& changes, bool complete)
{
	bool reset = complete || m_model->GetPresentation().m_columns.empty() || changes.m_bStructureChanged;
	if (reset)
	{
		CTablePresentation presentation;
		for (std::size_t index = 0; index < view.GetSchema().size(); ++index)
		{
			const CDataColumnSchema& schema = view.GetSchema()[index];
			CTableColumn column;
			column.m_id = schema.m_id;
			column.m_title = QString::fromStdString(schema.m_strName);
			column.m_alignment = 2 <= index ? Qt::AlignRight | Qt::AlignVCenter : Qt::AlignLeft | Qt::AlignVCenter;
			if (2 <= index && 5 >= index)
			{
				column.m_precision = 2;
				column.m_signed = 3 == index || 4 == index;
			}
			if (4 == index)
			{
				column.m_suffix = "%";
			}
			presentation.m_columns.emplace_back(std::move(column));
		}
		m_model->SetPresentation(std::move(presentation));
	}
	std::set<_TyDataRowId> changed;
	if (reset)
	{
		changed.insert(view.GetRowIds().begin(), view.GetRowIds().end());
	}
	else
	{
		for (const auto& cell : changes.m_changedCells)
		{
			changed.insert(cell.m_rowId);
		}
	}
	std::map<std::pair<_TyDataRowId, _TyTableColumnId>, CTableCell> cells;
	for (_TyDataRowId row : changed)
	{
		_TyDataValue code;
		_TyDataValue price;
		_TyDataValue percent;
		if (!view.GetValueById(row, 1, code) || !view.GetValueById(row, 3, price) || !view.GetValueById(row, 5, percent))
		{
			continue;
		}
		cells[{ row, 1 }].m_display = QString::fromStdString(std::get<std::string>(code)).section('.', 0, 0);
		double lastPrice = std::get<double>(price);
		QBrush color(QColor(0.0 <= std::get<double>(percent) ? "#f04455" : "#00b987"));
		for (_TyTableColumnId column = 3; column <= (MarketTableMode::Constituents == m_mode ? 7 : 6); ++column)
		{
			CTableCell cell;
			if (0.0 >= lastPrice)
			{
				cell.m_display = MarketTableMode::Constituents == m_mode ? "—" : "--";
			}
			if (5 >= column)
			{
				cell.m_foreground = color;
			}
			cells.emplace(std::make_pair(row, column), std::move(cell));
		}
		if (MarketTableMode::Constituents == m_mode)
		{
			_TyTableColumnId turnoverColumn = static_cast<_TyTableColumnId>(MarketQuoteColumn::Turnover);
			_TyDataValue turnover;
			CTableCell& cell = cells[{ row, turnoverColumn }];
			cell.m_display = "—";
			if (0.0 < lastPrice && view.GetValueById(row, turnoverColumn, turnover))
			{
				double cents = static_cast<double>(std::get<std::int64_t>(turnover));
				cell.m_display = 10000000000.0 <= cents
									 ? QStringLiteral("%1亿").arg(cents / 10000000000.0, 0, 'f', 2)
									 : QStringLiteral("%1万").arg(cents / 1000000.0, 0, 'f', 2);
			}
		}
	}
	m_model->SetCells(std::move(cells));
}

void CMarketPageController::OnQuoteTableUpdate(const CDataTableView& view, const CDataChangeSet& changes)
{
	bool complete = m_model->GetView().GetSourceId() != view.GetSourceId() || m_model->GetView().GetVersion() + 1 != view.GetVersion();
	m_model->SetView(view, changes);
	RefreshPresentation(view, changes, complete);
	bool bFilterChanged = changes.m_bStructureChanged || !changes.m_insertedRows.empty() || !changes.m_deletedRows.empty();
	if (!bFilterChanged)
	{
		bFilterChanged = std::any_of(changes.m_changedCells.begin(), changes.m_changedCells.end(), [](const CDataCellChange& change)
		{
			return (static_cast<_TyDataColumnId>(MarketQuoteColumn::Security) == change.m_columnId) ||
				   (static_cast<_TyDataColumnId>(MarketQuoteColumn::Name) == change.m_columnId) ||
				   (static_cast<_TyDataColumnId>(MarketQuoteColumn::Market) == change.m_columnId) ||
				   (static_cast<_TyDataColumnId>(MarketQuoteColumn::PinyinFullAliases) == change.m_columnId) ||
				   (static_cast<_TyDataColumnId>(MarketQuoteColumn::PinyinShortAliases) == change.m_columnId);
		});
	}
	if (bFilterChanged)
	{
		m_proxy->Refresh();
		m_table->Update();
	}
	EnsureSelection();
}

void CMarketPageController::RefreshSelection()
{
	if (nullptr == m_intraday)
	{
		return;
	}
	CSecurity security = GetSecurity(m_table->SelectedRowId());
	if (!security.IsValid())
	{
		m_stockTitle->setText("没有匹配的证券");
		m_selectedSecurity.clear();
		m_price->setText("--");
		SetChartState(m_pServices->m_login.IsAuthenticated() ? "暂无证券数据" : "连接不可用");
		m_intraday->Clear();
		m_candles->Clear();
		m_intraday_points.clear();
		m_intraday_request_id = 0;
		m_minuteBars.clear();
		m_dayBars.clear();
		m_minuteRequestId = 0;
		m_dayRequestId = 0;
		return;
	}
	m_stockTitle->setText(QString::fromStdString(security.m_strName + "  " + security.String()));
	_TyDataValue priceValue;
	_TyDataValue percentValue;
	m_model->GetView().GetValueById(m_table->SelectedRowId(), 3, priceValue);
	m_model->GetView().GetValueById(m_table->SelectedRowId(), 5, percentValue);
	double fPrice = std::get<double>(priceValue);
	double fPercent = std::get<double>(percentValue);
	CQuote quote;
	double fReferencePrice = 0.0;
	if (m_pServices->m_hq.FindQuote(security, quote))
	{
		fReferencePrice = quote.m_fPreClose;
	}
	if ((0.0 >= fReferencePrice) && (0.0 < fPrice) && (-100.0 < fPercent))
	{
		fReferencePrice = fPrice / (1.0 + fPercent / 100.0);
	}
	m_intraday->SetReferencePrice(fReferencePrice);
	m_price->setText(0.0 < fPrice ? QString("%1    %2%3%").arg(fPrice, 0, 'f', 2).arg(0 <= fPercent ? "+" : "").arg(fPercent, 0, 'f', 2) : "--");
	m_price->setProperty("rising", 0 <= fPercent);
	m_price->style()->unpolish(m_price);
	m_price->style()->polish(m_price);
	if (m_selectedSecurity == security.String())
	{
		return;
	}
	m_selectedSecurity = security.String();
	m_intraday->SetHongKong(Exchange::hkex == security.m_hq);
	m_candles->SetHongKong(Exchange::hkex == security.m_hq);
	m_intraday->Clear();
	m_candles->Clear();
	m_intraday_points.clear();
	m_intraday_request_id = 0;
	m_minuteBars.clear();
	m_dayBars.clear();
	m_minuteRequestId = 0;
	m_dayRequestId = 0;
	SetChartState("正在查询历史行情");
	RequestHistory(CurveMode::Intraday);
	RequestHistory(m_candles->GetMode());
}

void CMarketPageController::RequestHistory(CurveMode mode)
{
	CSecurity security = GetSecurity(m_table->SelectedRowId());
	if (!security.IsValid())
	{
		return;
	}
	if (CurveMode::Intraday == mode)
	{
		RequestIntraday(false);
		return;
	}
	CUICurve* curve = m_candles;
	if (nullptr == curve)
	{
		return;
	}
	curve->Clear();
	curve->SetMode(mode);
	if (curve->IsMinuteMode())
	{
		if (!m_minuteBars.empty())
		{
			curve->SetBars(m_minuteBars);
			return;
		}
		RequestMinuteHistory(false);
		return;
	}
	if (!m_dayBars.empty())
	{
		curve->SetBars(m_dayBars);
		return;
	}
	if (0 != m_dayRequestId)
	{
		return;
	}
	QDateTime now = QDateTime::currentDateTime();
	std::int64_t nBegin = now.addYears(-10).toMSecsSinceEpoch();
	if (!m_pServices->m_hq.QueryHistory(security, MarketBarPeriod::Day, nBegin, now.toMSecsSinceEpoch(), &m_dayRequestId))
	{
		SetChartState("历史查询未发送，请检查连接");
	}
}

void CMarketPageController::RequestMinuteHistory(bool bIncremental)
{
	if (0 != m_minuteRequestId)
	{
		return;
	}
	CSecurity security = GetSecurity(m_table->SelectedRowId());
	if (!security.IsValid())
	{
		return;
	}
	QDateTime now = QDateTime::currentDateTime();
	std::int64_t nBegin = now.addDays(-21).toMSecsSinceEpoch();
	if (bIncremental && !m_minuteBars.empty())
	{
		nBegin = m_minuteBars.back().m_nBeginTime;
	}
	if (!m_pServices->m_hq.QueryHistory(security, MarketBarPeriod::Minute, nBegin, now.toMSecsSinceEpoch(), &m_minuteRequestId))
	{
		m_minuteRequestId = 0;
		SetChartState("历史查询未发送，请检查连接");
	}
}

void CMarketPageController::RequestIntraday(bool incremental)
{
	if (0 != m_intraday_request_id || m_selectedSecurity.empty())
	{
		return;
	}
	CSecurity security = GetSecurity(m_table->SelectedRowId());
	if (!security.IsValid())
	{
		return;
	}
	QDateTime now = QDateTime::currentDateTime();
	bool refresh = incremental && !m_intraday_points.empty();
	std::int64_t begin = refresh ? m_intraday_points.back().m_nBeginTime : now.addDays(-21).toMSecsSinceEpoch();
	m_requested_days = m_nIntradayDays;
	if (!m_pServices->m_hq.QueryHistory(security, MarketBarPeriod::Intraday, begin, now.toMSecsSinceEpoch(), &m_intraday_request_id, refresh ? 1 : m_requested_days))
	{
		m_intraday_request_id = 0;
		SetChartState("分时查询未发送，请检查连接");
	}
}

void CMarketPageController::RefreshMinuteHistory()
{
	if ((nullptr == m_table) || !m_table->isVisible() || m_selectedSecurity.empty() || !IsTradingTime(QDateTime::currentDateTime(), Exchange::hkex == GetSecurity(m_table->SelectedRowId()).m_hq))
	{
		return;
	}
	RequestIntraday(true);
	if (m_candles->IsMinuteMode())
	{
		RequestMinuteHistory(true);
	}
}

void CMarketPageController::UpdateIntradayState()
{
	if ((nullptr == m_intraday) || (nullptr == m_chartState))
	{
		return;
	}
	int nAvailable = m_intraday->AvailableTradingDays();
	if (0 == nAvailable)
	{
		SetChartState("暂无分时行情");
		return;
	}
	SetChartState(nAvailable < m_nIntradayDays ? QString("仅有 %1 日数据").arg(nAvailable) : QString("%1 日分时已加载").arg(m_nIntradayDays));
}

void CMarketPageController::HandleHistory(std::uint64_t nId, const std::string& strSecurity, MarketBarPeriod period, const std::vector<CMarketBar>& bars, const std::string& strError)
{
	if (strSecurity != GetSecurity(m_table->SelectedRowId()).String())
	{
		return;
	}
	bool intraday = MarketBarPeriod::Intraday == period;
	bool minute = MarketBarPeriod::Minute == period;
	std::uint64_t& pending = intraday ? m_intraday_request_id : (minute ? m_minuteRequestId : m_dayRequestId);
	if (0 == nId || pending != nId)
	{
		return;
	}
	pending = 0;
	if (!strError.empty())
	{
		if (intraday || minute == m_candles->IsMinuteMode())
		{
			SetChartState(intraday ? "分时行情加载失败" : "K线行情加载失败", QString::fromStdString(strError));
		}
		return;
	}
	if (intraday)
	{
		MergeBars(m_intraday_points, bars);
		m_intraday->SetBars(m_intraday_points);
		UpdateIntradayState();
		if (m_requested_days < m_nIntradayDays && m_intraday->AvailableTradingDays() < m_nIntradayDays)
		{
			RequestIntraday(false);
		}
		return;
	}
	if (minute)
	{
		MergeBars(m_minuteBars, bars);
	}
	else
	{
		m_dayBars = bars;
	}
	if (minute == m_candles->IsMinuteMode())
	{
		m_candles->SetBars(minute ? m_minuteBars : m_dayBars);
	}
}
