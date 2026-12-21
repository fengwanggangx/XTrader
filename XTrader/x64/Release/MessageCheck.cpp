#include "CMessageDialog.h"
#include <QApplication>
#include <QPushButton>
#include <QTextEdit>
#include <QScrollBar>
#include <QTimer>
#include <QKeyEvent>
#include <cstdio>
#include <QFontDatabase>

int main(int argc, char** argv)
{
	QApplication app(argc, argv);
	int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyh.ttc");
	if (0 <= font)
	{
		app.setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(), 9));
	}
	bool ok = true;
	for (int i = 0; i < 6; ++i)
	{
		QString text = 5 == i ? QString("长文本\n").repeated(100) : QString(0 == i ? "已从自选中删除" : "断开此交易账户可能影响其他正在使用该账户的用户。确定断开吗？");
		QTimer::singleShot(10, [&]()
		{
			QWidget* dialog = QApplication::activeModalWidget();
			QPushButton* primary = dialog->findChild<QPushButton*>("loginButton");
			QPushButton* secondary = dialog->findChild<QPushButton*>("cancelButton");
			QTextEdit* body = dialog->findChild<QTextEdit*>();
			bool confirm = 0 != i;
			ok &= (confirm ? "确认" : "提示") == dialog->windowTitle() && text == body->toPlainText();
			ok &= (confirm ? "是" : "关闭") == primary->text() && "否" == secondary->text() && confirm == secondary->isVisible();
			ok &= confirm ? secondary->isDefault() : primary->isDefault();
			ok &= (5 == i) == (0 < body->verticalScrollBar()->maximum());
			dialog->grab().save(QString("check%1.png").arg(i));
			if (2 == i)
			{
				secondary->click();
			}
			else if (3 == i)
			{
				dialog->findChild<QPushButton*>("closeButton")->click();
			}
			else if (4 == i || 5 == i)
			{
				QKeyEvent ev(QEvent::KeyPress, 4 == i ? Qt::Key_Escape : Qt::Key_Return, Qt::NoModifier);
				QApplication::sendEvent(dialog, &ev);
			}
			else
			{
				primary->click();
			}
		});
		bool result = 0 == i ? CMessageDialog::Show(nullptr, text) : CMessageDialog::Show(nullptr, text, "确认", CMessageDialog::Mode::Confirm);
		ok &= (i < 2) == result;
		printf("case %d result %d ok %d\n", i, result, ok);
	}
	return ok ? 0 : 1;
}

