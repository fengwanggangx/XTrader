#pragma once

#include "../request/ai.pb.h"
#include "../service/ai/CAIService.h"
#include "../service/account/CAccountService.h"
#include <QComboBox>
#include <QSignalBlocker>

#include <QDateTime>
#include <QHBoxLayout>
#include <QPointer>
#include <QLabel>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableWidget>
#include <QHeaderView>
#include <QVBoxLayout>
#include <QWidget>
#include <functional>
#include <utility>

class CViewAI final : public QWidget
{
public:
	using _TyStockHandler = std::function<bool(const request::ai::Security&)>;
	using _TyOpenDraftHandler = std::function<void(const request::ai::StrategyDraft&)>;

	explicit CViewAI(QWidget* pParent = nullptr) : QWidget(pParent)
	{
		QHBoxLayout* pLayout = new QHBoxLayout(this);
		QWidget* pConversation = new QWidget(this);
		QVBoxLayout* pConversationLayout = new QVBoxLayout(pConversation);
		QHBoxLayout* pHeader = new QHBoxLayout;
		pHeader->addWidget(new QLabel(tr("AI 助手"), pConversation));
		pHeader->addStretch();
		m_accounts = new QComboBox(pConversation);
		m_accounts->setToolTip(tr("选择持仓分析使用的交易账户"));
		m_accounts->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
		m_accounts->setMinimumContentsLength(11);
		m_accounts->setVisible(false);
		pHeader->addWidget(m_accounts);
		connect(m_accounts, &QComboBox::currentIndexChanged, this, [this](int)
		{
			ClearConversation();
		});
		QPushButton* pReset = new QPushButton(tr("新建对话"), pConversation);
		pHeader->addWidget(pReset);
		pConversationLayout->addLayout(pHeader);
		m_return_screen = new QPushButton(tr("返回选股结果"), pConversation);
		m_return_screen->hide();
		pConversationLayout->addWidget(m_return_screen);

		m_history = new QPlainTextEdit(pConversation);
		m_history->setObjectName("aiHistory");
		m_history->setReadOnly(true);
		pConversationLayout->addWidget(m_history, 1);

		QFrame* composer = new QFrame(pConversation);
		composer->setObjectName("aiComposer");
		composer->setFixedHeight(98);
		QVBoxLayout* layout = new QVBoxLayout(composer);
		layout->setContentsMargins(8, 8, 8, 8);
		layout->setSpacing(2);
		m_input = new QPlainTextEdit(composer);
		m_input->setObjectName("aiInput");
		m_input->setTabChangesFocus(true);
		m_input->installEventFilter(this);
		layout->addWidget(m_input, 1);
		m_send = new QPushButton(composer);
		m_send->setObjectName("aiSend");
		m_send->setFixedSize(28, 28);
		m_send->setIconSize(QSize(16, 16));
		m_send->setCursor(Qt::PointingHandCursor);
		layout->addWidget(m_send, 0, Qt::AlignRight);
		pConversationLayout->addWidget(composer);
		connect(m_input, &QPlainTextEdit::textChanged, this, &CViewAI::UpdateSendButton);
		UpdateComposer();

		m_results = new QStackedWidget(this);
		QLabel* pEmpty = new QLabel(tr("暂无结果"), m_results);
		pEmpty->setAlignment(Qt::AlignCenter);
		m_results->addWidget(pEmpty);
		m_quote = new QLabel(m_results);
		m_quote->setAlignment(Qt::AlignTop | Qt::AlignLeft);
		m_quote->setTextFormat(Qt::PlainText);
		m_quote->setMargin(16);
		m_results->addWidget(m_quote);

		QWidget* pDraftPage = new QWidget(m_results);
		QVBoxLayout* pDraftLayout = new QVBoxLayout(pDraftPage);
		m_draft_preview = new QLabel(pDraftPage);
		m_draft_preview->setTextFormat(Qt::PlainText);
		m_draft_preview->setAlignment(Qt::AlignTop | Qt::AlignLeft);
		m_draft_preview->setWordWrap(true);
		pDraftLayout->addWidget(m_draft_preview, 1);
		QPushButton* pOpenDraft = new QPushButton(tr("打开策略编辑器"), pDraftPage);
		pDraftLayout->addWidget(pOpenDraft);
		m_results->addWidget(pDraftPage);
		connect(pOpenDraft, &QPushButton::clicked, this, [this]()
		{
			if (m_connected && m_open_draft)
			{
				m_open_draft(m_draft);
			}
		});
		QWidget* pScreenPage = new QWidget(m_results);
		QVBoxLayout* pScreenLayout = new QVBoxLayout(pScreenPage);
		m_screen_info = new QLabel(pScreenPage);
		m_screen_info->setTextFormat(Qt::PlainText);
		m_screen_info->setWordWrap(true);
		pScreenLayout->addWidget(m_screen_info);
		m_screen_table = new QTableWidget(pScreenPage);
		m_screen_table->setColumnCount(4);
		m_screen_table->setHorizontalHeaderLabels({ tr("代码"), tr("名称"), tr("涨跌幅"), tr("累计量 / 五日均量") });
		m_screen_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
		m_screen_table->setSelectionBehavior(QAbstractItemView::SelectRows);
		m_screen_table->setSelectionMode(QAbstractItemView::SingleSelection);
		m_screen_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
		pScreenLayout->addWidget(m_screen_table, 1);
		QHBoxLayout* pScreenActions = new QHBoxLayout;
		QPushButton* pOpenQuote = new QPushButton(tr("查看行情"), pScreenPage);
		QPushButton* pWatchlist = new QPushButton(tr("加入自选"), pScreenPage);
		pOpenQuote->setEnabled(false);
		pWatchlist->setEnabled(false);
		pScreenActions->addWidget(pOpenQuote);
		pScreenActions->addWidget(pWatchlist);
		pScreenLayout->addLayout(pScreenActions);
		m_results->addWidget(pScreenPage);
		connect(m_return_screen, &QPushButton::clicked, this, [this, pScreenPage]()
		{
			m_results->setCurrentWidget(pScreenPage);
		});
		connect(m_results, &QStackedWidget::currentChanged, this, [this, pScreenPage](int)
		{
			m_return_screen->setVisible(m_screen.rows_size() > 0 && m_results->currentWidget() != pScreenPage);
		});
		connect(m_screen_table, &QTableWidget::itemSelectionChanged, this, [this, pOpenQuote, pWatchlist]()
		{
			bool selected = !m_screen_table->selectedItems().isEmpty();
			pOpenQuote->setEnabled(selected);
			pWatchlist->setEnabled(selected);
		});
		connect(pOpenQuote, &QPushButton::clicked, this, [this]()
		{
			ApplyStockAction(m_open_stock);
		});
		connect(pWatchlist, &QPushButton::clicked, this, [this]()
		{
			if (ApplyStockAction(m_add_stock))
			{
				m_history->appendPlainText(tr("已发送加入自选请求。"));
			}
		});

		QWidget* pPositionPage = new QWidget(m_results);
		QVBoxLayout* pPositionLayout = new QVBoxLayout(pPositionPage);
		m_position_info = new QLabel(pPositionPage);
		m_position_info->setTextFormat(Qt::PlainText);
		m_position_info->setWordWrap(true);
		pPositionLayout->addWidget(m_position_info);
		m_position_table = new QTableWidget(pPositionPage);
		m_position_table->setColumnCount(5);
		m_position_table->setHorizontalHeaderLabels({ tr("证券"), tr("持仓数量"), tr("市值（元）"), tr("市值占比"), tr("浮动盈亏（元）") });
		m_position_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
		m_position_table->setSelectionBehavior(QAbstractItemView::SelectRows);
		m_position_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
		pPositionLayout->addWidget(m_position_table, 1);
		m_results->addWidget(pPositionPage);

		pLayout->addWidget(pConversation, 43);
		pLayout->addWidget(m_results, 57);

		connect(pReset, &QPushButton::clicked, this, [this]()
		{
			ClearConversation();
		});
		connect(m_send, &QPushButton::clicked, this, [this]()
		{
			if (!m_pending)
			{
				Send();
				return;
			}
			m_service->CancelPending();
			m_pending = false;
			m_history->appendPlainText(tr("已取消本次请求。"));
			UpdateComposer();
		});
	}

	~CViewAI() override
	{
		if (nullptr != m_account_service)
		{
			m_account_service->Unsubscribe(m_account_token);
		}
	}

	void Initialize(CAIService* pService, CAccountService& accounts, _TyOpenDraftHandler&& handler, _TyStockHandler&& openStock, _TyStockHandler&& addStock)
	{
		m_service = pService;
		m_open_draft = std::move(handler);
		m_open_stock = std::move(openStock);
		m_add_stock = std::move(addStock);
		if (nullptr == m_service)
		{
			return;
		}

		QPointer<CViewAI> view(this);
		m_account_service = &accounts;
		m_account_token = accounts.Subscribe([view](const CAccountService::CResult&)
		{
			if (!view.isNull())
			{
				QMetaObject::invokeMethod(view.data(), [view]()
				{
					if (!view.isNull())
					{
						view->RefreshAccounts();
					}
				}, Qt::QueuedConnection);
			}
		});
		m_service->SetReplyHandler([view](const request::ai::ChatResponse& response)
		{
			if (!view.isNull())
			{
				view->ShowResponse(response);
			}
		});
	}

	void SetConnected(bool connected)
	{
		bool newlyConnected = connected && !m_connected;
		m_connected = connected && (nullptr != m_service);
		if (newlyConnected && (nullptr != m_account_service))
		{
			m_account_service->Send(_TyRequest::TRADE_ACCOUNT_LIST_QUERY);
		}
		if (!m_connected)
		{
			ClearConversation();
		}
		RefreshAccounts();
		UpdateComposer();
	}

private:
	void RefreshAccounts()
	{
		QString previous = m_accounts->currentData().toString();
		QSignalBlocker block(m_accounts);
		m_accounts->clear();
		m_accounts->addItem(tr("选择交易账户"));
		if (m_connected && (nullptr != m_account_service))
		{
			for (const auto& record : m_account_service->GetAccounts())
			{
				if (request::ACCOUNT_CONNECTED != record.state())
				{
					continue;
				}
				QString suffix = QString::fromStdString(record.account());
				suffix = 4 < suffix.size() ? QStringLiteral("****") + suffix.right(4) : QStringLiteral("****");
				QString broker = QString::fromStdString(record.broker_name());
				if (broker.isEmpty())
				{
					broker = tr("券商 %1").arg(record.broker_id());
				}
				m_accounts->addItem(tr("%1 %2").arg(broker, suffix),
					QString::fromStdString(EncodeAccount(AccountIndex(record))));
			}
		}
		int selection = previous.isEmpty() ? -1 : m_accounts->findData(previous);
		m_accounts->setCurrentIndex(0 < selection ? selection : (2 == m_accounts->count() ? 1 : 0));
		m_accounts->setVisible(1 < m_accounts->count());
		if (!previous.isEmpty() && 0 > selection)
		{
			ClearConversation();
		}
	}

	bool eventFilter(QObject* object, QEvent* event) override
	{
		if (object == m_input && QEvent::KeyPress == event->type())
		{
			QKeyEvent* key = static_cast<QKeyEvent*>(event);
			if ((Qt::Key_Return == key->key() || Qt::Key_Enter == key->key()) && !key->modifiers().testFlag(Qt::ShiftModifier))
			{
				Send();
				return true;
			}
		}
		return QWidget::eventFilter(object, event);
	}

	static QIcon ComposerIcon(const QString& path, bool arrow)
	{
		QPixmap image(32, 32);
		image.fill(Qt::transparent);
		QPainter painter(&image);
		if (arrow)
		{
			// 只取 SVG 中心的箭头，圆形背景由按钮绘制。
			QPainterPath clip;
			clip.addEllipse(QRectF(0, 0, 32, 32));
			painter.setClipPath(clip);
		}
		int size = arrow ? 54 : 32;
		int offset = (32 - size) / 2;
		painter.drawPixmap(offset, offset, QIcon(path).pixmap(size, size));
		painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
		painter.fillRect(image.rect(), Qt::white);
		painter.end();
		image.setDevicePixelRatio(2);
		QIcon icon(image);
		icon.addPixmap(image, QIcon::Disabled);
		return icon;
	}

	void UpdateSendButton()
	{
		static const QIcon idle = ComposerIcon(":/navigation/ai-trade-white.png", false);
		static const QIcon send = ComposerIcon(":/ai/circle-arrow-up.svg", true);
		bool hasText = !m_input->toPlainText().trimmed().isEmpty();
		m_send->setEnabled(m_connected && (m_pending || hasText));
		m_send->setIcon(m_pending ? QIcon() : (hasText ? send : idle));
		m_send->setText(m_pending ? "■" : "");
		m_send->setAccessibleName(m_pending ? tr("取消") : tr("发送"));
		m_send->setToolTip(m_pending ? tr("取消") : tr("发送 (Enter)，换行 (Shift+Enter)"));
	}

	void Send()
	{
		QString text = m_input->toPlainText().trimmed();
		if (!m_connected || m_pending || text.isEmpty())
		{
			return;
		}
		_TyAccountIndex account;
		DecodeAccount(m_accounts->currentData().toString().toStdString(), account);
		if (!m_service->Send(text.toUtf8().toStdString(), account))
		{
			m_history->appendPlainText(tr("发送失败，请检查连接或缩短输入。"));
			return;
		}
		m_history->appendPlainText(tr("你：%1").arg(text));
		m_input->clear();
		m_pending = true;
		UpdateComposer();
	}

	void ClearConversation()
	{
		if (nullptr != m_service)
		{
			m_service->Reset();
		}
		m_pending = false;
		m_history->clear();
		m_input->clear();
		m_quote->clear();
		m_draft.Clear();
		m_screen.Clear();
		m_return_screen->hide();
		m_screen_table->setRowCount(0);
		m_position_table->setRowCount(0);
		m_position_info->clear();
		m_draft_preview->clear();
		m_results->setCurrentIndex(0);
		UpdateComposer();
	}

	void UpdateComposer()
	{
		bool enabled = m_connected && !m_pending;
		m_input->setEnabled(enabled);
		UpdateSendButton();
		m_input->setPlaceholderText(!m_connected ? tr("交易服务未连接") : (m_pending ? tr("正在处理…") : tr("输入问题，例如：贵州茅台现在多少钱？")));
	}

	void ShowResponse(const request::ai::ChatResponse& response)
	{
		m_pending = false;
		UpdateComposer();
		m_history->appendPlainText(tr("助手：%1").arg(QString::fromStdString(response.reply())));
		const request::ai::Result& result = response.result();
		if (result.has_position_summary())
		{
			ShowPositions(result);
			return;
		}
		if (result.has_stock_list())
		{
			ShowScreen(result);
			return;
		}
		if (result.has_strategy_draft())
		{
			ShowDraft(result.strategy_draft());
			return;
		}
		if (!result.has_quote_detail())
		{
			return;
		}
		const request::ai::QuoteDetail& quote = result.quote_detail();
		const request::ai::Security& security = quote.quote().security();
		QString time = 0 < result.data_time_ms() ? QDateTime::fromMSecsSinceEpoch(result.data_time_ms()).toString("yyyy-MM-dd HH:mm:ss") : tr("暂无");
		QString symbol = tr("%1 %2").arg(QString::fromStdString(security.code()), QString::fromStdString(security.exchange()));
		if (!security.name().empty())
		{
			symbol.prepend(QString::fromStdString(security.name()) + ' ');
		}
		m_quote->setText(tr("行情详情 · HQMarket\n\n证券  %1\n最新价  %2\n涨跌幅  %3\n数据时间  %4")
				.arg(symbol,
					quote.has_last_price() ? QString::number(quote.last_price(), 'f', 2) : tr("暂无"),
					quote.quote().has_change_percent() ? QString::number(quote.quote().change_percent(), 'f', 2) + '%' : tr("暂无"),
					time));
		m_results->setCurrentWidget(m_quote);
	}

	void ShowPositions(const request::ai::Result& result)
	{
		const request::ai::PositionSummary& summary = result.position_summary();
		auto format = [this](bool known, double value)
		{
			return known ? QString::number(value, 'f', 2) : tr("暂无");
		};
		auto timeText = [this](std::int64_t time)
		{
			return 0 < time ? QDateTime::fromMSecsSinceEpoch(time).toString("yyyy-MM-dd HH:mm:ss") : tr("暂无");
		};
		QString details = tr("账户持仓 · HQMarket 估值\n账户 %1 · 持仓 %2 只 · 缺报价 %3 只\n市值 %4 元 · 浮动盈亏 %5 元\n持仓快照 %6 · 最早报价 %7")
							  .arg(QString::fromStdString(summary.account_label()))
							  .arg(summary.rows_size())
							  .arg(summary.unpriced_count())
							  .arg(format(summary.has_market_value(), summary.market_value()), format(summary.has_profit_loss(), summary.profit_loss()),
								  timeText(result.data_time_ms()), timeText(summary.oldest_quote_time_ms()));
		if (summary.has_market_value() && (0 < summary.market_value()))
		{
			double concentration = 0;
			for (int index = 0; (3 > index) && (summary.rows_size() > index); ++index)
			{
				concentration += summary.rows(index).weight_percent();
			}
			details += tr("\n前三大持仓占持仓总市值 %1%").arg(QString::number(concentration, 'f', 2));
		}
		m_position_info->setText(details);
		m_position_table->setRowCount(summary.rows_size());
		for (int row = 0; summary.rows_size() > row; ++row)
		{
			const request::ai::PositionRow& position = summary.rows(row);
			QString symbol = tr("%1 %2").arg(QString::fromStdString(position.security().code()), QString::fromStdString(position.security().exchange())).trimmed();
			m_position_table->setItem(row, 0, new QTableWidgetItem(symbol));
			m_position_table->setItem(row, 1, new QTableWidgetItem(QString::number(position.quantity())));
			m_position_table->setItem(row, 2, new QTableWidgetItem(format(position.has_market_value(), position.market_value())));
			m_position_table->setItem(row, 3, new QTableWidgetItem(position.has_weight_percent() ? format(true, position.weight_percent()) + '%' : tr("暂无")));
			m_position_table->setItem(row, 4, new QTableWidgetItem(format(position.has_profit_loss(), position.profit_loss())));
		}
		m_results->setCurrentWidget(m_position_table->parentWidget());
	}

	bool ApplyStockAction(const _TyStockHandler& handler)
	{
		int row = m_screen_table->currentRow();
		return m_connected && handler && !m_screen_table->selectedItems().isEmpty() &&
			   (0 <= row) && (m_screen.rows_size() > row) && handler(m_screen.rows(row).security());
	}

	void ShowScreen(const request::ai::Result& result)
	{
		m_screen = result.stock_list();
		const request::ai::ScreeningCriteria& criteria = m_screen.criteria();
		QString details = tr("沪深 A 股 · 突破过去 %1 个已完成交易日高点").arg(criteria.breakout_days());
		if (criteria.has_minimum_volume_ratio())
		{
			details += tr(" · 累计量至少为五日均量的 %1 倍").arg(criteria.minimum_volume_ratio());
		}
		if (criteria.exclude_st())
		{
			details += tr(" · 剔除 ST");
		}
		if (criteria.sort_by_volume_ratio())
		{
			details += tr(" · 按量比降序");
		}
		QString time = QDateTime::fromMSecsSinceEpoch(result.data_time_ms()).toString("yyyy-MM-dd HH:mm:ss");
		m_screen_info->setText(tr("HQMarket 快照 · 可按序号追问，例如：查第 1 只的行情\n%1\n命中 %2 · 显示 %3 · 数据不足 %4 / %5 · %6")
				.arg(details)
				.arg(m_screen.match_count())
				.arg(m_screen.rows_size())
				.arg(m_screen.missing_data_count())
				.arg(m_screen.universe_count())
				.arg(time));
		m_screen_table->clearSelection();
		m_screen_table->setRowCount(m_screen.rows_size());
		for (int row = 0; m_screen.rows_size() > row; ++row)
		{
			const request::ai::StockRow& stock = m_screen.rows(row);
			m_screen_table->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(stock.security().code())));
			m_screen_table->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(stock.security().name())));
			m_screen_table->setItem(row, 2, new QTableWidgetItem(stock.has_change_percent() ? QString::number(stock.change_percent(), 'f', 2) + '%' : tr("暂无")));
			m_screen_table->setItem(row, 3, new QTableWidgetItem(stock.has_volume_ratio() ? QString::number(stock.volume_ratio(), 'f', 2) : tr("暂无")));
		}
		m_results->setCurrentIndex(m_results->indexOf(m_screen_table->parentWidget()));
	}

	void ShowDraft(const request::ai::StrategyDraft& draft)
	{
		m_draft = draft;
		const auto& params = draft.parameters();
		auto value = [&params](const char* pKey)
		{
			const auto mIter = params.find(pKey);
			return params.end() == mIter ? QString() : QString::fromStdString(mIter->second);
		};
		QString sell = "quantity" == value("sell_mode") ? tr("卖出 %1 股").arg(value("sell_value")) : tr("卖出全部持仓");
		QString symbol = tr("%1 %2 %3").arg(QString::fromStdString(draft.security().name()), QString::fromStdString(draft.security().code()), QString::fromStdString(draft.security().exchange())).trimmed();
		auto threshold = [&value](const char* key, const char* mode)
		{
			return value(key) + (value(mode) == "percent" ? QStringLiteral("%") : tr(" 元"));
		};
		QString preview;
		if (draft.strategy_type() == "dual_ma_cross")
		{
			preview = tr("双均线策略草稿\n\n证券  %1\nK 线周期  %2\n均线算法  %3\n短期均线  %4\n长期均线  %5\n上穿时买入  %6 股\n下穿时  %7")
						  .arg(symbol, "1d" == value("bar_period") ? tr("日线") : tr("一分钟"),
							  "ema" == value("ma_type") ? tr("EMA") : tr("SMA"), value("short_window"),
							  value("long_window"), value("buy_value"), sell);
		}
		else if (draft.strategy_type() == "price_breakout")
		{
			preview = tr("价格突破草稿\n\n证券  %1\n触发条件  %2 %3 元\n触发后  %4").arg(symbol, value("direction") == "up" ? tr("向上突破") : tr("向下跌破"), value("trigger_price"), value("action") == "buy" ? tr("买入 %1 股").arg(value("buy_value")) : sell);
		}
		else if (draft.strategy_type() == "trailing_take_profit")
		{
			preview = tr("移动止盈草稿\n\n证券  %1\n启动阈值  %2\n从高点回撤  %3\n触发后  %4").arg(symbol, threshold("activation_value", "activation_mode"), threshold("drawdown_value", "drawdown_mode"), sell);
		}
		else if (draft.strategy_type() == "take_profit_stop_loss")
		{
			preview = tr("止盈止损草稿\n\n证券  %1\n止盈  %2\n止损  %3\n触发后  %4").arg(symbol, value("take_profit_enabled") == "1" ? threshold("take_profit_value", "take_profit_mode") : tr("关闭"), value("stop_loss_enabled") == "1" ? threshold("stop_loss_value", "stop_loss_mode") : tr("关闭"), sell);
		}
		else
		{
			m_history->appendPlainText(tr("无法识别策略类型，请重新生成草稿。"));
			m_results->setCurrentIndex(0);
			return;
		}
		m_draft_preview->setText(preview + tr("\n\n草稿未启用。请在编辑器中选择账户并核对参数。"));
		m_results->setCurrentWidget(m_draft_preview->parentWidget());
	}

	_TyOpenDraftHandler m_open_draft;
	_TyStockHandler m_open_stock;
	_TyStockHandler m_add_stock;
	QPushButton* m_return_screen{ nullptr };
	QLabel* m_screen_info{ nullptr };
	QTableWidget* m_screen_table{ nullptr };
	request::ai::StockList m_screen;
	request::ai::StrategyDraft m_draft;
	QPlainTextEdit* m_history{ nullptr };
	QPlainTextEdit* m_input{ nullptr };
	QStackedWidget* m_results{ nullptr };
	QLabel* m_quote{ nullptr };
	QLabel* m_draft_preview{ nullptr };
	QPushButton* m_send{ nullptr };
	QComboBox* m_accounts{ nullptr };
	QLabel* m_position_info{ nullptr };
	QTableWidget* m_position_table{ nullptr };
	CAIService* m_service{ nullptr };
	CAccountService* m_account_service{ nullptr };
	_TyCallbackId m_account_token{ 0 };
	bool m_connected{ false };
	bool m_pending{ false };
};
