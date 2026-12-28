#include <QSplitter>
#include <QFile>
#include <QTextBrowser>
#include <QTableWidget>
#include <QLabel>
// Replace only transport/account boundaries; exercise the production service and dialog.
namespace net
{
	class CTcpClient
	{
	};
} // namespace net
#include "system/CTraderCenter.h"
#include "service/strategy/CStrategyService.h"
#include "service/account/CAccountService.h"
#include "service/hqmarket/CHQService.h"
#include "service/watchlist/CWatchlistService.h"
#include "components/CStrategyEditDialog.h"
#include "components/CViewStrategySettings.h"
#include "components/CViewTradeAccounts.h"
#include <QPushButton>
#include <QTabWidget>
#include <QApplication>
#include <QComboBox>
#include <QLineEdit>
#include "components/CMessageDialog.h"
#include "components/CUITable.h"
#include "components/CKeyboardSprite.h"
#include <QKeyEvent>
#include <QTimer>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <cstdlib>
#include <iostream>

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
		*strategy.add_subscriptions() = strategy.subscriptions(0);
		strategy.mutable_subscriptions(1)->set_channel("bar_1m");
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

	void RuntimeReply(const CRequest& query, int state, std::uint64_t activeOrders = 0, const std::string& details = {})
	{
		CRequest response = query;
		request::StrategyRuntimeList list;
		request::StrategyRuntimeRecord* record = list.add_runtimes();
		record->set_strategy_id(42);
		record->set_state(state);
		record->set_active_orders(activeOrders);
		record->set_details_json(details);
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
	return (nullptr != pStrategyService) && pStrategyService->OnRequestReply(response);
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
	return { CSecurity("600000", "浦发银行", Exchange::sse) };
}

CAccountService::CAccountService() = default;

CAccountService::~CAccountService() = default;
std::uint64_t CAccountService::GetGeneration() const
{
	return 0;
}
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

std::uint64_t CAccountService::Send(_TyRequest type, const _TyAccountIndex& account, const std::unordered_map<std::string, std::string>& extra)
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

class CTradeAccountUiTests
{
public:
	static void CheckStrategies(CViewStrategySettings& view)
	{
		auto* tabs = view.findChild<QTabWidget*>("strategyTabs");
		auto& page = *static_cast<CViewTradeAccounts*>(tabs->widget(0));
		view.resize(1104, 700);
		QApplication::processEvents();
		int width = view.findChild<CUITable*>("instancesTable")->width();
		tabs->setCurrentIndex(0);
		QApplication::processEvents();
		Check(width == page.m_strategies->width(), "Account strategy list width differs from instances");
		page.m_accounts = accounts;
		page.RefreshRows();
		page.m_accountTableView->SelectRowId(page.m_rowIds.at(AccountIndex(accounts.front())));
		QAbstractItemModel* model = page.m_strategies->model();
		Check(6 == model->columnCount() && 1 == model->rowCount(), "Unexpected account strategy layout");
		Check("运行中" == model->index(0, 5).data().toString(), "Missing account strategy status");
		Check(1 == model->index(0, 4).data().toInt() && 1 == page.m_securities->rowCount(), "Duplicate or missing strategy symbol");
		Check("600000.SSE" == page.m_securities->item(0, 0)->text() && "浦发银行" == page.m_securities->item(0, 1)->text() && "上交所" == page.m_securities->item(0, 2)->text(), "Incorrect account strategy details");
		if (qEnvironmentVariableIsSet("STRATEGY_PREVIEW"))
		{
			view.grab().save(qEnvironmentVariable("STRATEGY_PREVIEW") + "/account-strategies.png");
		}
		page.m_accountTableView->SelectRowId(page.m_rowIds.at(AccountIndex(accounts.back())));
		tabs->setCurrentIndex(1);
		Check(0 == model->rowCount() && 0 == page.m_securities->rowCount(), "Strategy leaked across brokers");
	}

	static void SavePreview(CViewTradeAccounts& page)
	{
		QString directory = qEnvironmentVariable("XTRADER_UI_ARTIFACTS");
		if (directory.isEmpty())
		{
			return;
		}
		QDir().mkpath(directory);
		QPalette original = QApplication::palette();
		page.resize(1400, 850);
		page.setAutoFillBackground(true);
		page.show();
		for (const QString& theme : { QString("light"), QString("dark") })
		{
			QFile style(QString(XTRADER_COMPONENTS_PATH) + "/theme-" + theme + ".qss");
			Check(style.open(QIODevice::ReadOnly), "Cannot load preview theme");
			QPalette palette = page.palette();
			palette.setColor(QPalette::Window, QColor("dark" == theme ? "#122130" : "#f4f7fb"));
			palette.setColor(QPalette::WindowText, QColor("dark" == theme ? "#dce8f6" : "#162033"));
			bool dark = "dark" == theme;
			palette.setColor(QPalette::Button, QColor(dark ? "#122130" : "#ffffff"));
			palette.setColor(QPalette::ButtonText, QColor(dark ? "#a9bdd0" : "#536176"));
			palette.setColor(QPalette::Text, QColor(dark ? "#c8d8e7" : "#344258"));
			palette.setColor(QPalette::Link, QColor(dark ? "#1683ff" : "#1677ff"));
			palette.setColor(QPalette::Mid, QColor(dark ? "#203b52" : "#e4eaf2"));
			QApplication::setPalette(palette);
			page.setPalette(palette);
			page.setAttribute(Qt::WA_StyledBackground, true);
			page.setStyleSheet(QString::fromUtf8(style.readAll()) + "\n#tradeAccountsPage { background: palette(window); }");
			QApplication::processEvents();
			Check(page.grab().save(directory + "/accounts-" + theme + ".png"), "Cannot save account preview");
		}
		page.hide();
		QApplication::setPalette(original);
	}

	static void Run(CTraderServices& services)
	{
		CViewTradeAccounts page(services);
		request::TradeAccountRecord first;
		first.set_broker_id(1);
		first.set_account("000123");
		first.set_broker_name("Broker A");
		first.set_site("primary");
		first.set_state(request::ACCOUNT_DISCONNECTED);
		request::TradeAccountRecord second = first;
		second.set_broker_id(2);
		second.set_broker_name("Broker B");
		page.m_accounts = { first, second };
		page.RefreshRows();
		_TyDataRowId firstId = page.m_rowIds.at(AccountIndex(first));
		_TyDataRowId secondId = page.m_rowIds.at(AccountIndex(second));
		Check(firstId != secondId, "Same account number at different brokers merged");
		page.m_accountTableView->setSortingEnabled(true);
		page.m_accountTableView->sortByColumn(2, Qt::DescendingOrder);
		page.m_accountTableView->SelectRowId(secondId);
		QTimer::singleShot(0, []()
		{
			QWidget* dialog = QApplication::activeModalWidget();
			Check(nullptr != dialog, "Missing trade account password dialog");
			QLineEdit* account = dialog->findChild<QLineEdit*>("accountEdit");
			QLineEdit* password = dialog->findChild<QLineEdit*>("passwordEdit");
			QPushButton* submit = dialog->findChild<QPushButton*>("loginButton");
			Check(nullptr != account && !account->isEnabled() && "000123" == account->text(), "Unexpected login account");
			Check(nullptr != password && password->isEnabled() && QLineEdit::Password == password->echoMode(), "Missing password input");
			Check(nullptr != submit, "Missing login button");
			password->setText("test-password");
			submit->click();
		});
		page.m_accountTableView->TriggerAction(page.m_accountTableView->model()->index(page.m_accountTableView->currentIndex().row(), 6), "login");
		_TyAccountIndex sent;
		Check(ReadAccountIdentity(Last(_TyRequest::TRADE_ACCOUNT_LOGIN), sent) && sent == AccountIndex(second), "Sorted account action used wrong broker");
		CAccountService::CResult result;
		result.m_requestId = page.m_operationId;
		result.m_type = _TyRequest::TRADE_ACCOUNT_LOGIN;
		page.HandleResult(result);
		page.m_accountTableView->SetCheckedRowIds({ firstId, secondId });
		Check(page.m_remove->isEnabled(), "Disconnected checked accounts cannot be removed");
		std::size_t before = requests.size();
		page.m_remove->click();
		int removed = 0;
		for (std::size_t index = before; index < requests.size(); ++index)
		{
			if (_TyRequest::TRADE_ACCOUNT_REMOVE == requests[index].GetType())
			{
				++removed;
			}
		}
		Check(2 == removed, "Bulk remove did not target both checked accounts");
		page.m_removeIds.clear();
		page.m_accounts[1].set_state(request::ACCOUNT_CONNECTED);
		page.RefreshRows();
		Check(!page.m_remove->isEnabled(), "Connected account enabled bulk remove");
		SavePreview(page);
		page.m_accounts[0].set_state(request::ACCOUNT_CONNECTED);
		page.RefreshRows();
		page.m_accountTableView->SelectRowId(firstId);
		CAccountService::CResult push;
		push.m_type = _TyRequest::TRADE_ACCOUNT_INFO_PUSH;
		push.m_sequence = 24;
		push.m_fundsVersion = 20;
		push.m_accountIndex = AccountIndex(first);
		request::TradeAccountInfo* funds = push.m_data.mutable_account_info();
		SetAccountIdentity(push.m_accountIndex, *funds);
		funds->set_balance(12300);
		funds->set_connected(true);
		page.HandleResult(push);
		Check("--" != page.m_funds[0]->text(), "Selected account did not receive a funds push");
		QString firstBalance = page.m_funds[0]->text();
		push.m_sequence = 23;
		push.m_fundsVersion = 23;
		funds->set_balance(45600);
		page.HandleResult(push);
		Check(firstBalance != page.m_funds[0]->text(), "Row sequence hid newer funds");
		CAccountService::CResult older;
		older.m_requestId = page.m_snapshotId;
		older.m_type = _TyRequest::TRADE_FUNDS_QUERY;
		older.m_accountIndex = push.m_accountIndex;
		older.m_data.mutable_counter_reply()->set_watermark(19);
		older.m_data.mutable_counter_reply()->mutable_funds()->set_balance(90000);
		QString latest = page.m_funds[0]->text();
		page.HandleResult(older);
		Check(latest == page.m_funds[0]->text(), "Older funds reply replaced a push");
		page.m_accountTableView->SelectRowId(secondId);
		Check("--" == page.m_funds[0]->text(), "Account switch retained previous funds");
		page.HandleResult(push);
		Check("--" == page.m_funds[0]->text(), "Push for previous account updated selected funds");
		page.m_operationId = 99;
		CAccountService::CResult failure;
		failure.m_requestId = 99;
		failure.m_error = "Account operation failed";
		page.HandleResult(failure);
		CAccountService::CResult refresh;
		refresh.m_requestId = 100;
		refresh.m_type = _TyRequest::TRADE_ACCOUNT_LIST_QUERY;
		page.HandleResult(refresh);
		Check("Account operation failed" == page.m_notice->text(), "Background refresh erased the operation error");
		page.m_accounts = { first, second };
		page.m_accounts[1].set_state(request::ACCOUNT_CONNECTED);
		page.RefreshRows();
		page.m_accountTableView->SelectRowId(secondId);
		before = requests.size();
		QTimer::singleShot(0, [&page]()
		{
			page.m_accounts.erase(page.m_accounts.begin() + 1);
			page.RefreshRows();
			for (QWidget* widget : QApplication::topLevelWidgets())
			{
				CMessageDialog* question = dynamic_cast<CMessageDialog*>(widget);
				if (nullptr != question)
				{
					question->accept();
				}
			}
		});
		page.m_accountTableView->TriggerAction(page.m_accountTableView->model()->index(page.m_accountTableView->currentIndex().row(), 6), "disconnect");
		for (std::size_t index = before; index < requests.size(); ++index)
		{
			Check(_TyRequest::TRADE_ACCOUNT_DISCONNECT != requests[index].GetType(), "Removed account disconnected after modal refresh");
		}
	}
};

void TestKeyboardSprite()
{
	std::vector<CSecurity> selected;
	CKeyboardSprite sprite;
	QWidget* titleBar = sprite.findChild<QWidget*>("keyboardSpriteTitle");
	QLabel* title = nullptr == titleBar ? nullptr : titleBar->findChild<QLabel*>();
	Check(nullptr != title && QStringLiteral("键盘精灵") == title->text(), "Keyboard sprite title changed");
	QPushButton* close = sprite.findChild<QPushButton*>("keyboardSpriteClose");
	Check(nullptr != close && QSize(32, 26) == close->size() && QSize(16, 16) == close->iconSize() && !close->icon().isNull() && QStringLiteral("关闭") == close->toolTip(), "Keyboard close button differs from main window close button");
	sprite.SetSecurities({ CSecurity("600000", "Alpha", Exchange::sse), CSecurity("600000", "Beta", Exchange::szse) });
	QObject::connect(&sprite, &CKeyboardSprite::SecuritySelected, &sprite, [&selected](const CSecurity& security)
	{
		selected.push_back(security);
	});
	sprite.Open("600");
	CUITable* table = sprite.findChild<CUITable*>("keyboardSpriteResults");
	Check(nullptr != table && 2 == table->ResultCount(), "Keyboard search lost matching securities");
	_TyDataRowId betaId = 0;
	for (int row = 0; row < table->ResultCount(); ++row)
	{
		if ("Beta" == table->model()->index(row, 1).data().toString())
		{
			betaId = table->model()->index(row, 1).data(TableRowIdRole).toULongLong();
		}
	}
	Check(0 != betaId, "Keyboard result has no stable identity");
	table->setSortingEnabled(true);
	table->sortByColumn(1, Qt::DescendingOrder);
	table->SelectRowId(betaId);
	QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
	QLineEdit* search = sprite.findChild<QLineEdit*>("keyboardSpriteSearch");
	Check(nullptr != search && search->isClearButtonEnabled(), "Keyboard search clear button changed");
	QApplication::sendEvent(search, &enter);
	Check(1 == selected.size() && Exchange::szse == selected.back().m_hq, "Keyboard confirmation used displayed row number");
	sprite.Open("600");
	CTableOperation activate;
	activate.m_kind = TableOperationKind::Activate;
	activate.m_generation = table->DataModel()->GetView().GetSourceId();
	activate.m_rowId = betaId;
	table->selectRow(1);
	table->OperationRequested(activate);
	Check(2 == selected.size() && Exchange::szse == selected.back().m_hq, "Activation ignored message row identity");
	sprite.Open("no-match");
	table->OperationRequested(activate);
	Check(2 == selected.size(), "Hidden stale search result was activated");
}

int main(int argc, char** argv)
{
	qInstallMessageHandler([](QtMsgType type, const QMessageLogContext&, const QString& message)
	{
		std::cerr << message.toStdString() << '\n';
		if (QtFatalMsg == type)
		{
			std::_Exit(2);
		}
	});
	QApplication app(argc, argv);
	int fontId = QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyh.ttc");
	if (0 <= fontId)
	{
		app.setFont(QFont(QFontDatabase::applicationFontFamilies(fontId).front(), 10));
	}
	request::StrategyInfo strategy = Strategy();
	std::string error;
	Check(CStrategyService::ValidateStrategy(strategy, error), "Default moving average rejected");
	(*strategy.mutable_parameters())["short_window"] = "20";
	Check(!CStrategyService::ValidateStrategy(strategy, error), "Equal windows accepted");
	(*strategy.mutable_parameters())["short_window"] = "-1";
	Check(!CStrategyService::ValidateStrategy(strategy, error), "Negative window accepted");
	(*strategy.mutable_parameters())["short_window"] = "18446744073709551616";
	Check(!CStrategyService::ValidateStrategy(strategy, error), "Overflow window accepted");
	strategy.clear_parameters();
	(*strategy.mutable_parameters())["long_window"] = "100001";
	Check(!CStrategyService::ValidateStrategy(strategy, error),
		"Unsupported indicator window accepted");
	(*strategy.mutable_parameters())["long_window"] = "100000";
	Check(CStrategyService::ValidateStrategy(strategy, error),
		"Maximum indicator window rejected");
	strategy.clear_parameters();
	(*strategy.mutable_parameters())["typo"] = "5";
	Check(!CStrategyService::ValidateStrategy(strategy, error), "Unknown parameter accepted");
	strategy.clear_parameters();
	strategy.mutable_subscriptions(0)->set_exchange("sse");
	Check(!CStrategyService::ValidateStrategy(strategy, error), "Invalid exchange accepted");
	strategy = Strategy();
	*strategy.add_subscriptions() = strategy.subscriptions(0);
	Check(!CStrategyService::ValidateStrategy(strategy, error), "Duplicate subscription accepted");
	strategy = Strategy();

	request::TradeAccountRecord primary;
	primary.set_broker_id(1);
	primary.set_account("000123");
	primary.set_site("primary");
	request::TradeAccountRecord secondary = primary;
	secondary.set_site("secondary");
	Check(AccountIndex(primary) == AccountIndex(secondary), "Access node changed account identity");
	secondary.set_broker_id(2);
	Check(AccountIndex(primary) != AccountIndex(secondary), "Broker account domains merged");
	_TyAccountIndex identity;
	Check(DecodeAccount(EncodeAccount(AccountIndex(primary)), identity) && identity == AccountIndex(primary), "Binary account identity did not round trip");
	request::StrategyInfo binding;
	SetAccountIdentity(identity, binding);
	Check(binding.site().empty() && IsAccountValid(AccountIndex(binding)), "Strategy binding requires access node");
	request::TradeCounterReply fundsReply;
	SetAccountIdentity(identity, fundsReply);
	SetAccountIdentity(identity, *fundsReply.mutable_funds());
	Check(AccountIndex(primary) == AccountIndex(fundsReply) && AccountIndex(primary) == AccountIndex(fundsReply.funds()), "Funds identity depends on access node");
	CRequest identityRequest;
	WriteAccountIdentity(identity, identityRequest);
	_TyAccountIndex requestIdentity;
	Check(identityRequest.GetExtraData("site").empty() && ReadAccountIdentity(identityRequest, requestIdentity) && identity == requestIdentity, "Request identity requires access node");

	CLoginService loginService;
	CStrategyService service;
	CHQService marketService;
	CAccountService accountService;
	CWatchlistService watchlistService;
	CTraderServices services{ loginService, service, marketService, accountService, watchlistService };
	pStrategyService = &service;
	service.SetTraderCenter(&center);
	service.Initialize();
	service.QueryStrategies();
	service.QueryRuntime();
	CRequest oldConfig = Last(_TyRequest::STRATEGY_QUERY);
	CRequest oldRuntime = Last(_TyRequest::STRATEGY_RUNTIME_QUERY);
	std::size_t count = requests.size();
	service.QueryStrategies();
	service.QueryRuntime();
	Check(count == requests.size(), "Polling did not deduplicate requests");
	CRequest mutation;
	mutation.SetType(_TyRequest::STRATEGY_ADD);
	mutation.SetId(999);
	Reply(mutation);
	ConfigReply(oldConfig, strategy);
	RuntimeReply(oldRuntime, 3);
	Check(!service.IsCacheValid() && !service.IsRuntimeValid(), "Old response made invalidated cache valid");
	Check(oldConfig.GetId() != Last(_TyRequest::STRATEGY_QUERY).GetId(), "Fresh config query lost");
	Check(oldRuntime.GetId() != Last(_TyRequest::STRATEGY_RUNTIME_QUERY).GetId(), "Fresh runtime query lost");
	ConfigReply(Last(_TyRequest::STRATEGY_QUERY), strategy);
	RuntimeReply(Last(_TyRequest::STRATEGY_RUNTIME_QUERY), 7);
	Check(service.IsCacheValid() && service.IsRuntimeValid(), "Fresh caches not committed");
	Check(service.CanModifyStrategy(42), "Stopped strategy cannot be edited");
	for (int state = 0; 8 >= state; ++state)
	{
		service.QueryRuntime();
		RuntimeReply(Last(_TyRequest::STRATEGY_RUNTIME_QUERY), state);
		Check(((1 == state) || (7 == state)) == service.CanModifyStrategy(42), "Unsafe runtime edit policy");
	}
	service.QueryRuntime();
	RuntimeReply(Last(_TyRequest::STRATEGY_RUNTIME_QUERY), 7, 1);
	Check(!service.CanModifyStrategy(42), "Active orders allowed modification");
	Check(0 == service.ModifyStrategy(strategy), "Service bypassed runtime guard");
	service.QueryStrategies();
	CRequest disconnectedQuery = Last(_TyRequest::STRATEGY_QUERY);
	stateHandlers.front()(SessionState::Disconnected, "disconnect");
	ConfigReply(disconnectedQuery, strategy);
	Check(!service.IsCacheValid(), "Disconnected response revived cache");
	sendSuccess = false;
	Check(!service.QueryStrategies(), "Transport failure not reported");
	sendSuccess = true;
	service.QueryStrategies();
	ConfigReply(Last(_TyRequest::STRATEGY_QUERY), strategy);
	Check(service.IsCacheValid(), "Failed send blocked retry");
	service.QueryRuntime();
	CRequest timeout = Last(_TyRequest::STRATEGY_RUNTIME_QUERY);
	timeout.SetErrorInfo(1, "timeout");
	Reply(timeout);
	Check(!service.IsRuntimeValid(), "Timeout kept runtime valid");
	service.QueryRuntime();
	RuntimeReply(Last(_TyRequest::STRATEGY_RUNTIME_QUERY), 7);
	Check(service.CanModifyStrategy(42), "Timeout blocked runtime retry");

	request::TradeAccountRecord account;
	account.set_broker_id(1);
	account.set_broker_name("Broker A");
	account.set_site("site");
	account.set_account("000123");
	account.set_name("same name");
	account.set_state(request::ACCOUNT_CONNECTED);
	accounts.emplace_back(account);
	account.set_broker_id(2);
	account.set_broker_name("Broker B");
	accounts.emplace_back(account);
	CStrategyEditDialog dialog(services);
	dialog.SetStrategy(strategy);
	Check("000123" == dialog.GetStrategy().account(), "Account leading zeros lost");
	Check(1 == dialog.GetStrategy().broker_id(), "Wrong broker selected");
	Check(dialog.GetStrategy().site().empty(), "Strategy persisted access node as identity");
	bool detailedLabel = false;
	for (QComboBox* combo : dialog.findChildren<QComboBox*>())
	{
		if (combo->currentText().contains("Broker A"))
		{
			detailedLabel = combo->currentText().contains("000123");
		}
	}
	Check(detailedLabel, "Account identity not displayed");
	accounts.front().set_site("secondary");
	accountEvents.Notify({});
	QApplication::processEvents();
	Check(1 == dialog.GetStrategy().broker_id() && "000123" == dialog.GetStrategy().account(), "Access node change lost strategy account selection");

	accounts.erase(accounts.begin());
	accountEvents.Notify({});
	QApplication::processEvents();
	Check(1 == dialog.GetStrategy().broker_id(), "Missing account silently rebound");
	CloseWarning();
	QMetaObject::invokeMethod(&dialog, "OnAccept", Qt::DirectConnection);
	Check(QDialog::Accepted != dialog.result(), "Missing account accepted");
	accounts.insert(accounts.begin(), account);
	accounts.front().set_broker_id(1);
	QLineEdit* longWindow = dialog.findChild<QLineEdit*>("strategy_long_window");
	Check(nullptr != longWindow, "Moving average window input missing");
	longWindow->setText("2");
	CloseWarning();
	QMetaObject::invokeMethod(&dialog, "OnAccept", Qt::DirectConnection);
	Check(QDialog::Accepted != dialog.result(), "Invalid windows closed dialog");
	longWindow->setText("20");
	QMetaObject::invokeMethod(&dialog, "OnAccept", Qt::DirectConnection);
	Check(QDialog::Accepted == dialog.result(), "Valid dialog did not accept");
	CViewStrategySettings view;
	view.Initialize(services);
	view.show();
	view.findChild<QTabWidget*>("strategyTabs")->setCurrentIndex(1);
	(*strategy.mutable_parameters())["buy_mode"] = "quantity";
	(*strategy.mutable_parameters())["buy_value"] = "100";
	(*strategy.mutable_parameters())["short_window"] = "5";
	(*strategy.mutable_parameters())["long_window"] = "20";
	ConfigReply(Last(_TyRequest::STRATEGY_QUERY), strategy);
	std::string detailsJson = R"({"dashboard":{"performance":{"positions":[{"symbol":"600000.SSE","quantity":100,"cost":100050,"value":120000,"today":29800,"today_base":200100}],"trades":2,"realized":9850,"market":120000,"floating":19950,"total":29800,"today":29800,"win_rate":100},"logs":[{"level":"INFO","text":"策略启动","time":1000}]}})";
	if (qEnvironmentVariableIsSet("STRATEGY_FIXTURE"))
	{
		QFile file(qEnvironmentVariable("STRATEGY_FIXTURE"));
		Check(file.open(QFile::ReadOnly), "Missing engine fixture");
		detailsJson = file.readAll().toStdString();
	}
	RuntimeReply(Last(_TyRequest::STRATEGY_RUNTIME_QUERY), 3, 0, detailsJson);
	QApplication::processEvents();
	QPushButton* deleteButton = view.findChild<QPushButton*>("deleteButton");
	Check(deleteButton->isEnabled(), "Delete button unavailable after fresh snapshots");
	CTradeAccountUiTests::CheckStrategies(view);
	QLineEdit* strategySearch = view.findChild<QLineEdit*>("searchEdit");
	CUITable* instances = view.findChild<CUITable*>("instancesTable");
	QTabWidget* details = view.findChild<QTabWidget*>("detailsTabs");
	Check(view.findChild<QPushButton*>("pauseButton")->isEnabled() && !view.findChild<QPushButton*>("startButton")->isEnabled() && !view.findChild<QPushButton*>("modifyButton")->isEnabled(), "Running strategy controls");
	Check(3 == details->count() && 6 == instances->model()->columnCount(), "Invalid strategy dashboard layout");
	Check(1 <= instances->model()->index(0, 4).data().toInt(), "Missing subscription count");
	strategySearch->setText(QString::fromStdString(strategy.subscriptions(0).security()));
	Check(1 == instances->ResultCount(), "Security search lost after column split");
	strategySearch->setText("浦发银行");
	Check(1 == instances->ResultCount(), "Name search failed");
	strategySearch->clear();
	if (qEnvironmentVariableIsSet("STRATEGY_DARK"))
	{
		QPalette palette = app.palette();
		palette.setColor(QPalette::Window, QColor("#101a2a"));
		palette.setColor(QPalette::Base, QColor("#131f32"));
		palette.setColor(QPalette::Button, QColor("#162438"));
		palette.setColor(QPalette::Mid, QColor("#344560"));
		palette.setColor(QPalette::Text, Qt::white);
		palette.setColor(QPalette::WindowText, Qt::white);
		palette.setColor(QPalette::ButtonText, Qt::white);
		palette.setColor(QPalette::Highlight, QColor("#1e3e81"));
		palette.setColor(QPalette::PlaceholderText, QColor("#718ba0"));
		app.setPalette(palette);
		view.setProperty("darkTheme", true);
		UIStyle::Refresh(view);
	}
	QComboBox* status = view.findChild<QComboBox*>("statusCombo");
	status->setCurrentText("已停止");
	Check(0 == instances->ResultCount(), "Running instance remained in stopped filter");
	status->setCurrentText("运行中");
	Check(1 == instances->ResultCount(), "Running instance missing in status filter");
	status->setCurrentIndex(0);
	instances->SelectRowId(42);
	view.resize(990, 640);
	QApplication::processEvents();
	Check(view.findChild<QSplitter*>("detailSplitter")->sizes()[1] > 240, "Detail panel collapsed");
	view.resize(1170, 780);
	view.show();
	Check(Qt::Horizontal == view.findChild<QSplitter*>("detailSplitter")->orientation(), "Wrong split");
	Check(8 == details->findChildren<QLabel*>("strategySectionTitle").size(), "Missing strategy detail headings");
	Check(8 == details->findChildren<QFrame*>("strategySectionAccent").size(), "Missing strategy heading accents");
	for (int page = 0; page < 3; ++page)
	{
		details->setCurrentIndex(page);
		QApplication::processEvents();
		if (qEnvironmentVariableIsSet("STRATEGY_PREVIEW"))
		{
			view.grab().save(qEnvironmentVariable("STRATEGY_PREVIEW") + QString("/stage%1.png").arg(page));
		}
	}
	Check("+298.00" == view.findChild<QLabel*>("strategyMetric0")->text() && "+298.00" == view.findChild<QLabel*>("strategyMetric11")->text(), "Inconsistent strategy P&L");
	Check(2 == view.findChild<QTableWidget*>("strategyPositions")->rowCount(), "Position or summary missing");
	Check(view.findChild<QTextBrowser*>("strategyLogs")->toPlainText().contains("策略启动"), "Missing engine log");
	service.QueryRuntime();
	RuntimeReply(Last(_TyRequest::STRATEGY_RUNTIME_QUERY), 7, 0, detailsJson);
	QApplication::processEvents();
	strategySearch->setText("no matching strategy");
	Check("--" == view.findChild<QLabel*>("strategyMetric0")->text(), "Hidden strategy retained performance");
	Check(0 == instances->ResultCount() && !deleteButton->isEnabled(), "Strategy filter left an actionable hidden selection");
	strategySearch->clear();
	instances->SelectRowId(42);
	Check(deleteButton->isEnabled(), "Strategy selection did not recover after filtering");
	count = requests.size();
	QTimer::singleShot(0, [&service, &strategy]()
	{
		// A query refresh replaces the vector during the confirmation's nested event loop.
		request::StrategyInfo replacement = strategy;
		replacement.set_strategy_id(84);
		service.QueryStrategies();
		ConfigReply(Last(_TyRequest::STRATEGY_QUERY), replacement);
		QApplication::processEvents();
		for (QWidget* widget : QApplication::topLevelWidgets())
		{
			CMessageDialog* question = dynamic_cast<CMessageDialog*>(widget);
			if (nullptr != question)
			{
				question->accept();
			}
		}
		CloseWarning();
	});
	deleteButton->click();
	for (std::size_t index = count; requests.size() > index; ++index)
	{
		Check(_TyRequest::STRATEGY_DELETE != requests[index].GetType(), "Deleted a replaced strategy after modal refresh");
	}
	// Queued notifications must render the latest cache, even when invalidated before delivery.
	service.QueryStrategies();
	ConfigReply(Last(_TyRequest::STRATEGY_QUERY), strategy);
	service.Invalidate();
	QApplication::processEvents();
	Check(!view.findChild<QPushButton*>("modifyButton")->isEnabled(), "Queued config notification revived stale edit button");
	CTradeAccountUiTests::Run(services);
	TestKeyboardSprite();
	std::cout << "Strategy management regression tests passed\n";
	return 0;
}
