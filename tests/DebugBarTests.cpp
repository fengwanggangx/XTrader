#include "../XTrader/system/CBootLoader.h"
#include "../XTrader/components/CMainWindow.h"
#include "../XTrader/components/debugbar/CDebugBar.h"
#include "../XTrader/log/CLogger.h"
#include <QApplication>
#include <QCheckBox>
#include <QPlainTextEdit>
#include <QSettings>
#include <QPushButton>
#include <QTableView>
#include <QToolButton>
#include <QtTest/QTest>
#include <cstdio>

namespace
{
	class SettingsGuard
	{
	public:
		SettingsGuard()
		{
			m_settings.beginGroup("DebugBar");
			for (const auto& key : m_settings.childKeys())
			{
				m_saved.insert(key, m_settings.value(key));
			}
			m_settings.remove("");
		}
		~SettingsGuard()
		{
			m_settings.remove("");
			for (const auto& key : m_saved.keys())
			{
				m_settings.setValue(key, m_saved.value(key));
			}
		}

	private:
		QSettings m_settings{ "Mary", "Mary" };
		QVariantMap m_saved;
	};

	void SendShortcut(QWidget& widget, Qt::KeyboardModifiers modifiers)
	{
		widget.activateWindow();
		QTest::qWait(100);
		QTest::keyClick(&widget, Qt::Key_D, modifiers);
		QTest::qWait(300);
	}

	void Toggle(QWidget& widget)
	{
		SendShortcut(widget, Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier);
	}

	void Check(bool ok, const char* message)
	{
		std::fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", message);
		if (!ok)
		{
			throw std::runtime_error(message);
		}
	}
} // namespace

int main(int argc, char** argv)
{
	QApplication app(argc, argv);
	SettingsGuard guard;
	CLogger::Initialize("debug-tests");
	CBootLoader boot;
	try
	{
		Check(boot.Initialize(), "initialize offline services");
		CMainWindow window(boot.GetServices(), "");
		window.resize(1600, 910);
		window.show();
		Check(!DebugBar::IsEnabled(), "disabled at startup");
		SendShortcut(window, Qt::ControlModifier | Qt::AltModifier);
		Check(!DebugBar::IsEnabled(), "old shortcut ignored");
		Toggle(window);
		QDockWidget* dock = window.findChild<QDockWidget*>("DebugBar");
		Check(nullptr != dock && dock->isVisible() && DebugBar::IsEnabled(), "shortcut opens panel");
		QMainWindow* host = qobject_cast<QMainWindow*>(dock->parentWidget());
		Check(nullptr != host && Qt::RightDockWidgetArea == host->dockWidgetArea(dock), "right dock");
		Check(!host->isWindow() && dock->window() == &window && host->centralWidget()->isVisible() && host->width() >= 800, "dock and market share main window");
		QWidget* status = window.findChild<QWidget*>("globalStatusBar");
		Check(nullptr != status && status->isVisible() && status->width() == window.width() && status->mapTo(&window, QPoint()).y() > dock->mapTo(&window, dock->rect().bottomLeft()).y(), "right dock above full-width status bar");
		QTableView* table = dock->findChild<QTableView*>();
		QList<QCheckBox*> checks = dock->findChildren<QCheckBox*>();
		Check(7 == checks.size() && !checks[4]->isChecked() && !checks[5]->isChecked(), "capture defaults");
		CRequest push;
		push.SetType(_TyRequest::MARKET_DEPTH_PUSH);
		push.SetId(0);
		CRequest heartbeat;
		heartbeat.SetType(_TyRequest::HEARTBEAT);
		DebugBar::Record(push, DebugKind::Receive, 1);
		DebugBar::Record(heartbeat, DebugKind::Send, 1);
		CRequest req;
		req.SetId(383);
		req.SetType(_TyRequest::MARKET_SECTOR_CONSTITUENTS_QUERY);
		req.SetExtraData("token", "secret-value");
		req.SetExtraData("sector_code", "BK100");
		DebugBar::Record(req, DebugKind::Send, 1);
		QTest::qWait(35);
		DebugBar::Record(req, DebugKind::Receive, 1);
		CLogger::Write(Level::Info, md::modules::global, "loaded sectors");
		CLogger::Write(Level::Debug, md::modules::global, "password=secret-value");
		QTest::qWait(400);
		Check(3 == table->model()->rowCount(), "ordinary rows and log sink");
		table->selectRow(1);
		QPlainTextEdit* detail = dock->findChild<QPlainTextEdit*>();
		Check(detail->toPlainText().contains("ms") && !detail->toPlainText().contains("secret-value"), "pair timing and redaction");
		window.grab().save("right.png");
		checks[3]->click();
		Check(4 == table->model()->rowCount(), "debug filter");
		table->selectRow(3);
		Check(!detail->toPlainText().contains("secret-value"), "log redaction");
		checks[4]->click();
		DebugBar::Record(push, DebugKind::Receive, 1);
		DebugBar::Record(push, DebugKind::Receive, 1);
		DebugBar::Record(heartbeat, DebugKind::Send, 1);
		QTest::qWait(220);
		Check(6 == table->model()->rowCount(), "market only");
		checks[4]->click();
		Check(4 == table->model()->rowCount(), "hide retained market rows");
		DebugBar::Record(push, DebugKind::Receive, 1);
		checks[5]->click();
		DebugBar::Record(heartbeat, DebugKind::Send, 1);
		checks[4]->click();
		QTest::qWait(220);
		Check(7 == table->model()->rowCount(), "independent heartbeat and no backfill");
		table->selectRow(1);
		QList<QToolButton*> buttons = dock->titleBarWidget()->findChildren<QToolButton*>();
		for (QToolButton* button : buttons)
		{
			Check(QSize(26, 26) == button->size() && QSize(18, 18) == button->iconSize(), "title button dimensions");
			QEvent leave(QEvent::Leave);
			QApplication::sendEvent(button, &leave);
			qint64 normal = button->icon().cacheKey();
			QEnterEvent enter(QPointF(1, 1), QPointF(1, 1), QPointF(1, 1));
			QApplication::sendEvent(button, &enter);
			Check(normal != button->icon().cacheKey(), "title hover icon");
			QApplication::sendEvent(button, &leave);
			Check(normal == button->icon().cacheKey(), "title icon restored");
		}
		buttons[1]->click();
		QTest::qWait(400);
		Check(Qt::BottomDockWidgetArea == host->dockWidgetArea(dock), "bottom dock");
		window.grab().save("bottom.png");
		std::fprintf(stderr, "Bottom geometry %d x %d\n", dock->width(), dock->height());
		Check(dock->window() == &window && dock->width() > 800 && dock->height() > 200, "bottom geometry");
		Check(status->isVisible() && status->width() == window.width() && dock->width() == window.width() && status->mapTo(&window, status->rect().bottomLeft()).y() < dock->mapTo(&window, QPoint()).y(), "full-width bottom dock below status bar");
		buttons[2]->click();
		QTest::qWait(300);
		Check(dock->isFloating(), "floating");
		Check(status->isVisible() && status->mapTo(&window, status->rect().bottomLeft()).y() == window.rect().bottom(), "floating restores status bar");
		dock->grab().save("float.png");
		Check(buttons[2]->isChecked(), "pop-in icon selected");
		buttons[2]->click();
		QTest::qWait(300);
		Check(!dock->isFloating() && Qt::BottomDockWidgetArea == host->dockWidgetArea(dock) && buttons[1]->isChecked() && !buttons[2]->isChecked(), "pop in restores bottom dock");
		buttons[2]->click();
		QTest::qWait(300);
		Check(dock->isFloating(), "pop out again");
		Toggle(*dock);
		Check(!DebugBar::IsEnabled() && dock->isHidden() && 0 == table->model()->rowCount(), "floating shortcut stops and clears");
		Toggle(window);
		Check(DebugBar::IsEnabled() && 0 == table->model()->rowCount() && !checks[4]->isChecked() && !checks[5]->isChecked(), "reopen empty");
		CSession session;
		Check(!session.SendRequest(req), "reject offline request");
		QTest::qWait(200);
		Check(2 == table->model()->rowCount(), "session records send and rejection");
		dock->findChild<QPushButton*>()->click();
		Check(0 == table->model()->rowCount() && DebugBar::IsEnabled(), "clear while recording");
		buttons[0]->click();
		QTest::qWait(300);
		Check(!dock->isFloating() && Qt::RightDockWidgetArea == host->dockWidgetArea(dock), "reattach");
		Check(status->isVisible() && status->width() == window.width() && status->mapTo(&window, QPoint()).y() > dock->mapTo(&window, dock->rect().bottomLeft()).y(), "reattached status bar");
		QTest::mouseDClick(dock->titleBarWidget(), Qt::LeftButton, Qt::NoModifier, QPoint(110, 14));
		QTest::qWait(300);
		Check(dock->isFloating(), "double click title detaches");
		QTest::mouseDClick(dock->titleBarWidget(), Qt::LeftButton, Qt::NoModifier, QPoint(110, 14));
		QTest::qWait(300);
		Check(!dock->isFloating(), "double click title reattaches");
		window.findChild<QToolButton*>("lockButton")->click();
		Check(!DebugBar::IsEnabled() && dock->isHidden(), "lock closes");
		Toggle(window);
		Check(!DebugBar::IsEnabled(), "locked shortcut blocked");
		window.close();
	}
	catch (const std::exception& error)
	{
		std::fprintf(stderr, "%s\n", error.what());
		return 1;
	}
	return 0;
}
