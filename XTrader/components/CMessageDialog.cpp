#include "CMessageDialog.h"
#include "CSinglePixelBorder.h"
#include "CUIStyle.h"
#include "ui_CMessageDialog.h"
#include <QMouseEvent>
#include <QTextDocument>
#include <QWindow>

CMessageDialog::CMessageDialog(QWidget* parent, Ui::CMessageDialog& ui, const QString& title)
	: QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
{
	ui.setupUi(this);
	setProperty("standardDialog", true);
	UIStyle::Apply(*this, ":/styles/trade-account-login.qss");
	setWindowTitle(title);
	ui.titleLabel->setTextFormat(Qt::PlainText);
	ui.titleLabel->setText(title);
	ui.titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	ui.titleLabel->setToolTip(title);
	ui.titleFrame->installEventFilter(this);
	ui.titleLabel->installEventFilter(this);
	CSinglePixelBorder::Install(*this);
	CSinglePixelBorder::Install(*ui.titleFrame, 0.0, Qt::BottomEdge);
	CSinglePixelBorder::Install(*ui.divider, 0.0, Qt::TopEdge);
	CSinglePixelBorder::Install(*ui.cancelButton, 4.0);
	ui.closeButton->setIcon(UIStyle::WindowIcon());
	connect(ui.closeButton, &QPushButton::clicked, this, &QDialog::reject);
	connect(ui.cancelButton, &QPushButton::clicked, this, &QDialog::reject);
	connect(ui.loginButton, &QPushButton::clicked, this, &QDialog::accept);
	ui.messageText->setFrameShape(QFrame::NoFrame);
}

bool CMessageDialog::Show(QWidget* parent, const QString& message, const QString& title, Mode mode)
{
	Ui::CMessageDialog ui;
	CMessageDialog dialog(parent, ui, title);
	bool confirm = Mode::Confirm == mode;
	ui.cancelButton->setVisible(confirm);
	if (confirm)
	{
		ui.loginButton->setText("是");
	}
	QPushButton* defaultButton = confirm ? ui.cancelButton : ui.loginButton;
	defaultButton->setDefault(true);
	defaultButton->setFocus();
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

QString CMessageDialog::GetMultiLineText(QWidget* parent, const QString& title, const QString& prompt)
{
	Ui::CMessageDialog ui;
	CMessageDialog dialog(parent, ui, title);
	ui.bodyLayout->setContentsMargins(20, 16, 20, 16);
	ui.bodyLayout->setSpacing(10);
	QLabel* label = new QLabel(prompt, &dialog);
	label->setTextFormat(Qt::PlainText);
	label->setWordWrap(true);
	ui.bodyLayout->insertWidget(0, label);
	ui.messageText->setObjectName("multiLineInput");
	ui.messageText->setAccessibleName(prompt);
	ui.messageText->setReadOnly(false);
	ui.messageText->setAcceptRichText(false);
	ui.messageText->setTabChangesFocus(true);
	ui.messageText->setFocus();
	CSinglePixelBorder::Install(*ui.messageText);
	ui.cancelButton->setText("取消");
	ui.loginButton->setText("确定");
	ui.loginButton->setEnabled(false);
	connect(ui.messageText, &QTextEdit::textChanged, &dialog, [&ui]()
	{
		ui.loginButton->setEnabled(!ui.messageText->toPlainText().trimmed().isEmpty());
	});
	dialog.setFixedSize(380, 300);
	return QDialog::Accepted == dialog.exec() ? ui.messageText->toPlainText().trimmed() : QString();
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
