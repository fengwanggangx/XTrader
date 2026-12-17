#pragma once

#include "../request/ai.pb.h"
#include "../service/ai/CAIService.h"
#include "../service/account/CAccountService.h"
#include "CMessageDialog.h"
#include "CTradeAccountLoginDialog.h"

#include "CAIResultPages.h"
#include <QApplication>
#include <QElapsedTimer>
#include <QGraphicsOpacityEffect>
#include <deque>
#include <optional>
#include <QHBoxLayout>
#include <QPointer>
#include <QLabel>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QStringList>
#include <QTextCursor>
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
		pConversationLayout->setContentsMargins(9, 0, 9, 9);
		QFrame* chat = new QFrame(pConversation);
		chat->setObjectName("aiChat");
		QVBoxLayout* chatLayout = new QVBoxLayout(chat);
		chatLayout->setContentsMargins(0, 0, 0, 0);
		chatLayout->setSpacing(0);
		QHBoxLayout* header = new QHBoxLayout;
		header->setContentsMargins(8, 6, 8, 0);
		m_return_screen = new QPushButton(tr("返回选股结果"), chat);
		m_return_screen->hide();
		header->addWidget(m_return_screen);
		header->addStretch();
		QPushButton* pReset = new QPushButton(chat);
		pReset->setObjectName("aiNewChat");
		pReset->setAccessibleName(tr("新建对话"));
		pReset->setToolTip(pReset->accessibleName());
		pReset->setCursor(Qt::PointingHandCursor);
		pReset->setFixedSize(24, 24);
		pReset->setIcon(ComposerIcon(":/market/add.svg", false));
		pReset->setIconSize(QSize(22, 22));
		m_reset_opacity = new QGraphicsOpacityEffect(pReset);
		m_reset_opacity->setOpacity(0.5);
		pReset->setGraphicsEffect(m_reset_opacity);
		pReset->installEventFilter(this);
		header->addWidget(pReset);
		chatLayout->addLayout(header);
		m_history = new AIView::CAIMessageList(chat);
		chatLayout->addWidget(m_history, 1);
		pConversationLayout->addWidget(chat, 1);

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
		QHBoxLayout* actions = new QHBoxLayout;
		actions->setSpacing(8);
		actions->addStretch();
		m_account_button = new QPushButton(composer);
		m_account_button->setObjectName("aiAccount");
		m_account_button->setCursor(Qt::PointingHandCursor);
		m_account_button->setToolTip(tr("选择持仓分析使用的交易账户"));
		m_account_button->setText(tr("请选择账户"));
		m_account_button->setEnabled(false);
		QHBoxLayout* accountLayout = new QHBoxLayout;
		accountLayout->setSpacing(1);
		actions->addLayout(accountLayout);
		accountLayout->addWidget(m_account_button);
		m_clear_account = new QPushButton(composer);
		m_clear_account->setObjectName("aiClearAccount");
		m_clear_account->setAccessibleName(tr("清除账户选择"));
		m_clear_account->setToolTip(m_clear_account->accessibleName());
		m_clear_account->setCursor(Qt::PointingHandCursor);
		m_clear_account->setFixedSize(14, 14);
		m_clear_account->setIconSize(QSize(14, 14));
		m_clear_account->setIcon(ClearAccountIcon(false));
		m_clear_account->installEventFilter(this);
		accountLayout->addWidget(m_clear_account);
		connect(m_clear_account, &QPushButton::clicked, this, [this]()
		{
			if (m_account.isEmpty())
			{
				return;
			}
			m_account_cleared = true;
			m_account.clear();
			UpdateAccountLabel(QString());
			ClearConversation(true);
		});
		connect(m_account_button, &QPushButton::clicked, this, [this]()
		{
			QString selected = CTradeAccountLoginDialog::SelectAccount(m_accounts, m_account, this);
			if (selected.isEmpty() || selected == m_account)
			{
				return;
			}
			// 弹窗打开期间，账户可能已断开连接。
			for (const auto& account : m_accounts)
			{
				if (selected == account.second)
				{
					m_account = selected;
					m_account_cleared = false;
					UpdateAccountLabel(account.first);
					ClearConversation();
					break;
				}
			}
		});
		m_send = new QPushButton(composer);
		m_send->setObjectName("aiSend");
		m_send->setFixedSize(28, 28);
		m_send->setCursor(Qt::PointingHandCursor);
		actions->addWidget(m_send);
		layout->addLayout(actions);
		pConversationLayout->addWidget(composer);
		connect(m_input, &QPlainTextEdit::textChanged, this, &CViewAI::UpdateSendButton);
		UpdateComposer();

		m_results = new QStackedWidget(this);
		m_results->setObjectName("aiResults");
		QWidget* empty = new QWidget(m_results);
		QVBoxLayout* placeholder = new QVBoxLayout(empty);
		placeholder->addStretch();
		AIView::CIcon* icon = new AIView::CIcon(empty, ":/navigation/ai-trade-white.png", 50);
		icon->setObjectName("aiBadge");
		QGraphicsOpacityEffect* opacity = new QGraphicsOpacityEffect(icon);
		opacity->setOpacity(0.3);
		icon->setGraphicsEffect(opacity);
		placeholder->addWidget(icon, 0, Qt::AlignCenter);
		QLabel* hint = AIView::Label(empty, tr("暂无结果"), "aiMuted");
		hint->setAlignment(Qt::AlignCenter);
		placeholder->addWidget(hint);
		placeholder->addStretch();
		m_results->addWidget(empty);
		m_detail = new QScrollArea(m_results);
		m_detail->setFrameShape(QFrame::NoFrame);
		m_detail->setWidgetResizable(true);
		m_results->addWidget(m_detail);
		connect(m_return_screen, &QPushButton::clicked, this, [this]()
		{
			if (m_latest_screen.has_value())
			{
				ShowSnapshot(*m_latest_screen);
			}
		});
		pLayout->addWidget(pConversation, 43);
		pLayout->addWidget(m_results, 57);

		connect(pReset, &QPushButton::clicked, this, [this]()
		{
			if (CMessageDialog::Show(this, tr("确定重置当前对话吗？对话记录和结果将被清空。"), tr("重置对话"), CMessageDialog::Mode::Confirm))
			{
				ClearConversation();
			}
		});
		connect(m_send, &QPushButton::clicked, this, [this]()
		{
			if (!m_pending)
			{
				Send();
				return;
			}
			m_service->CancelPending();
			FinishRequest();
			m_history->Reply(tr("已取消本次请求。"), -1, "aiNote");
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
	void UpdateAccountLabel(const QString& label)
	{
		m_account_button->setText(label.isEmpty() ? tr("请选择账户") : label);
	}

	void RefreshAccounts()
	{
		m_accounts.clear();
		QString label;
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
				QString key = QString::fromStdString(EncodeAccount(AccountIndex(record)));
				m_accounts.emplaceBack(tr("%1 %2").arg(broker, suffix), key);
				if (key == m_account)
				{
					label = m_accounts.last().first;
				}
			}
		}
		if (label.isEmpty())
		{
			if (!m_account.isEmpty())
			{
				m_account.clear();
				ClearConversation();
			}
			if (!m_account_cleared && 1 == m_accounts.size())
			{
				label = m_accounts.first().first;
				m_account = m_accounts.first().second;
			}
		}
		UpdateAccountLabel(label);
		m_account_button->setEnabled(!m_accounts.isEmpty());
	}

	bool eventFilter(QObject* object, QEvent* event) override
	{
		if (object == m_clear_account && (QEvent::Enter == event->type() || QEvent::Leave == event->type() || QEvent::Hide == event->type() || QEvent::PaletteChange == event->type()))
		{
			bool hovered = QEvent::Enter == event->type() || (QEvent::PaletteChange == event->type() && m_clear_account->underMouse());
			m_clear_account->setIcon(ClearAccountIcon(hovered));
		}
		if (object == m_reset_opacity->parent() && (QEvent::Enter == event->type() || QEvent::Leave == event->type()))
		{
			m_reset_opacity->setOpacity(QEvent::Enter == event->type() ? 1.0 : 0.5);
		}
		if (object == m_input && (QEvent::InputMethod == event->type() || QEvent::FocusOut == event->type()))
		{
			bool composing = QEvent::InputMethod == event->type() && !static_cast<QInputMethodEvent*>(event)->preeditString().isEmpty();
			if (m_composing != composing)
			{
				m_composing = composing;
				UpdatePlaceholder();
			}
		}
		if (object == m_input && QEvent::KeyPress == event->type())
		{
			QKeyEvent* key = static_cast<QKeyEvent*>(event);
			int code = key->key();
			Qt::KeyboardModifiers modifiers = key->modifiers();
			if (!m_composing && Qt::NoModifier == modifiers && (Qt::Key_Up == code || Qt::Key_Down == code) && BrowseInputHistory(Qt::Key_Up == code))
			{
				return true;
			}
			if ((Qt::Key_Return == code || Qt::Key_Enter == code) && !modifiers.testFlag(Qt::ShiftModifier))
			{
				Send();
				return true;
			}
		}
		return QWidget::eventFilter(object, event);
	}

	bool BrowseInputHistory(bool older)
	{
		qsizetype count = m_input_history.size();
		if (older ? 0 == m_history_index : count == m_history_index)
		{
			return false;
		}

		QTextCursor cursor = m_input->textCursor();
		if (cursor.hasSelection() || cursor.movePosition(older ? QTextCursor::Up : QTextCursor::Down))
		{
			return false;
		}

		if (count == m_history_index)
		{
			m_input_draft = m_input->toPlainText();
		}
		m_history_index += older ? -1 : 1;
		m_input->setPlainText(count == m_history_index ? m_input_draft : m_input_history.at(m_history_index));
		m_input->moveCursor(QTextCursor::End);
		return true;
	}

	static QIcon ComposerIcon(const QString& path, bool arrow, const QColor& color = Qt::white)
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
		painter.fillRect(image.rect(), color);
		painter.end();
		image.setDevicePixelRatio(2);
		QIcon icon(image);
		icon.addPixmap(image, QIcon::Disabled);
		return icon;
	}

	QIcon ClearAccountIcon(bool hovered) const
	{
		static const QIcon active = ComposerIcon(":/ai/x.svg", false, QColor("#5082f5"));
		return hovered ? active : ComposerIcon(":/ai/x.svg", false, m_clear_account->palette().buttonText().color());
	}

	void UpdateSendButton()
	{
		static const QIcon idle = ComposerIcon(":/navigation/ai-trade-white.png", false);
		static QIcon cancel = ComposerIcon(":/strategy/cancel.svg", false);
		static const QIcon send = ComposerIcon(":/ai/circle-arrow-up.svg", true);
		bool hasText = !m_input->toPlainText().trimmed().isEmpty();
		m_send->setEnabled(m_connected && (m_pending || hasText));
		m_send->setIconSize(m_pending ? QSize(13, 13) : QSize(16, 16));
		m_send->setIcon(m_pending ? cancel : (hasText ? send : idle));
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
		DecodeAccount(m_account.toStdString(), account);
		if (!m_service->Send(text.toUtf8().toStdString(), account))
		{
			m_history->Reply(tr("发送失败，请检查连接或缩短输入。"), -1, "aiError");
			RestoreInputFocus();
			return;
		}
		m_elapsed.start();
		m_history->User(text);
		m_input_history.append(text);
		m_history_index = m_input_history.size();
		m_input_draft.clear();
		m_input->clear();
		m_pending = true;
		UpdateComposer();
	}

	void ClearConversation(bool keepDraft = false)
	{
		if (nullptr != m_service)
		{
			m_service->Reset();
		}
		m_pending = false;
		m_elapsed.invalidate();
		m_history->Clear();
		m_input_history.clear();
		m_history_index = 0;
		m_input_draft.clear();
		if (!keepDraft)
		{
			m_input->clear();
		}
		m_detail->setWidget(new QWidget(m_detail));
		m_snapshots.clear();
		m_latest_screen.reset();
		m_return_screen->hide();
		m_results->setCurrentIndex(0);
		UpdateComposer();
	}

	void UpdateComposer()
	{
		bool enabled = m_connected && !m_pending;
		m_input->setEnabled(enabled);
		UpdateSendButton();
		UpdatePlaceholder();
	}

	void UpdatePlaceholder()
	{
		if (m_composing && m_connected && !m_pending)
		{
			m_input->setPlaceholderText(QString());
			return;
		}
		m_input->setPlaceholderText(!m_connected ? tr("交易服务未连接") : (m_pending ? tr("正在处理…") : tr("输入问题，例如：贵州茅台现在多少钱？")));
	}

	void RestoreInputFocus()
	{
		if (m_input->isEnabled() && m_input->isVisible() && isActiveWindow() && nullptr == QApplication::activeModalWidget() && nullptr == QApplication::activePopupWidget())
		{
			m_input->setFocus();
		}
	}

	void FinishRequest()
	{
		m_elapsed.invalidate();
		m_pending = false;
		UpdateComposer();
		RestoreInputFocus();
	}

	void ShowResponse(const request::ai::ChatResponse& response)
	{
		qint64 elapsed = m_elapsed.isValid() ? m_elapsed.elapsed() : -1;
		FinishRequest();
		QString text = QString::fromStdString(response.reply());
		if (request::ai::ChatResponse::CANCELLED == response.status())
		{
			m_history->Reply(tr("已取消本次请求。"), -1, "aiNote");
			return;
		}
		if (request::ai::ChatResponse::COMPLETE != response.status())
		{
			m_history->Reply(text.isEmpty() ? tr("智能量化请求失败") : text, elapsed, "aiError");
			return;
		}
		m_history->Reply(text, elapsed);
		const request::ai::Result& result = response.result();
		if (request::ai::Result::DETAILS_NOT_SET == result.details_case())
		{
			return;
		}
		QString title;
		QString summary;
		QString icon;
		QString action;
		if (result.has_stock_list())
		{
			const request::ai::StockList& screen = result.stock_list();
			title = AIView::ScreenName(screen.criteria());
			summary = tr("命中 %1 只　显示 %2 只").arg(screen.match_count()).arg(screen.rows_size());
			icon = ":/market/search.svg";
			action = tr("查看列表");
		}
		else if (result.has_quote_detail())
		{
			const request::ai::QuoteDetail& quote = result.quote_detail();
			const request::ai::StockRow& stock = quote.quote();
			if (stock.security().code().empty())
			{
				m_history->Reply(tr("行情缺少证券代码"), -1, "aiError");
				return;
			}
			title = AIView::Symbol(stock.security());
			summary = tr("最新价 %1　涨跌幅 %2").arg(AIView::Number(quote.has_last_price(), quote.last_price()), AIView::Change(stock));
			icon = ":/navigation/hqmarket-white.png";
			action = tr("查看行情");
		}
		else if (result.has_position_summary())
		{
			const request::ai::PositionSummary& positions = result.position_summary();
			title = tr("账户持仓　%1").arg(QString::fromStdString(positions.account_label()));
			summary = tr("持仓 %1 只　市值 %2").arg(positions.rows_size()).arg(AIView::Number(positions.has_market_value(), positions.market_value(), tr(" 元")));
			icon = ":/navigation/risk-setting-white.png";
			action = tr("查看持仓");
		}
		else
		{
			const request::ai::StrategyDraft& draft = result.strategy_draft();
			title = AIView::DraftName(draft.strategy_type());
			if (title.isEmpty() || draft.security().code().empty())
			{
				m_history->Reply(tr("无法识别策略类型或证券，请重新生成草稿。"), -1, "aiError");
				m_detail->setWidget(new QWidget(m_detail));
				m_results->setCurrentIndex(0);
				m_return_screen->setVisible(m_latest_screen.has_value());
				return;
			}
			summary = AIView::Symbol(draft.security());
			icon = ":/navigation/strategy-settings-white.png";
			action = tr("查看草稿");
		}
		size_t index = m_snapshots.size();
		QString time = 0 < result.data_time_ms() ? tr("数据时间 %1").arg(AIView::Time(result.data_time_ms())) : tr("接收时间 %1").arg(AIView::Time(QDateTime::currentMSecsSinceEpoch()));
		m_snapshots.emplace_back(result, time);
		if (result.has_stock_list())
		{
			m_latest_screen = index;
		}
		AIView::CAIResultCard* card = m_history->Card(icon, title, summary + "\n" + time, action);
		connect(card, &QPushButton::clicked, this, [this, index]()
		{
			ShowSnapshot(index);
		});
		ShowSnapshot(index);
	}

	void Watch(const request::ai::Security& security)
	{
		if (m_connected && m_add_stock && m_add_stock(security))
		{
			m_history->Reply(tr("已发送加入自选请求。"), -1, "aiNote");
		}
	}

	void ShowSnapshot(size_t index)
	{
		if (index >= m_snapshots.size())
		{
			return;
		}
		const Snapshot& snapshot = m_snapshots[index];
		const request::ai::Result& result = snapshot.m_result;
		QString time = index + 1 < m_snapshots.size() ? tr("历史快照　%1").arg(snapshot.m_time) : snapshot.m_time;
		QWidget* parent = m_detail->viewport();
		if (result.has_stock_list())
		{
			AIView::CAIScreenPage* page = new AIView::CAIScreenPage(parent, result.stock_list(), time, m_latest_screen != index);
			if (nullptr != page->m_open)
			{
				connect(page->m_open, &QPushButton::clicked, page, [this, page, index]()
				{
					int row = page->m_table->currentRow();
					if (m_connected && m_open_stock && 0 <= row)
					{
						m_open_stock(m_snapshots[index].m_result.stock_list().rows(row).security());
					}
				});
				connect(page->m_watch, &QPushButton::clicked, page, [this, page, index]()
				{
					int row = page->m_table->currentRow();
					if (0 <= row)
					{
						Watch(m_snapshots[index].m_result.stock_list().rows(row).security());
					}
				});
			}
			m_detail->setWidget(page);
		}
		else if (result.has_position_summary())
		{
			m_detail->setWidget(new AIView::CAIPositionPage(parent, result.position_summary(), time));
		}
		else if (result.has_quote_detail())
		{
			AIView::CAIQuotePage* page = new AIView::CAIQuotePage(parent, result.quote_detail(), time);
			connect(page->m_watch, &QPushButton::clicked, page, [this, index]()
			{
				Watch(m_snapshots[index].m_result.quote_detail().quote().security());
			});
			m_detail->setWidget(page);
		}
		else
		{
			AIView::CAIDraftPage* page = new AIView::CAIDraftPage(parent, result.strategy_draft(), time);
			connect(page->m_open, &QPushButton::clicked, page, [this, index]()
			{
				if (m_connected && m_open_draft)
				{
					m_open_draft(m_snapshots[index].m_result.strategy_draft());
				}
			});
			m_detail->setWidget(page);
		}
		m_results->setCurrentWidget(m_detail);
		m_return_screen->setVisible(m_latest_screen.has_value() && m_latest_screen != index);
	}

	struct Snapshot
	{
		request::ai::Result m_result;
		QString m_time;
	};

	std::deque<Snapshot> m_snapshots;
	std::optional<size_t> m_latest_screen;
	QElapsedTimer m_elapsed;

	_TyStockHandler m_add_stock;
	_TyStockHandler m_open_stock;
	_TyOpenDraftHandler m_open_draft;

	QGraphicsOpacityEffect* m_reset_opacity{ nullptr };
	QPushButton* m_send{ nullptr };
	QString m_account;
	QPushButton* m_account_button{ nullptr };
	QPushButton* m_clear_account{ nullptr };
	bool m_account_cleared{ false };
	QList<QPair<QString, QString>> m_accounts;
	QScrollArea* m_detail{ nullptr };
	QPlainTextEdit* m_input{ nullptr };
	QStackedWidget* m_results{ nullptr };
	QPushButton* m_return_screen{ nullptr };
	AIView::CAIMessageList* m_history{ nullptr };

	QString m_input_draft;
	QStringList m_input_history;
	qsizetype m_history_index{ 0 };

	CAIService* m_service{ nullptr };
	CAccountService* m_account_service{ nullptr };
	_TyCallbackId m_account_token{ 0 };
	bool m_composing{ false };
	bool m_connected{ false };
	bool m_pending{ false };
};
