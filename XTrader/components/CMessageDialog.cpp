#include "CMessageDialog.h"
#include "CSinglePixelBorder.h"
#include "CUIStyle.h"
#include "ui_CMessageDialog.h"
#include <QMouseEvent>
#include <QTextDocument>
#include <QWindow>

bool CMessageDialog::Show(QWidget* parent, const QString& message, const QString& title, Mode mode)
{
	CMessageDialog dialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
	Ui::CMessageDialog ui;
	ui.setupUi(&dialog);
	dialog.setProperty("standardDialog", true);
	UIStyle::Apply(dialog, ":/styles/trade-account-login.qss");
	dialog.setWindowTitle(title);
	ui.titleLabel->setTextFormat(Qt::PlainText);
	ui.titleLabel->setText(title);
	ui.titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	ui.titleLabel->setToolTip(title);
	ui.titleFrame->installEventFilter(&dialog);
	ui.titleLabel->installEventFilter(&dialog);
	CSinglePixelBorder::Install(dialog);
	CSinglePixelBorder::Install(*ui.titleFrame, 0.0, Qt::BottomEdge);
	CSinglePixelBorder::Install(*ui.divider, 0.0, Qt::TopEdge);

	bool confirm = Mode::Confirm == mode;
	ui.cancelButton->setVisible(confirm);
	if (confirm)
	{
		ui.loginButton->setText("是");
		CSinglePixelBorder::Install(*ui.cancelButton, 4.0);
	}
	QPushButton* defaultButton = confirm ? ui.cancelButton : ui.loginButton;
	defaultButton->setDefault(true);
	defaultButton->setFocus();
	connect(ui.closeButton, &QPushButton::clicked, &dialog, &QDialog::reject);
	connect(ui.cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
	connect(ui.loginButton, &QPushButton::clicked, &dialog, &QDialog::accept);

	ui.messageText->setFrameShape(QFrame::NoFrame);
	ui.messageText->setFocusPolicy(Qt::NoFocus);
	ui.messageText->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	ui.messageText->setPlainText(message);
	ui.messageText->ensurePolished();
	QTextDocument* document = ui.messageText->document();
	document->setDocumentMargin(0);
	document->setTextWidth(230);
	int height = qCeil(document->size().height());
	int margin = qMax(20, (88 - height) / 2);
	ui.bodyLayout->setContentsMargins(20, margin, 20, margin);
	ui.messageText->setFixedHeight(qBound(88, height + 40, 320) - 2 * margin);
	dialog.setFixedSize(272, ui.rootLayout->sizeHint().height());
	return QDialog::Accepted == dialog.exec();
}

bool CMessageDialog::eventFilter(QObject* object, QEvent* ev)
{
	if (QEvent::MouseButtonPress == ev->type())
	{
		QMouseEvent* mouse = static_cast<QMouseEvent*>(ev);
		QWindow* window = windowHandle();
		if ((Qt::LeftButton == mouse->button()) && (nullptr != window))
		{
			return window->startSystemMove();
		}
	}
	return QDialog::eventFilter(object, ev);
}
