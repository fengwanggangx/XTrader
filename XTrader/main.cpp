#include "common/defines.h"
#include "components/CLoginWindow.h"
#include "components/CMainWindow.h"
#include "log/defines_log.h"
#include "system/CBootLoader.h"

#include <QtWidgets/QApplication>
#include <QFont>
#include <QIcon>
#include <QMenu>
#include <qt_windows.h>
#include <memory>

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
	if (3 == argc && "--logout-from" == QByteArray(argv[1]))
	{
		DWORD pid = QByteArray(argv[2]).toUInt();
		if (0 != pid && GetCurrentProcessId() != pid)
		{
			std::unique_ptr<void, decltype(&CloseHandle)> previousProcess(OpenProcess(SYNCHRONIZE, FALSE, pid), &CloseHandle);
			if (nullptr != previousProcess)
			{
				WaitForSingleObject(previousProcess.get(), INFINITE);
			}
		}
	}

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
			CMainWindow mainWindow(boot.GetServices(), loginWindow.TakeUnlockHash());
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
	ThreadPoolPtr->ShutDown();
	MLOG_INFO(md::modules::global, "Application stopped");
	return result;
}
