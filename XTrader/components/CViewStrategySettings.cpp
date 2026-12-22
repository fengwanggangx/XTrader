#include "CViewStrategySettings.h"
#include "CUIStyle.h"
#include "../service/hqmarket/CHQService.h"
#include "../system/CSession.h"
#include "CStrategyEditDialog.h"
#include "CViewTradeAccounts.h"
#include "../request/ai.pb.h"
#include "../service/strategy/StrategySettings.h"
#include "ui_CViewStrategySettings.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QTabWidget>

#include <QHeaderView>
#include "CMessageDialog.h"
#include <QMetaObject>
#include <QPointer>
#include <QStringList>
#include <QTabBar>
#include "CTradeActionButton.h"
#include "CTableData.h"
#include <QTimer>
#include <QSortFilterProxyModel>

namespace
{
	QString RuntimeStatus(bool enabled,
		const CStrategyService::CRuntimeSnapshot* snapshot,
		bool stale)
	{
		if (!enabled)
		{
			return "已禁用";
		}
		if (stale)
		{
			return "状态已过期";
		}
		if (nullptr == snapshot)
		{
			return "运行状态未知";
		}
		switch (snapshot->m_state)
		{
		case 0:
			return "已创建";
		case 1:
			return "已初始化";
		case 2:
			return "启动中";
		case 3:
			return "运行中";
		case 4:
			return "暂停中";
		case 5:
			return "已暂停";
		case 6:
			return "停止中";
		case 7:
			return "已停止";
		case 8:
			return "异常";
		default:
			return "运行状态未知";
		}
	}
} // namespace

class CStrategyFilterProxyModel final : public QSortFilterProxyModel
{
public:
	explicit CStrategyFilterProxyModel(QObject* parent) : QSortFilterProxyModel(parent)
	{
	}
	QHash<quint64, QString> m_symbols;

	void SetFilter(const QString& keyword, const QString& status)
	{
		beginFilterChange();
		m_keyword = keyword;
		m_status = status;
		endFilterChange();
	}

protected:
	bool filterAcceptsRow(int row, const QModelIndex& parent) const override
	{
		bool matches = m_keyword.isEmpty() || m_symbols.value(sourceModel()->index(row, 0, parent).data(TableRowIdRole).toULongLong()).contains(m_keyword, Qt::CaseInsensitive);
		for (int column = 0; column < 4; ++column)
		{
			matches = matches || sourceModel()->index(row, column, parent).data().toString().contains(m_keyword, Qt::CaseInsensitive);
		}
		return matches && (m_status.isEmpty() || sourceModel()->index(row, 5, parent).data().toString() == m_status);
	}

private:
	QString m_keyword;
	QString m_status;
};

CViewStrategySettings::CViewStrategySettings(QWidget* pParent)
	: QWidget(pParent),
	  m_ui(std::make_unique<Ui::CViewStrategySettingsClass>())
{
}

void CViewStrategySettings::Initialize(CTraderServices& services)
{
	if (nullptr != m_pServices)
	{
		return;
	}
	m_pServices = &services;
	m_ui->setupUi(this);
	m_ui->newButton->SetToolbarIcon(":/strategy/circle-plus.svg");
	m_ui->pauseButton->SetToolbarIcon(":/strategy/circle-pause.svg");
	m_ui->startButton->SetToolbarIcon(":/strategy/start.svg");
	m_ui->stopButton->SetToolbarIcon(":/strategy/player-stop.svg");
	m_ui->deleteButton->SetToolbarIcon(":/strategy/trash.svg");
	QPushButton* actions = new CTradeActionButton(this);
	actions->setText("操作");
	QMenu* menu = new QMenu(actions);
	actions->setMenu(menu);
	m_ui->toolbarLayout->insertWidget(6, actions);
	const std::vector<std::pair<QString, std::string>> operations = {
		{ "重新布防", "rearm" },
		{ "解除买入保护锁", "unlock" },
		{ "暂停退出任务", "pause_execution" },
		{ "恢复退出任务", "resume_execution" },
		{ "确认价格基准", "confirm_basis" },
		{ "重新对账", "reconcile" }
	};
	for (const auto& [label, operation] : operations)
	{
		QAction* action = menu->addAction(label);
		connect(action, &QAction::triggered, this, [this, operation]()
		{
			int row = SelectedStrategyRow();
			if ((0 > row) ||
				(static_cast<std::size_t>(row) >= m_strategies.size()) ||
				!m_pServices->m_strategy.IsAuthenticated() ||
				!m_pendingOperations.empty() || m_bConfigStale ||
				m_bRuntimeStale)
			{
				return;
			}
			std::uint64_t requestId = m_pServices->m_strategy.ActionStrategy(
				m_strategies[row].strategy_id(), operation);
			if (0 != requestId)
			{
				m_pendingOperations.emplace(requestId, "策略操作");
				RefreshConnection();
			}
		});
	}
	connect(menu->addAction("复制策略"), &QAction::triggered, this,
		[this]()
	{
		int row = SelectedStrategyRow();
		if ((0 > row) ||
			(static_cast<std::size_t>(row) >= m_strategies.size()) ||
			!m_pServices->m_strategy.IsAuthenticated() ||
			!m_pendingOperations.empty() || m_bConfigStale)
		{
			return;
		}
		std::uint64_t generation =
			m_pServices->m_strategy.GetGeneration();
		request::StrategyInfo copy = m_strategies[row];
		copy.set_strategy_id(0);
		copy.set_config_revision(0);
		copy.set_enabled(false);
		copy.set_auto_start(false);
		copy.set_strategy_name(copy.strategy_name() + " 副本");
		CStrategyEditDialog dialog(*m_pServices, this);
		dialog.SetStrategy(copy);
		if ((QDialog::Accepted != dialog.exec()) ||
			(generation != m_pServices->m_strategy.GetGeneration()) ||
			!m_pServices->m_strategy.IsAuthenticated())
		{
			return;
		}
		std::uint64_t requestId =
			m_pServices->m_strategy.AddStrategy(dialog.GetStrategy());
		if (0 != requestId)
		{
			m_pendingOperations.emplace(requestId, "复制策略");
			RefreshConnection();
		}
	});
	QPushButton* refreshButton = new CTradeActionButton("刷新", ":/trade/refresh.svg", this);
	m_ui->toolbarLayout->insertWidget(6, refreshButton);
	connect(refreshButton, &QPushButton::clicked, this, [this]()
	{
		if (m_pServices->m_strategy.IsAuthenticated())
		{
			m_pServices->m_strategy.Invalidate();
			m_pServices->m_strategy.QueryStrategies();
			m_pServices->m_strategy.QueryRuntime();
			RefreshConnection();
		}
	});
	m_ui->modifyButton->SetToolbarIcon(":/strategy/pencil.svg");
	m_ui->instancesPage->setStyleSheet(UIStyle::Load(":/styles/strategy-pages.qss"));
	m_ui->toolbarLayout->setSpacing(7);
	for (int i = 0; i < 8; ++i)
	{
		m_ui->toolbarLayout->itemAt(i)->widget()->setFixedSize(70, 33);
	}
	m_ui->newButton->setFixedWidth(76);
	m_ui->newButton->setIcon(CTradeActionButton::MakeIcon(":/strategy/circle-plus.svg", Qt::white));
	m_ui->newButton->setStyleSheet(m_ui->newButton->styleSheet() + "QPushButton:enabled{background:#315deb;color:white;border-color:#315deb;} QPushButton:enabled:hover{background:#244ecb;}");
	m_ui->deleteButton->setIcon(CTradeActionButton::MakeIcon(":/strategy/trash.svg", QColor("#d34f4f")));
	m_ui->deleteButton->setStyleSheet(m_ui->deleteButton->styleSheet() + "QPushButton:enabled:!hover{color:#d34f4f;}");
	m_ui->searchEdit->setPlaceholderText("搜索策略、标的或模板");
	m_ui->instancesLayout->setSpacing(12);
	m_ui->searchEdit->setMaximumWidth(288);
	m_ui->toolbarLayout->setStretch(8, 1);
	m_ui->toolbarLayout->setStretch(9, 2);
	m_ui->searchEdit->setMinimumWidth(155);
	m_ui->searchEdit->setFixedHeight(33);
	m_ui->statusCombo->setFixedSize(128, 33);
	m_ui->strategyCountTitle->setText("策略数量");
	QLabel* hint = new QLabel(m_ui->strategyCountTitle);
	hint->setPixmap(CTradeActionButton::MakeIcon(":/market/info_circle.svg", QColor("#8190a4")).pixmap(14, 14));
	QHBoxLayout* titleLayout = new QHBoxLayout(m_ui->strategyCountTitle);
	titleLayout->setContentsMargins(m_ui->strategyCountTitle->fontMetrics().horizontalAdvance("策略数量") + 10, 0, 0, 0);
	titleLayout->addWidget(hint, 0, Qt::AlignLeft | Qt::AlignVCenter);
	m_ui->strategyCountTitle->setToolTip("全部策略实例数量，不受搜索和状态筛选影响");
	m_ui->strategyCountHint->hide();
	m_ui->runningCountHint->hide();
	m_panel.Setup(m_ui->detailsTabs, m_ui->runtimeLabel);
	m_pInstances = m_ui->instancesTable;
	DefineTable(m_instanceTable, { { 1, "策略名称", DataType::String }, { 2, "策略模板", DataType::String }, { 3, "交易券商", DataType::String }, { 4, "交易账户", DataType::String }, { 5, "标的数量", DataType::Int64 }, { 6, "状态", DataType::String } });
	PublishTable(m_instanceTable, *m_pInstances, {});
	m_instanceFilter = new CStrategyFilterProxyModel(m_pInstances);
	m_instanceFilter->setSourceModel(m_pInstances->DataModel());
	m_pInstances->setModel(m_instanceFilter);
	m_pSearch = m_ui->searchEdit;
	UIStyle::SetupSearchField(*m_pSearch);
	m_pStatus = m_ui->statusCombo;
	m_pStatus->clear();
	m_pStatus->addItems({ "全部状态", "已创建", "已初始化", "启动中", "运行中",
		"暂停中", "已暂停", "停止中", "已停止", "已禁用", "异常",
		"状态已过期", "运行状态未知" });
	m_ui->runningCountTitle->setText("运行中");
	m_ui->pauseButton->setText("暂停");
	m_ui->deleteButton->setText("删除");
	m_ui->newButton->setToolTip("新建策略配置");
	m_ui->modifyButton->setToolTip("仅可修改已初始化或已停止、且无活跃委托的策略；请先等待配置及运行状态刷新");
	m_ui->pauseButton->setToolTip("暂停运行中的策略");
	m_ui->startButton->setToolTip("启动已初始化、已暂停或已停止的策略");
	m_ui->stopButton->setToolTip("停止选中的策略");
	m_ui->deleteButton->setToolTip("删除选中的策略配置");
	CViewTradeAccounts* accountsPage =
		new CViewTradeAccounts(*m_pServices, m_ui->strategyTabs);
	m_ui->strategyTabs->insertTab(0, accountsPage, "交易账户");
	m_ui->strategyTabs->setCurrentIndex(0);
	accountsPage->SetStrategyNavigation([this](std::uint64_t strategyId)
	{
		m_ui->strategyTabs->setCurrentWidget(m_ui->instancesPage);
		m_pSearch->clear();
		m_pStatus->setCurrentIndex(0);
		m_selectedStrategyId = strategyId;
		RefreshRows();
		m_pServices->m_strategy.QueryStrategies();
	});
	m_ui->detailsTabs->tabBar()->setDrawBase(false);
	m_ui->detailsTabs->tabBar()->setExpanding(false);
	m_ui->detailLayout->setContentsMargins(8, 4, 8, 4);
	m_ui->listLayout->setContentsMargins(4, 4, 4, 0);
	m_ui->resultCount->setFixedHeight(34);
	m_pInstances->setShowGrid(false);
	m_pInstances->setItemDelegate(new strategy::CInstanceDelegate(m_pInstances));
	m_pInstances->verticalHeader()->setDefaultSectionSize(40);
	m_pInstances->horizontalHeader()->setFixedHeight(38);
	m_pInstances->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	m_pInstances->SetHeaderTable("strategy_instances_v2");
	m_pInstances->horizontalHeader()->setStretchLastSection(false);
	int widths[] = { 80, 108, 80, 108, 74, 96 };
	for (int i = 0; i < 6; ++i)
	{
		m_pInstances->setColumnWidth(i, widths[i]);
	}
	m_pInstances->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
	m_pInstances->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
	m_ui->detailSplitter->setHandleWidth(8);
	m_ui->detailSplitter->setChildrenCollapsible(false);
	m_ui->detailSplitter->setSizes({ 620, 500 });
	connect(m_ui->strategyTabs, &QTabWidget::currentChanged, this, [this]()
	{
		if (m_ui->instancesPage->isVisible() &&
			m_pServices->m_strategy.IsAuthenticated())
		{
			m_pServices->m_strategy.QueryRuntime();
			// 账户验证后可见策略集合会改变，即使上一次空列表仍在缓存中。
			m_pServices->m_strategy.QueryStrategies();
		}
	});
	connect(m_pSearch, &QLineEdit::textChanged, this,
		&CViewStrategySettings::RefreshFilter);
	connect(m_pStatus, &QComboBox::currentIndexChanged, this,
		&CViewStrategySettings::RefreshFilter);
	connect(m_pInstances, &CUITable::OperationRequested, this, [this](const CTableOperation& operation)
	{
		if (TableOperationKind::Selection == operation.m_kind)
		{
			RefreshDetails();
		}
	});
	CStrategyService& service = m_pServices->m_strategy;
	service.Initialize();
	QPointer<CViewStrategySettings> safeThis(this);
	m_nAccountToken = m_pServices->m_account.Subscribe(
		[safeThis](const CAccountService::CResult& result)
	{
		if (!safeThis.isNull() &&
			((_TyRequest::TRADE_ACCOUNT_LIST_QUERY == result.m_type) ||
				(_TyRequest::TRADE_ACCOUNT_STATE_PUSH == result.m_type) ||
				(_TyRequest::TRADE_ACCOUNT_LOGIN == result.m_type) ||
				(_TyRequest::TRADE_ACCOUNT_DISCONNECT == result.m_type) ||
				(result.m_bSessionReset)))
		{
			QMetaObject::invokeMethod(
				safeThis.data(),
				[safeThis]()
			{
				if (!safeThis.isNull())
				{
					safeThis->RefreshRows();
					if (safeThis->m_ui->instancesPage->isVisible() && safeThis->m_pServices->m_strategy.IsAuthenticated())
					{
						safeThis->m_pServices->m_strategy.QueryStrategies();
						safeThis->m_pServices->m_strategy.QueryRuntime();
					}
				}
			},
				Qt::QueuedConnection);
		}
	});
	m_nQueryToken = service.AddQueryHandler(
		[safeThis](const CStrategyService::_TyStrategyList& strategies,
			const std::string& strError)
	{
		if (!safeThis.isNull())
		{
			QMetaObject::invokeMethod(
				safeThis.data(),
				[safeThis]()
			{
				if (!safeThis.isNull())
				{
					safeThis->RefreshSnapshot();
				}
			},
				Qt::QueuedConnection);
		}
	});
	m_nRuntimeToken = service.AddRuntimeHandler(
		[safeThis](const CStrategyService::_TyRuntimeMap& runtimes,
			const std::string& strError)
	{
		if (!safeThis.isNull())
		{
			QMetaObject::invokeMethod(
				safeThis.data(),
				[safeThis]()
			{
				if (!safeThis.isNull())
				{
					safeThis->RefreshSnapshot();
				}
			},
				Qt::QueuedConnection);
		}
	});
	m_nOperationToken = service.AddOperationHandler(
		[safeThis](const CStrategyService::COperationResult& result)
	{
		if (!safeThis.isNull())
		{
			QMetaObject::invokeMethod(
				safeThis.data(),
				[safeThis, result]()
			{
				if (!safeThis.isNull())
				{
					safeThis->HandleOperation(result);
				}
			},
				Qt::QueuedConnection);
		}
	});
	connect(m_ui->newButton, &QPushButton::clicked, this,
		[this]()
	{
		EditStrategy(true);
	});
	connect(m_ui->modifyButton, &QPushButton::clicked, this,
		[this]()
	{
		EditStrategy(false);
	});
	connect(m_ui->deleteButton, &QPushButton::clicked, this,
		&CViewStrategySettings::DeleteStrategy);
	connect(m_ui->startButton, &QPushButton::clicked, this,
		[this]()
	{
		ControlStrategy(_TyRequest::STRATEGY_START);
	});
	connect(m_ui->pauseButton, &QPushButton::clicked, this,
		[this]()
	{
		ControlStrategy(_TyRequest::STRATEGY_PAUSE);
	});
	connect(m_ui->stopButton, &QPushButton::clicked, this,
		[this]()
	{
		ControlStrategy(_TyRequest::STRATEGY_STOP);
	});
	QTimer* timer = new QTimer(this);
	connect(timer, &QTimer::timeout, this, [this]()
	{
		RefreshConnection();
		if (m_pServices->m_strategy.IsAuthenticated() &&
			m_ui->instancesPage->isVisible() && (0 == (++m_refreshTicks % 2)))
		{
			m_pServices->m_strategy.QueryRuntime();
			if (!m_pServices->m_strategy.IsCacheValid())
			{
				m_pServices->m_strategy.QueryStrategies();
			}
		}
	});
	timer->start(1000);
	RefreshConnection();
	RefreshSnapshot();
}

CViewStrategySettings::~CViewStrategySettings()
{
	if (nullptr == m_pServices)
	{
		return;
	}
	m_pServices->m_account.Unsubscribe(m_nAccountToken);
	m_pServices->m_strategy.RemoveQueryHandler(m_nQueryToken);
	m_pServices->m_strategy.RemoveRuntimeHandler(m_nRuntimeToken);
	m_pServices->m_strategy.RemoveOperationHandler(m_nOperationToken);
}

int CViewStrategySettings::SelectedStrategyRow() const
{
	if (!m_pInstances->currentIndex().isValid())
	{
		return -1;
	}
	_TyDataRowId id = m_pInstances->SelectedRowId();
	for (std::size_t row = 0; row < m_strategies.size(); ++row)
	{
		if (id == m_strategies[row].strategy_id())
		{
			return static_cast<int>(row);
		}
	}
	return -1;
}

void CViewStrategySettings::RefreshFilter()
{
	m_instanceFilter->SetFilter(m_pSearch->text().trimmed(), 0 == m_pStatus->currentIndex() ? QString() : m_pStatus->currentText());
	m_pInstances->Update();
	int count = m_pInstances->ResultCount();
	m_ui->resultCount->setText(count == m_strategies.size() ? QString("  共 %1 条").arg(count) : QString("  共 %1 条 / 总计 %2 条").arg(count).arg(m_strategies.size()));
	RefreshDetails();
}

void CViewStrategySettings::RefreshDetails()
{
	int nRow = SelectedStrategyRow();
	if ((0 > nRow) || (m_strategies.size() <= static_cast<std::size_t>(nRow)))
	{
		m_panel.Update("请选择策略实例", {}, {}, {}, {});
		RefreshConnection();
		return;
	}
	const request::StrategyInfo& info = m_strategies[nRow];
	m_selectedStrategyId = info.strategy_id();
	QString broker = "--", accountName = "--";
	QString site = QString::fromStdString(info.site()).trimmed();
	for (const auto& account : m_pServices->m_account.GetAccounts())
	{
		if (AccountIndex(account) == AccountIndex(info))
		{
			broker = QString::fromStdString(account.broker_name());
			accountName = QString::fromStdString(account.name());
			if (site.isEmpty())
			{
				site = QString::fromStdString(account.site());
			}
			break;
		}
	}
	strategy::CStrategyDetailPanel::_TyRows accountRows = { { "交易账户", QString::fromStdString(info.account()) }, { "站点", site }, { "交易券商", broker }, { "账户名称", accountName } };
	strategy::CStrategyDetailPanel::_TyRows symbols, parameters;
	QSet<QString> seen;
	static QHash<QString, QString> exchanges = { { "SSE", "上交所" }, { "SZSE", "深交所" }, { "BSE", "北交所" }, { "HKEX", "港交所" } };
	for (const auto& sub : info.subscriptions())
	{
		QString code = QString::fromStdString(sub.security() + "." + sub.exchange());
		if (!seen.contains(code))
		{
			seen.insert(code);
			QString market = QString::fromStdString(sub.exchange());
			symbols.append({ code, m_security_names.value(code, "--"), exchanges.value(market, market) });
		}
	}
	static QList<QPair<QString, QString>> descriptions = { { "buy_mode", "买入方式" }, { "buy_value", "买入数量" }, { "sell_mode", "卖出方式" }, { "sell_value", "卖出数量" }, { "short_window", "短期均线周期" }, { "long_window", "长期均线周期" }, { "ma_type", "均线算法" }, { "bar_period", "K 线周期" }, { "take_profit_enabled", "启用止盈" }, { "take_profit_mode", "止盈模式" }, { "take_profit_value", "止盈阈值" }, { "stop_loss_enabled", "启用止损" }, { "stop_loss_mode", "止损模式" }, { "stop_loss_value", "止损阈值" }, { "activation_mode", "激活方式" }, { "activation_value", "激活阈值" }, { "drawdown_mode", "回撤方式" }, { "drawdown_value", "回撤阈值" }, { "trigger_price", "触发价格" }, { "direction", "突破方向" }, { "action", "交易方向" }, { "auto_rearm", "自动重新布防" } };
	QMap<QString, QString> values;
	for (const auto& [key, value] : info.parameters())
	{
		values.insert(QString::fromStdString(key), QString::fromStdString(value));
	}
	QString buy = values.value("buy_mode"), sell = values.value("sell_mode");
	for (const auto& [key, description] : descriptions)
	{
		if (!values.contains(key))
		{
			continue;
		}
		QString text = description;
		if ("buy_value" == key)
		{
			text = "amount" == buy ? "买入金额" : "funds_ratio" == buy ? "资金比例 (%)"
																	   : "买入数量";
		}
		if ("buy_mode" == key)
		{
			text = "amount" == buy ? "按金额买入" : "funds_ratio" == buy ? "按资金比例买入"
																		 : "按数量买入";
		}
		if ("sell_value" == key && "position_ratio" == sell)
		{
			text = "持仓比例 (%)";
		}
		parameters.append({ key, values.take(key), text });
	}
	for (auto mIter = values.cbegin(); mIter != values.cend(); ++mIter)
	{
		parameters.append({ mIter.key(), mIter.value(), "--" });
	}
	m_panel.Update(QString::fromStdString(info.strategy_name()), m_pInstances->currentIndex().siblingAtColumn(5).data().toString(), accountRows, symbols, parameters);
	RefreshConnection();
}

void CViewStrategySettings::RefreshSnapshot()
{
	std::string configError;
	std::string runtimeError;
	m_snapshotGeneration = m_pServices->m_strategy.GetSnapshot(m_strategies, m_runtimes, configError, runtimeError);
	m_bConfigStale = !configError.empty();
	m_bRuntimeStale = !runtimeError.empty();
	m_ui->strategyCountValue->setToolTip(m_bConfigStale ? "配置已过期：" + QString::fromStdString(configError) : "服务器配置");
	m_ui->runningCountValue->setToolTip(m_bRuntimeStale ? "运行状态已过期：" + QString::fromStdString(runtimeError) : "服务器运行快照");
	RefreshRows();
}

void CViewStrategySettings::RefreshRows()
{
	std::vector<CTableRow> rows;
	m_instanceFilter->m_symbols.clear();
	if (!m_strategies.empty() && m_security_names.isEmpty())
	{
		for (const auto& security : m_pServices->m_hq.GetSecurities())
		{
			m_security_names.insert(QString::fromStdString(security.m_strCode + "." + GetMarketString(security.m_hq)), QString::fromStdString(security.m_strName));
		}
	}
	int selectedRow = -1;
	int runningCount = 0;
	std::vector<request::TradeAccountRecord> accounts =
		m_pServices->m_account.GetAccounts();
	for (std::size_t index = 0; index < m_strategies.size(); ++index)
	{
		const request::StrategyInfo& strategy = m_strategies[index];
		const auto mIter = m_runtimes.find(strategy.strategy_id());
		const CStrategyService::CRuntimeSnapshot* snapshot =
			m_runtimes.end() == mIter ? nullptr : &mIter->second;
		if (strategy.enabled() && !m_bRuntimeStale && (nullptr != snapshot) &&
			(3 == snapshot->m_state))
		{
			++runningCount;
		}
		QStringList securities;
		for (const auto& subscription : strategy.subscriptions())
		{
			securities.append(QString::fromStdString(subscription.security() + "." +
													 subscription.exchange()));
		}
		securities.removeDuplicates();
		QString accountName = "--";
		for (const auto& account : accounts)
		{
			if (AccountIndex(account) == AccountIndex(strategy))
			{
				accountName = QString::fromStdString(account.broker_name());
				break;
			}
		}
		QString search = securities.join(" ");
		for (const QString& symbol : securities)
		{
			search += " " + m_security_names.value(symbol);
		}
		m_instanceFilter->m_symbols.insert(strategy.strategy_id(), search);
		rows.push_back({ strategy.strategy_id(), { strategy.strategy_name(), strategy.strategy_type(), accountName.toStdString(), strategy.account(), static_cast<std::int64_t>(securities.size()), RuntimeStatus(strategy.enabled(), snapshot, m_bRuntimeStale).toStdString() } });
		if (m_selectedStrategyId == strategy.strategy_id())
		{
			selectedRow = static_cast<int>(index);
		}
	}
	PublishTable(m_instanceTable, *m_pInstances, rows);
	m_ui->strategyCountValue->setText(QString::number(m_strategies.size()));
	m_ui->runningCountValue->setText((m_bRuntimeStale || m_bConfigStale)
										 ? "--"
										 : QString::number(runningCount));
	RefreshFilter();
	if ((0 > selectedRow || !m_pInstances->SelectRowId(m_strategies[selectedRow].strategy_id())) && 0 < m_pInstances->ResultCount())
	{
		m_pInstances->selectRow(0);
	}
	RefreshDetails();
}

void CViewStrategySettings::RefreshConnection()
{
	bool bConnected = m_pServices->m_strategy.IsAuthenticated();
	if (bConnected && !m_bWasConnected)
	{
		m_pServices->m_strategy.QueryStrategies();
		if (m_ui->instancesPage->isVisible())
		{
			m_pServices->m_strategy.QueryRuntime();
			if (!m_pServices->m_strategy.IsCacheValid())
			{
				m_pServices->m_strategy.QueryStrategies();
			}
		}
	}
	if (!bConnected && m_bWasConnected)
	{
		m_bWasConnected = false;
		m_bConfigStale = true;
		m_bRuntimeStale = true;
		m_pendingOperations.clear();
		m_ui->strategyCountValue->setToolTip("连接中断，配置已过期");
		m_ui->runningCountValue->setToolTip("连接中断，运行状态已过期");
		RefreshRows();
	}
	m_bWasConnected = bConnected;
	bool bSnapshotChanged = m_snapshotGeneration != m_pServices->m_strategy.GetGeneration();
	m_bConfigStale = m_bConfigStale || bSnapshotChanged || !m_pServices->m_strategy.IsCacheValid();
	m_bRuntimeStale = m_bRuntimeStale || bSnapshotChanged || !m_pServices->m_strategy.IsRuntimeValid();
	bool bIdle = m_pendingOperations.empty() && !m_bConfigStale && !m_bRuntimeStale;
	m_ui->newButton->setEnabled(bConnected && bIdle);
	int nRow = SelectedStrategyRow();
	bool bSelected = (0 <= nRow) &&
					 (m_strategies.size() > static_cast<std::size_t>(nRow));
	m_ui->modifyButton->setEnabled(bConnected && bIdle && bSelected &&
								   !m_bConfigStale && m_pServices->m_strategy.CanModifyStrategy(m_strategies[nRow].strategy_id()));
	m_ui->deleteButton->setEnabled(bConnected && bIdle && bSelected &&
								   !m_bConfigStale);
	m_ui->startButton->setEnabled(false);
	m_ui->pauseButton->setEnabled(false);
	m_ui->stopButton->setEnabled(false);
	if (!bConnected)
	{
		m_panel.Dashboard(0, {}, m_security_names);
		m_ui->runtimeLabel->setText("连接不可用，等待登录或重连");
		return;
	}
	if (!bSelected)
	{
		m_panel.Dashboard(0, {}, m_security_names);
		m_ui->runtimeLabel->setText("请选择策略实例");
		return;
	}
	const request::StrategyInfo& strategy = m_strategies[nRow];
	const auto mIter = m_runtimes.find(strategy.strategy_id());
	const CStrategyService::CRuntimeSnapshot* snapshot =
		m_runtimes.end() == mIter ? nullptr : &mIter->second;
	QString status = RuntimeStatus(strategy.enabled(), snapshot, m_bRuntimeStale);
	QString runtimeText = status;
	QJsonObject dashboard;
	if ((nullptr != snapshot) && !m_bRuntimeStale)
	{
		runtimeText += QString("\n行情%1 · 待处理事件 %2 · 活跃委托 %3")
						   .arg(snapshot->m_marketAvailable ? "可用" : "不可用")
						   .arg(snapshot->m_queueLength)
						   .arg(snapshot->m_activeOrders);
		runtimeText += "\n业务状态：" + QString::fromStdString(
											snapshot->m_businessState);
		QJsonObject details =
			QJsonDocument::fromJson(
				QByteArray::fromStdString(snapshot->m_detailsJson))
				.object();
		if (!m_bConfigStale)
		{
			dashboard = details.value("dashboard").toObject();
		}
		QJsonObject securities = details.value("securities").toObject();
		for (auto iter = securities.constBegin(); iter != securities.constEnd(); ++iter)
		{
			QJsonObject status = iter.value().toObject();
			QJsonObject securityDetails = status.value("details").toObject();
			runtimeText += QString("\n%1 · %2 · %3").arg(iter.key(), status.value("phase").toString(), securityDetails.value("reason").toString());
			if (0 < securityDetails.value("client_order_id").toInteger())
			{
				runtimeText += QString(" · #%1").arg(securityDetails.value("client_order_id").toInteger());
			}
		}
		QString reason = details.value("reason").toString();
		if (!reason.isEmpty())
		{
			runtimeText += "\n" + reason;
		}
		if (details.value("target_quantity").toDouble(-1) >= 0)
		{
			runtimeText +=
				QString("\n退出目标 %1 · 已成交 %2")
					.arg(details.value("target_quantity").toDouble())
					.arg(details.value("filled_quantity").toDouble());
		}
		if (details.value("highest_price_6").toDouble() > 0)
		{
			runtimeText +=
				QString("\n跟踪最高价 %1")
					.arg(details.value("highest_price_6").toDouble() /
							 1000000.0,
						0, 'f', 4);
		}
		if (!snapshot->m_lastError.empty())
		{
			runtimeText += "\n最近错误：" +
						   QString::fromStdString(snapshot->m_lastError);
		}
	}
	m_panel.Dashboard(strategy.strategy_id(), dashboard, m_security_names);
	m_ui->runtimeLabel->setText(runtimeText);
	if (!bIdle || m_bRuntimeStale || !strategy.enabled() ||
		(nullptr == snapshot))
	{
		return;
	}
	m_ui->startButton->setEnabled((1 == snapshot->m_state) ||
								  (5 == snapshot->m_state) ||
								  (7 == snapshot->m_state));
	m_ui->pauseButton->setEnabled(3 == snapshot->m_state);
	m_ui->stopButton->setEnabled(
		(2 == snapshot->m_state) || (3 == snapshot->m_state) ||
		(4 == snapshot->m_state) || (5 == snapshot->m_state) ||
		(6 == snapshot->m_state) || (8 == snapshot->m_state));
}

void CViewStrategySettings::OpenDraft(const request::ai::StrategyDraft& draft)
{
	strategy::_TyParameters parameters(draft.parameters().begin(), draft.parameters().end());
	strategy::CSettings settings;
	std::string error;
	if ((6 != draft.security().code().size()) ||
		(std::string::npos != draft.security().code().find_first_not_of("0123456789")) ||
		(("SSE" != draft.security().exchange()) && ("SZSE" != draft.security().exchange())) ||
		!strategy::CSettings::Read(draft.strategy_type(), parameters, settings, error))
	{
		CMessageDialog::Show(this, error.empty() ? tr("策略草稿包含无效的证券或策略类型。") : QString::fromStdString(error), "无效策略草稿");
		return;
	}

	request::StrategyInfo strategy;
	strategy.set_strategy_type(draft.strategy_type());
	const char* name = draft.strategy_type() == "price_breakout" ? "价格突破" : draft.strategy_type() == "trailing_take_profit" ? "移动止盈"
																			: draft.strategy_type() == "take_profit_stop_loss"	? "止盈止损"
																																: "双均线";
	strategy.set_strategy_name(draft.security().code() + " " + name);
	strategy.mutable_parameters()->insert(draft.parameters().begin(), draft.parameters().end());
	request::StrategySubscription* pQuote = strategy.add_subscriptions();
	pQuote->set_security(draft.security().code());
	pQuote->set_exchange(draft.security().exchange());
	pQuote->set_channel("quote");
	EditStrategy(true, &strategy);
}

void CViewStrategySettings::EditStrategy(bool bNew, const request::StrategyInfo* draft)
{
	if (!m_pServices->m_strategy.IsAuthenticated())
	{
		return;
	}
	std::uint64_t generation = m_pServices->m_strategy.GetGeneration();
	CStrategyEditDialog dialog(*m_pServices, this);
	if (nullptr != draft)
	{
		dialog.SetDraft(*draft);
	}
	if (!bNew)
	{
		int nRow = SelectedStrategyRow();
		if ((0 > nRow) || (m_strategies.size() <= static_cast<std::size_t>(nRow)))
		{
			return;
		}
		if (!m_pServices->m_strategy.CanModifyStrategy(m_strategies[nRow].strategy_id()))
		{
			CMessageDialog::Show(this, "请先停止策略、处理活跃委托，并等待状态刷新", "无法修改");
			return;
		}
		dialog.SetStrategy(m_strategies[nRow]);
		const auto mIter = m_runtimes.find(m_strategies[nRow].strategy_id());
		dialog.SetAccountLocked(
			(m_runtimes.end() != mIter) &&
			((2 == mIter->second.m_state) || (3 == mIter->second.m_state) ||
				(4 == mIter->second.m_state) || (6 == mIter->second.m_state)));
	}
	if (QDialog::Accepted != dialog.exec())
	{
		return;
	}
	if (!m_pServices->m_strategy.IsAuthenticated() || (generation != m_pServices->m_strategy.GetGeneration()))
	{
		CMessageDialog::Show(this, "连接或配置已变化，请刷新后重新编辑", "配置已变化");
		return;
	}
	request::StrategyInfo strategy = dialog.GetStrategy();
	std::uint64_t requestId =
		bNew ? m_pServices->m_strategy.AddStrategy(strategy)
			 : m_pServices->m_strategy.ModifyStrategy(strategy);
	if (0 == requestId)
	{
		CMessageDialog::Show(this, "请检查连接及策略配置", "请求未发送");
	}
	else
	{
		m_pendingOperations.emplace(requestId, bNew ? "新建" : "修改");
		m_ui->strategyCountValue->setToolTip("配置请求已发送，等待服务器确认");
		RefreshConnection();
	}
}

void CViewStrategySettings::DeleteStrategy()
{
	int row = SelectedStrategyRow();
	if (!m_pServices->m_strategy.IsAuthenticated() || (0 > row) ||
		(m_strategies.size() <= static_cast<std::size_t>(row)))
	{
		return;
	}
	request::StrategyInfo strategy = m_strategies[row];
	std::uint64_t generation = m_pServices->m_strategy.GetGeneration();
	if (!CMessageDialog::Show(this, "确定删除策略“" + QString::fromStdString(strategy.strategy_name()) + "”？", "删除策略", CMessageDialog::Mode::Confirm))
	{
		return;
	}
	request::StrategyInfo current;
	if (!m_pServices->m_strategy.IsAuthenticated() || !m_pServices->m_strategy.IsCacheValid() || (generation != m_pServices->m_strategy.GetGeneration()) || !m_pServices->m_strategy.FindStrategy(strategy.strategy_id(), current))
	{
		CMessageDialog::Show(this, "策略配置已变化，请刷新后重试", "配置已变化");
		return;
	}
	std::uint64_t requestId = m_pServices->m_strategy.DeleteStrategy(strategy.strategy_id());
	if (0 == requestId)
	{
		CMessageDialog::Show(this, "请检查连接状态", "请求未发送");
		return;
	}
	m_pendingOperations.emplace(requestId, "删除");
	m_ui->strategyCountValue->setToolTip("删除请求已发送，等待服务器确认");
	RefreshConnection();
}

void CViewStrategySettings::ControlStrategy(_TyRequest type)
{
	int row = SelectedStrategyRow();
	if (!m_pServices->m_strategy.IsAuthenticated() || (0 > row) ||
		(m_strategies.size() <= static_cast<std::size_t>(row)))
	{
		return;
	}
	std::uint64_t requestId = m_pServices->m_strategy.ControlStrategy(
		type, m_strategies[row].strategy_id());
	if (0 == requestId)
	{
		CMessageDialog::Show(this, "请检查连接和策略状态", "请求未发送");
		return;
	}
	m_pendingOperations.emplace(
		requestId,
		(_TyRequest::STRATEGY_START == type)
			? "启动"
			: ((_TyRequest::STRATEGY_PAUSE == type) ? "暂停" : "停止"));
	m_ui->strategyCountValue->setToolTip("运行控制请求已发送，等待服务器确认");
	RefreshConnection();
}

void CViewStrategySettings::HandleOperation(
	const CStrategyService::COperationResult& result)
{
	const auto mIter = m_pendingOperations.find(result.m_requestId);
	if (m_pendingOperations.end() == mIter)
	{
		return;
	}
	QString action = mIter->second;
	m_pendingOperations.erase(mIter);
	if (result.m_success)
	{
		m_ui->strategyCountValue->setToolTip(action + "已确认，等待配置及运行状态刷新");
	}
	else
	{
		QString error = QString::fromStdString(result.m_error);
		m_ui->strategyCountValue->setToolTip(action + "失败：" + error);
		CMessageDialog::Show(this, error, action + "失败");
	}
	RefreshConnection();
}
