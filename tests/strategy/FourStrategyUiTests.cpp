// Replace only transport/account boundaries; exercise the production service
// and dialog.
namespace net
{
	class CTcpClient
	{
	};
} // namespace net
#include "components/CStrategyEditDialog.h"
#include "components/CViewAI.h"
#include "components/CUIStyle.h"
#include <QEventLoop>
#include "service/account/CAccountService.h"
#include "service/hqmarket/CHQService.h"
#include "service/strategy/CStrategyService.h"
#include "service/watchlist/CWatchlistService.h"
#include "system/CTraderCenter.h"

#include "components/CKeyboardSprite.h"
#include "components/CUITable.h"
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QLineEdit>
#include "components/CMessageDialog.h"
#include <QPushButton>
#include <QTabWidget>
#include <QTimer>
#include <cstdlib>
#include <iostream>
#include <map>

namespace
{
	CTraderCenter center;
	CStrategyService* pStrategyService{ nullptr };
	std::vector<CRequest> requests;
	std::vector<CSession::_TyStateCallback> stateHandlers;
	std::vector<request::TradeAccountRecord> accounts;
	TMessagePump<CAccountService::CResult> accountEvents;
	bool sendSuccess = true;

	void Check(bool passed, const char* message)
	{
		if (!passed)
		{
			std::cerr << message << '\n';
			std::exit(1);
		}
	}

	void Reply(const CRequest& response)
	{
		center.OnRequestReply(response);
	}

	CRequest Last(_TyRequest type)
	{
		for (auto vIter = requests.rbegin(); requests.rend() != vIter; ++vIter)
		{
			if (type == vIter->GetType())
			{
				return *vIter;
			}
		}
		Check(false, "Expected request was not sent");
		return {};
	}

	request::StrategyInfo Strategy()
	{
		request::StrategyInfo strategy;
		strategy.set_strategy_id(42);
		strategy.set_strategy_name("MA");
		strategy.set_strategy_type("dual_ma_cross");
		strategy.set_broker_id(1);
		strategy.set_account("000123");
		strategy.set_enabled(true);
		request::StrategySubscription* subscription = strategy.add_subscriptions();
		subscription->set_security("600000");
		subscription->set_exchange("SSE");
		subscription->set_channel("quote");
		return strategy;
	}

	void ConfigReply(const CRequest& query, const request::StrategyInfo& strategy)
	{
		CRequest response = query;
		request::StrategyList list;
		*list.add_strategies() = strategy;
		response.SetData(list);
		Reply(response);
	}

	void RuntimeReply(const CRequest& query, int state,
		std::uint64_t activeOrders = 0)
	{
		CRequest response = query;
		request::StrategyRuntimeList list;
		request::StrategyRuntimeRecord* record = list.add_runtimes();
		record->set_strategy_id(42);
		record->set_state(state);
		record->set_active_orders(activeOrders);
		response.SetData(list);
		Reply(response);
	}

	void CloseWarning()
	{
		QTimer::singleShot(0, []()
		{
			for (QWidget* widget : QApplication::topLevelWidgets())
			{
				CMessageDialog* message = dynamic_cast<CMessageDialog*>(widget);
				if (nullptr != message)
				{
					message->accept();
				}
			}
		});
	}
} // namespace

CTraderCenter::CTraderCenter() = default;

CTraderCenter::~CTraderCenter() = default;

bool CTraderCenter::OnRequestReply(const CRequest& response)
{
	return (nullptr != pStrategyService) &&
		   pStrategyService->OnRequestReply(response);
}
bool CTraderCenter::SendRequest(const CRequest& request)
{
	requests.emplace_back(request);
	return sendSuccess;
}
void CTraderCenter::RegisterStateHandler(CSession::_TyStateCallback&& handler)
{
	stateHandlers.emplace_back(std::move(handler));
}
bool CTraderCenter::IsAuthenticated() const noexcept
{
	return true;
}
CLoginService::CLoginService() = default;

CLoginService::~CLoginService() = default;

CHQService::CHQService() = default;

CHQService::~CHQService() = default;

std::vector<CSecurity> CHQService::GetSecurities() const
{
	return { CSecurity("600000", Exchange::sse) };
}

CAccountService::CAccountService() = default;

CAccountService::~CAccountService() = default;
std::vector<request::TradeAccountRecord> CAccountService::GetAccounts() const
{
	return accounts;
}
_TyCallbackId CAccountService::Subscribe(_TyHandler&& handler)
{
	return accountEvents.Subscribe(std::move(handler));
}
void CAccountService::Unsubscribe(_TyCallbackId token)
{
	accountEvents.Unsubscribe(token);
}

std::uint64_t CAccountService::Send(
	_TyRequest type, const _TyAccountIndex& account,
	const std::unordered_map<std::string, std::string>& extra)
{
	CRequest request;
	request.SetType(type);
	if (IsAccountValid(account))
	{
		WriteAccountIdentity(account, request);
	}
	for (const auto& [key, value] : extra)
	{
		request.SetExtraData(key, value);
	}
	requests.push_back(request);
	return request.GetId();
}

int main(int argc, char** argv)
{
	QApplication app(argc, argv);
	for (bool accept : { false, true })
	{
		QTimer::singleShot(0, &app, [accept]()
		{
			QWidget* dialog = QApplication::activeModalWidget();
			Check(nullptr != dialog && dialog->property("standardDialog").toBool(), "standard input dialog");
			QTextEdit* input = dialog->findChild<QTextEdit*>("multiLineInput");
			QPushButton* confirm = dialog->findChild<QPushButton*>("loginButton");
			QPushButton* cancel = dialog->findChild<QPushButton*>("cancelButton");
			Check(nullptr != input && !input->isReadOnly() && !input->acceptRichText(), "plain multiline input");
			Check(nullptr != confirm && nullptr != cancel && "确定" == confirm->text() && "取消" == cancel->text(), "input dialog actions");
			input->setPlainText("  \n");
			Check(!confirm->isEnabled(), "blank input disabled");
			input->setPlainText(" 600519\n鸿特科技, 000970 ");
			Check(confirm->isEnabled(), "batch input enabled");
			(accept ? confirm : cancel)->click();
		});
		QString result = CMessageDialog::GetMultiLineText(nullptr, "添加自选股", "输入证券代码或名称，多个用换行、空格或逗号分隔");
		Check(accept ? "600519\n鸿特科技, 000970" == result : result.isEmpty(), "batch input confirmation and cancellation");
	}
	CLoginService login;
	CStrategyService service;
	CHQService market;
	CAccountService account;
	CWatchlistService watchlist;
	CTraderServices services{ login, service, market, account, watchlist };
	pStrategyService = &service;
	service.SetTraderCenter(&center);
	request::TradeAccountRecord record;
	record.set_broker_id(1);
	record.set_account("000123");
	record.set_state(request::ACCOUNT_CONNECTED);
	accounts.push_back(record);
	if (!app.arguments().contains("--strategy-only"))
	{
		CAIService ai;
		ai.SetTraderCenter(&center);
		CViewAI view;
		view.Initialize(&ai, account, {}, {}, {});
		view.SetConnected(true);
		QPlainTextEdit* input = view.findChild<QPlainTextEdit*>("aiInput");
		auto button = [&](const QString& title) -> QPushButton*
		{
			for (auto* item : view.findChildren<QPushButton*>())
			{
				if (item->text() == title)
				{
					return item;
				}
			}
			return nullptr;
		};
		QPushButton* send = view.findChild<QPushButton*>("aiSend");
		QPushButton* newChat = view.findChild<QPushButton*>("aiNewChat");
		Check(nullptr != newChat && newChat->text().isEmpty() && !newChat->icon().isNull() && "新建对话" == newChat->accessibleName(), "new chat icon and accessible name");
		auto* back = button("返回选股结果");
		Check(input && send && back && back->isHidden(), "AI composer initial state");
		Check(!send->isEnabled() && !send->icon().isNull(), "AI idle icon");
		QPushButton* accountButton = view.findChild<QPushButton*>("aiAccount");
		Check(nullptr != accountButton && accountButton->text().endsWith("****0123") && nullptr == view.findChild<QComboBox*>(), "single account shown as masked text");
		record.set_account("000456");
		accounts.push_back(record);
		view.SetConnected(true);
		input->setPlainText("保留草稿");
		auto chooseAccount = [&](bool confirm)
		{
			QTimer::singleShot(0, &view, [confirm]()
			{
				QWidget* dialog = QApplication::activeModalWidget();
				Check(nullptr != dialog && "选择账户" == dialog->windowTitle(), "account selection dialog");
				QComboBox* combo = dialog->findChild<QComboBox*>("siteCombo");
				Check(nullptr != combo && combo->isVisible() && 2 == combo->count() && 0 == combo->currentIndex(), "current account selected");
				QLabel* label = dialog->findChild<QLabel*>("siteComboLabel");
				Check(nullptr != label && 10 == combo->x() - label->x() - label->sizeHint().width(), "account label spacing");
				combo->setCurrentIndex(1);
				dialog->findChild<QPushButton*>(confirm ? "loginButton" : "cancelButton")->click();
			});
			accountButton->click();
		};
		chooseAccount(false);
		Check(accountButton->text().endsWith("****0123") && "保留草稿" == input->toPlainText(), "cancel keeps account and draft");
		chooseAccount(true);
		Check(accountButton->text().endsWith("****0456") && input->toPlainText().isEmpty(), "confirmed switch resets conversation");
		accounts.pop_back();
		view.SetConnected(true);
		Check(accountButton->text().endsWith("****0123"), "removed account falls back to only connected account");
		Check((QSize(20, 20) == newChat->size()) && (QSize(18, 18) == newChat->iconSize()), "new chat button and icon size");
		QPushButton* clearAccount = view.findChild<QPushButton*>("aiClearAccount");
		Check(nullptr != clearAccount && !clearAccount->isHidden() && QFile::exists(":/ai/x.svg"), "clear account action");
		Check(QSize(14, 14) == clearAccount->size() && QSize(14, 14) == clearAccount->iconSize(), "clear account button and icon size");
		auto clearIconColor = [clearAccount]()
		{
			QImage image = clearAccount->icon().pixmap(32, 32).toImage();
			return image.pixelColor(image.width() / 2, image.height() / 2);
		};
		QEnterEvent enter(QPointF(1, 1), QPointF(1, 1), QPointF(1, 1));
		QApplication::sendEvent(clearAccount, &enter);
		Check(QColor("#5082f5") == clearIconColor(), "clear icon hover");
		QEvent leave(QEvent::Leave);
		QApplication::sendEvent(clearAccount, &leave);
		input->setPlainText("保留草稿");
		clearAccount->click();
		view.SetConnected(true);
		Check(!clearAccount->isHidden() && "请选择账户" == accountButton->text() && "保留草稿" == input->toPlainText(), "clear survives account refresh");
		view.SetConnected(false);
		Check(!clearAccount->isHidden() && !accountButton->isHidden() && !accountButton->isEnabled(), "account controls remain visible offline");
		view.SetConnected(true);
		QTimer::singleShot(0, &view, []()
		{
			QWidget* dialog = QApplication::activeModalWidget();
			QComboBox* combo = dialog->findChild<QComboBox*>("siteCombo");
			Check(-1 == combo->currentIndex() && 1 == combo->count(), "clear keeps account available but unselected");
			combo->setCurrentIndex(0);
			dialog->findChild<QPushButton*>("loginButton")->click();
		});
		accountButton->click();
		Check(!clearAccount->isHidden() && accountButton->text().endsWith("****0123"), "reselect restores clear action");
		qint64 idleIcon = send->icon().cacheKey();
		input->setPlainText("  ");
		Check(!send->isEnabled() && idleIcon == send->icon().cacheKey(), "AI ignores whitespace");
		input->clear();
		auto submit = [&](const QString& text)
		{
			input->setPlainText(text);
			Check(send->isEnabled() && !send->icon().isNull() && idleIcon != send->icon().cacheKey(), "AI send icon");
			send->click();
			Check(requests.back().GetType() == _TyRequest::AI_CHAT && "取消" == send->accessibleName(), "AI send enters pending state");
			return requests.back().GetId();
		};
		auto respond = [&](auto id, bool screen)
		{
			CRequest reply;
			reply.SetType(_TyRequest::AI_CHAT);
			reply.SetId(id);
			request::ai::ChatResponse data;
			data.set_request_id(std::to_string(id));
			data.set_conversation_id("conversation");
			data.mutable_result()->set_result_id(std::to_string(id));
			if (screen)
			{
				data.mutable_result()->mutable_stock_list()->add_rows()->mutable_security()->set_code("600519");
			}
			else
			{
				data.mutable_result()->mutable_quote_detail()->mutable_quote()->mutable_security()->set_code("600519");
			}
			reply.SetData(data);
			ai.OnRequestReply(reply);
			app.processEvents();
		};
		view.show();
		view.activateWindow();
		app.processEvents();
		Check(1 == clearAccount->x() - accountButton->x() - accountButton->width(), "clear account button spacing");
		input->setFocus();
		auto first = submit("选股");
		Check(!input->isEnabled() && !input->hasFocus(), "pending request disables input");
		respond(first, true);
		Check(input->hasFocus(), "reply restores input focus");
		auto second = submit("查第1只行情");
		QDialog dialog(&view);
		dialog.setModal(true);
		dialog.show();
		app.processEvents();
		respond(second, false);
		Check(view.focusWidget() != input, "reply leaves focus alone during modal dialog");
		dialog.close();
		view.activateWindow();
		app.processEvents();
		Check(!back->isHidden(), "AI screen can be reopened after quote");
		back->click();
		Check(back->isHidden(), "AI back opens screen");
		auto third = submit("再看第1只");
		Check(requests.back().GetData().ai_chat_request().result_id() == std::to_string(first), "AI keeps screen reference");
		send->click();
		Check(input->hasFocus(), "cancel restores input focus");
		view.hide();
		Check(requests.back().GetType() == _TyRequest::AI_CANCEL &&
				  requests.back().GetData().ai_cancel_request().request_id() == std::to_string(third),
			"AI cancel targets pending request");
		respond(third, false);
		Check(back->isHidden() && input->isEnabled(), "late replies cannot replace screen after cancel");
		Check(QFile::exists(":/ai/clock.svg"), "clock resource");
		view.resize(1320, 820);
		view.setProperty("darkTheme", false);
		view.setObjectName("aiPage");
		view.setAttribute(Qt::WA_StyledBackground);
		view.setAttribute(Qt::WA_DontShowOnScreen);
		QFont font("Microsoft YaHei");
		font.setPixelSize(14);
		view.setFont(font);
		QString style = UIStyle::Load(":/styles/theme.qss");
		view.setStyleSheet(style.replace("CMainWindow", "QWidget"));
		view.show();
		auto capture = [&](const QString& name)
		{
			for (int step = 0; step < 8; ++step)
			{
				app.processEvents();
			}
			QString directory = qEnvironmentVariable("XTRADER_UI_CAPTURE");
			if (!directory.isEmpty())
			{
				Check(view.grab().save(directory + "/" + name + ".png"), "save AI view");
			}
		};
		auto deliver = [&](const QString& question, const request::ai::ChatResponse& data)
		{
			CRequest reply;
			reply.SetType(_TyRequest::AI_CHAT);
			reply.SetId(submit(question));
			reply.SetData(data);
			ai.OnRequestReply(reply);
			app.processEvents();
		};
		CloseWarning();
		newChat->click();
		request::ai::ChatResponse sample;
		sample.set_conversation_id("conversation");
		sample.set_reply("中京电子（002579）最新价 15.65 元，上涨 5.96%。\n右侧已显示行情详情。");
		request::ai::Result* result = sample.mutable_result();
		result->set_data_time_ms(1797402600000);
		request::ai::QuoteDetail* quote = result->mutable_quote_detail();
		quote->set_last_price(15.65);
		request::ai::StockRow* stock = quote->mutable_quote();
		stock->set_change_percent(5.96);
		stock->set_volume_ratio(3.52);
		stock->mutable_security()->set_code("002579");
		stock->mutable_security()->set_name("中京电子");
		stock->mutable_security()->set_exchange("SZSE");
		QString question = "中京电子现在多少钱？今天涨了多少？\n把行情详情也显示在右侧。";
		deliver(question, sample);
		capture("quote-light");
		Check(accountButton->palette().buttonText().color() == clearIconColor(), "light clear icon matches account text");
		QTextEdit* user = view.findChild<QTextEdit*>("aiUserText");
		QLabel* price = view.findChild<QLabel*>("aiPrice");
		Check(nullptr != user && question == user->toPlainText() && 48 <= user->height(), "selectable multiline question");
		Check(nullptr != price && "15.65" == price->text() && 2 == view.findChildren<QProgressBar*>("aiVolume").size(), "quote details");
		Check(nullptr != view.findChild<QWidget*>("aiClock") && view.findChild<QLabel*>("aiTime")->text().endsWith(" 秒"), "elapsed label");
		QColor initial = user->palette().text().color();
		view.setProperty("darkTheme", true);
		UIStyle::Refresh(view);
		capture("quote-dark");
		Check(accountButton->palette().buttonText().color() == clearIconColor(), "dark clear icon matches account text");
		Check(QColor("#ff8086") == price->palette().windowText().color() && QColor("#ff8086") == view.findChild<QLabel*>("aiGain")->palette().windowText().color(), "consistent quote color");
		Check(initial != user->palette().text().color() && 98 == view.findChild<QFrame*>("aiComposer")->height(), "theme changes existing messages");
		request::ai::ChatResponse plain;
		plain.set_reply("<b>保留纯文本</b>");
		deliver("简单说明", plain);
		Check(price == view.findChild<QLabel*>("aiPrice") && 1 == view.findChildren<QPushButton*>("aiResultCard").size(), "text preserves result");
		quote->mutable_quote()->clear_volume_ratio();
		deliver("再查一次", sample);
		Check(view.findChildren<QProgressBar*>("aiVolume").isEmpty(), "missing ratio hidden");
		input->setPlainText("保留草稿");
		QTimer::singleShot(0, []()
		{
			QWidget* dialog = QApplication::activeModalWidget();
			Check(nullptr != dialog && "重置对话" == dialog->windowTitle(), "reset confirmation");
			dialog->findChild<QPushButton*>("cancelButton")->click();
		});
		newChat->click();
		Check("保留草稿" == input->toPlainText() && !view.findChildren<QPushButton*>("aiResultCard").isEmpty() && 1 == view.findChild<QStackedWidget*>("aiResults")->currentIndex(), "cancel keeps draft, chat and results");
		CloseWarning();
		newChat->click();
		Check(input->toPlainText().isEmpty() && view.findChildren<QPushButton*>("aiResultCard").isEmpty() && 0 == view.findChild<QStackedWidget*>("aiResults")->currentIndex(), "confirmed reset clears chat and results");
		request::ai::StockList* screen = result->mutable_stock_list();
		screen->mutable_criteria()->set_breakout_days(20);
		screen->mutable_criteria()->set_exclude_st(true);
		screen->mutable_criteria()->set_sort_by_volume_ratio(true);
		screen->set_match_count(2);
		screen->set_universe_count(5200);
		result->set_result_id("screen-a");
		for (int i = 0; i < 2; ++i)
		{
			request::ai::StockRow* row = screen->add_rows();
			row->mutable_security()->set_code(0 == i ? "002579" : "600519");
			row->mutable_security()->set_name(0 == i ? "中京电子" : "贵州茅台");
			row->set_change_percent(0 == i ? 5.96 : -0.72);
			row->set_volume_ratio(0 == i ? 3.52 : 1.76);
		}
		sample.set_reply("已找到 2 只股票，按量比降序排列。");
		deliver("筛选突破 20 日高点的股票，剔除 ST。", sample);
		capture("screen");
		view.setProperty("darkTheme", false);
		UIStyle::Refresh(view);
		capture("screen-light");
		view.setProperty("darkTheme", true);
		UIStyle::Refresh(view);
		QPushButton* old = view.findChild<QPushButton*>("aiResultCard");
		result->set_result_id("screen-b");
		screen->clear_rows();
		screen->set_match_count(0);
		sample.set_reply("暂无符合条件的股票。");
		deliver("再筛选", sample);
		Check(nullptr == view.findChild<QTableWidget*>("aiTable"), "empty screen");
		old->click();
		Check(2 == view.findChild<QTableWidget*>("aiTable")->rowCount() && nullptr == button("查看行情") && !back->isHidden(), "historical list is read only");
		deliver("第 1 只", plain);
		Check("screen-b" == requests.back().GetData().ai_chat_request().result_id(), "history does not change screen reference");
		back->click();
		Check(back->isHidden(), "return latest screen");
		CloseWarning();
		newChat->click();
		request::ai::PositionSummary* summary = result->mutable_position_summary();
		summary->set_account_label("测试账户 1234");
		summary->set_market_value(100000);
		summary->set_profit_loss(-1234);
		for (int i = 0; i < 7; ++i)
		{
			request::ai::PositionRow* row = summary->add_rows();
			row->mutable_security()->set_code(std::to_string(600000 + i));
			row->set_quantity(100);
			row->set_weight_percent(6 == i ? 40 : 10);
			row->set_market_value(6 == i ? 40000 : 10000);
		}
		sample.set_reply("共持有 7 只股票。");
		deliver("查看持仓分布", sample);
		capture("positions");
		view.setProperty("darkTheme", false);
		UIStyle::Refresh(view);
		capture("positions-light");
		view.setProperty("darkTheme", true);
		UIStyle::Refresh(view);
		Check(6 == view.findChildren<QFrame*>("aiWeight").size(), "top five positions plus others");
		summary->mutable_rows(0)->clear_weight_percent();
		deliver("刷新持仓", sample);
		Check(view.findChildren<QFrame*>("aiWeight").isEmpty(), "partial weights suppress distribution");
		CloseWarning();
		newChat->click();
		result->clear_data_time_ms();
		request::ai::StrategyDraft* draft = result->mutable_strategy_draft();
		draft->mutable_security()->set_code("600519");
		draft->mutable_security()->set_name("贵州茅台");
		draft->mutable_security()->set_exchange("SSE");
		auto& params = *draft->mutable_parameters();
		params["short_window"] = "5";
		params["long_window"] = "20";
		params["ma_type"] = "sma";
		params["bar_period"] = "1d";
		params["buy_value"] = "100";
		params["sell_mode"] = "all";
		sample.set_reply("已生成策略草稿。你可以在右侧核对参数。");
		params["direction"] = "up";
		params["trigger_price"] = "1550";
		params["action"] = "buy";
		params["activation_mode"] = "percent";
		params["activation_value"] = "10";
		params["drawdown_mode"] = "percent";
		params["drawdown_value"] = "3";
		params["take_profit_enabled"] = "1";
		params["take_profit_mode"] = "percent";
		params["take_profit_value"] = "10";
		params["stop_loss_enabled"] = "1";
		params["stop_loss_mode"] = "percent";
		params["stop_loss_value"] = "5";
		for (const char* type : { "dual_ma_cross", "price_breakout", "trailing_take_profit", "take_profit_stop_loss" })
		{
			draft->set_strategy_type(type);
			deliver("给贵州茅台建一个策略草稿。", sample);
			Check(nullptr != button("打开策略编辑器"), "draft editor available");
			capture(type);
			view.setProperty("darkTheme", false);
			UIStyle::Refresh(view);
			capture(QString::fromLatin1(type) + "-light");
			view.setProperty("darkTheme", true);
			UIStyle::Refresh(view);
		}
		draft->set_strategy_type("unknown");
		deliver("未知策略", sample);
		Check(0 == view.findChild<QStackedWidget*>("aiResults")->currentIndex(), "unknown draft not displayed");
		sample.set_status(request::ai::ChatResponse::FAILED);
		sample.set_reply("测试失败");
		deliver(QString("这是一个很长的中文消息").repeated(20), sample);
		capture("failure");
		Check(4 == view.findChildren<QPushButton*>("aiResultCard").size(), "failure does not create a card");
		Check(48 < view.findChildren<QTextEdit*>("aiUserText").last()->height(), "long message wraps");
		view.resize(960, 720);
		capture("narrow");
		QFrame* bubble = view.findChildren<QFrame*>("aiBubble").last();
		Check(bubble->width() <= bubble->parentWidget()->width() * 85 / 100, "bubble maximum width");
		QScrollBar* scroll = view.findChild<QScrollArea*>("aiHistory")->verticalScrollBar();
		Check(0 < scroll->maximum() && scroll->maximum() == scroll->value(), "message follow");
		scroll->setValue(0);
		sample.set_status(request::ai::ChatResponse::CANCELLED);
		deliver("取消", sample);
		capture("cancelled");
		Check(0 == scroll->value() && nullptr != view.findChild<QTextEdit*>("aiNote"), "reading position preserved");
		view.SetConnected(false);
		Check(view.findChildren<QPushButton*>("aiResultCard").isEmpty() && view.findChildren<QWidget*>("aiClock").isEmpty(), "disconnect clears history");
		view.SetConnected(true);
		CloseWarning();
		newChat->click();
		sendSuccess = false;
		input->setPlainText("发送失败");
		send->click();
		sendSuccess = true;
		Check(view.findChildren<QWidget*>("aiClock").isEmpty() && !input->toPlainText().isEmpty(), "failed send keeps text without timing");
		submit("超时测试");
		Check(requests.back().GetData().ai_chat_request().result_id().empty(), "AI reset clears screen");
		QEventLoop loop;
		QTimer::singleShot(17000, &loop, &QEventLoop::quit);
		loop.exec();
		Check(input->isEnabled() && requests.back().GetType() == _TyRequest::AI_CANCEL, "AI timeout restores composer");
		Check(1 == view.findChildren<QLabel*>("aiTime").size() && 2 == view.findChildren<QTextEdit*>("aiError").size(), "timeout shows elapsed and error");
		requests.clear();
	}
	{
		CStrategyEditDialog draftEditor(services);
		request::StrategyInfo seed;
		seed.set_strategy_name("AI MA draft");
		seed.set_strategy_type("dual_ma_cross");
		seed.set_enabled(true);
		seed.set_auto_start(true);
		(*seed.mutable_parameters())["short_window"] = "5";
		(*seed.mutable_parameters())["long_window"] = "20";
		(*seed.mutable_parameters())["bar_period"] = "1d";
		(*seed.mutable_parameters())["buy_value"] = "100";
		request::StrategySubscription* pQuote = seed.add_subscriptions();
		pQuote->set_security("600519");
		pQuote->set_exchange("SSE");
		pQuote->set_channel("quote");
		draftEditor.SetDraft(seed);
		request::StrategyInfo draft = draftEditor.GetStrategy();
		Check(!draft.enabled() && !draft.auto_start(), "AI draft always opens inactive");
		Check(2 == draft.subscriptions_size() && "bar_1d" == draft.subscriptions(1).channel(), "AI draft carries its quote and daily bars");
		Check("100" == draft.parameters().at("buy_value"), "AI draft retains buy quantity");
		auto checkPreview = [&](const char* type, std::map<std::string, std::string> values)
		{
			CStrategyEditDialog editor(services);
			seed.set_strategy_type(type);
			seed.clear_parameters();
			for (const auto& [key, value] : values)
			{
				(*seed.mutable_parameters())[key] = value;
			}
			editor.SetDraft(seed);
			auto result = editor.GetStrategy();
			Check(!result.enabled() && !result.auto_start() && result.strategy_type() == type,
				"preview must retain type and remain inactive");
			Check(result.subscriptions_size() == 1 && result.subscriptions(0).security() == "600519",
				"non-MA preview must retain quote subscription only");
			for (const auto& [key, value] : values)
			{
				Check(result.parameters().contains(key) && result.parameters().at(key) == value,
					"AI preview must retain supplied parameters");
			}
		};
		checkPreview("take_profit_stop_loss", { { "take_profit_enabled", "1" }, { "take_profit_mode", "percent" },
												  { "take_profit_value", "8.5" }, { "stop_loss_enabled", "0" }, { "sell_mode", "all" } });
		checkPreview("trailing_take_profit", { { "activation_mode", "price" }, { "activation_value", "20" },
												 { "drawdown_mode", "amount" }, { "drawdown_value", "2" }, { "sell_mode", "quantity" }, { "sell_value", "100" } });
		checkPreview("price_breakout", { { "direction", "down" }, { "trigger_price", "10.25" },
										   { "action", "sell" }, { "sell_mode", "all" } });
	}
	CStrategyEditDialog dialog(services);
	QComboBox* types = dialog.findChild<QComboBox*>("typeCombo");
	Check(nullptr != types && 4 == types->count(),
		"all four strategy choices are present");
	dialog.findChild<QLineEdit*>("nameEdit")->setText("typed strategy");
	dialog.show();
	QApplication::processEvents();
	CUITable* subscriptions = dialog.findChild<CUITable*>("subscriptionTable");
	QPushButton* addSubscription = dialog.findChild<QPushButton*>("addSubscriptionButton");
	QPushButton* removeSubscription = dialog.findChild<QPushButton*>("removeSubscriptionButton");
	addSubscription->click();
	Check(1 == subscriptions->model()->rowCount(), "plus inserts a draft row directly");
	QLineEdit* securityEditor = subscriptions->findChild<QLineEdit*>();
	Check(nullptr != securityEditor, "new row immediately opens its code editor");
	securityEditor->setText("600000");
	QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
	QApplication::sendEvent(securityEditor, &enter);
	QApplication::processEvents();
	Check("SSE" == dialog.GetStrategy().subscriptions(0).exchange(), "code editor fills exchange");
	Check(0 == (subscriptions->model()->flags(subscriptions->model()->index(0, 1)) & Qt::ItemIsEditable),
		"inferred exchange is read only");
	addSubscription->click();
	QLineEdit* invalidEditor = qobject_cast<QLineEdit*>(QApplication::focusWidget());
	Check(nullptr != invalidEditor, "second code editor has focus");
	QPushButton* save = dialog.findChild<QPushButton*>("saveButton");
	for (int attempt = 0; attempt < 4; ++attempt)
	{
		bool useEnter = 0 != attempt % 2;
		QString code = useEnter ? "61511x" : "600xxx";
		if (attempt < 2)
		{
			code = useEnter ? "   " : "";
		}
		invalidEditor->setText(code);
		int warnings = 0;
		QTimer dismiss;
		QObject::connect(&dismiss, &QTimer::timeout, &dialog, [&warnings]()
		{
			QDialog* message = qobject_cast<QDialog*>(QApplication::activeModalWidget());
			if (nullptr != message)
			{
				QTextEdit* text = message->findChild<QTextEdit*>("messageText");
				Check("提示" == message->windowTitle() && nullptr != text && "无效输入!" == text->toPlainText(), "invalid code warning text");
				++warnings;
				message->accept();
			}
		});
		dismiss.start(1);
		if (useEnter)
		{
			QApplication::sendEvent(invalidEditor, &enter);
		}
		else
		{
			dialog.findChild<QLineEdit*>("nameEdit")->setFocus();
		}
		QApplication::processEvents();
		QApplication::processEvents();
		dismiss.stop();
		if (attempt < 2)
		{
			Check(0 == warnings && 1 == subscriptions->model()->rowCount(), "empty code removes the row silently");
			addSubscription->click();
			invalidEditor = qobject_cast<QLineEdit*>(QApplication::focusWidget());
			Check(nullptr != invalidEditor, "new code editor has focus after empty row removal");
			continue;
		}
		Check(1 == warnings && dialog.isVisible(), "invalid code warns once on edit completion without saving");
		invalidEditor = qobject_cast<QLineEdit*>(dialog.focusWidget());
		Check(nullptr != invalidEditor && subscriptions->isAncestorOf(invalidEditor) && 1 == subscriptions->currentIndex().row() && code == invalidEditor->text(), "focus returns to the invalid code");
		dialog.activateWindow();
		QApplication::processEvents();
		Check(invalidEditor->hasFocus(), "code editor receives keyboard focus on activation");
	}
	invalidEditor->setText("000001");
	save->setFocus();
	QApplication::processEvents();
	Check("SZSE" == subscriptions->model()->index(1, 1).data().toString(), "corrected code updates the exchange");
	removeSubscription->click();

	for (const QString& code : { QString("000001"), QString("430047"), QString("920001") })
	{
		addSubscription->click();
		QModelIndex index = subscriptions->currentIndex();
		Check(subscriptions->model()->setData(index, code), "draft code can be edited");
		request::StrategyInfo draft = dialog.GetStrategy();
		Check((code.startsWith('0') ? "SZSE" : "BSE") == draft.subscriptions(2).exchange(),
			"exchange inference works without cached security data");
		removeSubscription->click();
		QApplication::processEvents();
		Check(1 == subscriptions->model()->rowCount(), "minus removes selected draft");
	}
	Check(nullptr == dialog.findChild<QLineEdit*>("strategy_security"), "standalone code input is removed");
	std::string error;
	Check(!dialog.GetStrategy().enabled() && !dialog.GetStrategy().auto_start(),
		"new strategies are inactive");
	Check(CStrategyService::ValidateStrategy(dialog.GetStrategy(), error),
		"default SMA form validates");
	Check(2 == dialog.GetStrategy().subscriptions_size(),
		"MA form supplies quotes and bars automatically");
	QComboBox* period = dialog.findChild<QComboBox*>("strategy_bar_period");
	period->setCurrentIndex(period->findData("1d"));
	Check("bar_1d" == dialog.GetStrategy().subscriptions(1).channel(),
		"bar subscription follows selected period");
	types->setCurrentIndex(types->findData("take_profit_stop_loss"));
	Check(!CStrategyService::ValidateStrategy(dialog.GetStrategy(), error),
		"stop threshold requires input");
	dialog.findChild<QLineEdit*>("strategy_stop_loss_value")->setText("5");
	Check(CStrategyService::ValidateStrategy(dialog.GetStrategy(), error),
		"stop loss form validates");
	types->setCurrentIndex(types->findData("trailing_take_profit"));
	dialog.findChild<QLineEdit*>("strategy_activation_value")->setText("5");
	dialog.findChild<QLineEdit*>("strategy_drawdown_value")->setText("2");
	Check(CStrategyService::ValidateStrategy(dialog.GetStrategy(), error),
		"trailing form validates");
	types->setCurrentIndex(types->findData("price_breakout"));
	dialog.findChild<QLineEdit*>("strategy_trigger_price")->setText("10.25");
	Check(CStrategyService::ValidateStrategy(dialog.GetStrategy(), error),
		"breakout form validates");
	request::StrategyInfo saved = dialog.GetStrategy();
	saved.set_strategy_id(42);
	saved.set_config_revision(3);
	CStrategyEditDialog edit(services);
	edit.SetStrategy(saved);
	Check(edit.GetStrategy().parameters().at("trigger_price") == "10.25" &&
			  3 == edit.GetStrategy().config_revision(),
		"form round-trips configuration and revision");
	Check(!edit.findChild<QComboBox*>("typeCombo")->isEnabled() &&
			  QAbstractItemView::NoEditTriggers == edit.findChild<CUITable*>("subscriptionTable")->editTriggers(),
		"existing immutable binding is locked");
	request::StrategyInfo multiple = saved;
	multiple.add_subscriptions()->CopyFrom(multiple.subscriptions(0));
	multiple.mutable_subscriptions(1)->set_security("600001");
	Check(CStrategyService::ValidateStrategy(multiple, error),
		"multiple distinct securities are supported");
	multiple.mutable_subscriptions(1)->set_security("600000");
	Check(!CStrategyService::ValidateStrategy(multiple, error),
		"duplicate security subscriptions are rejected");
	bool actionDelivered = false;
	service.AddOperationHandler(
		[&actionDelivered](const CStrategyService::COperationResult& result)
	{
		if (_TyRequest::STRATEGY_ACTION == result.m_type)
		{
			actionDelivered = result.m_success;
		}
	});
	std::uint64_t action = service.ActionStrategy(42, "rearm");
	Check(0 != action &&
			  "rearm" == Last(_TyRequest::STRATEGY_ACTION).GetExtraData("action"),
		"strategy actions use explicit request type");
	CRequest response = Last(_TyRequest::STRATEGY_ACTION);
	Reply(response);
	Check(actionDelivered,
		"strategy action response reaches operation observers");
	std::cout << "Four-strategy UI and service tests passed\n";
	return 0;
}
