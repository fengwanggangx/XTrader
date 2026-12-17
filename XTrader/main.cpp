#include "components/CLoginWindow.h"
#include "components/CMainWindow.h"
#include "log/defines_log.h"
#include "system/CBootLoader.h"

#include <QtWidgets/QApplication>
#include <QFont>
#include <QIcon>
#include <QMenu>

namespace
{
	class CMenuStyleFilter final : public QObject
	{
	protected:
		bool eventFilter(QObject* object, QEvent* ev) override
		{
			if (QEvent::Polish == ev->type())
			{
				QMenu* menu = qobject_cast<QMenu*>(object);
				if (nullptr != menu)
				{
					menu->setWindowFlag(Qt::NoDropShadowWindowHint);
				}
			}
			return false;
		}
	};
} // namespace

int main(int argc, char* argv[])
{
	QApplication application(argc, argv);
	QFont appFont = QApplication::font();
	appFont.setFamily(QStringLiteral("Microsoft YaHei UI"));
	QApplication::setFont(appFont);

	CMenuStyleFilter menuStyleFilter;
	application.installEventFilter(&menuStyleFilter);
	application.setApplicationName(QStringLiteral("XTrader"));
	application.setWindowIcon(QIcon(":/branding/xtrader-app-icon.ico"));
	CLogger::Initialize("xtrader");
	MLOG_INFO(md::modules::global, "Application starting");
	CBootLoader boot;
	if (!boot.Initialize())
	{
		GLOBAL_LOG_ERR("{}", boot.GetLastError());
		return boot.GetErrorCode();
	}

	if (!boot.Run())
	{
		GLOBAL_LOG_ERR("{}", boot.GetLastError());
		return boot.GetErrorCode();
	}

	int result = 0;
	{
		LoginWindow loginWindow(boot.GetServices());
		if (QDialog::Accepted == loginWindow.exec())
		{
			CMainWindow mainWindow(boot.GetServices());
			mainWindow.show();
			result = application.exec();
			boot.Stop();
		}
		else
		{
			boot.Stop();
		}
	}
	boot.Finalize();
	MLOG_INFO(md::modules::global, "Application stopped");
	return result;
}
