#include "CServerSiteDialog.h"
#include "ui_CServerSiteDialog.h"

#include <QIntValidator>
#include "CMessageDialog.h"
#include <QPushButton>

CServerSiteDialog::CServerSiteDialog(const CHostInfo& site, Mode mode, QWidget* pParent) : CStandardDialog(pParent), ui(new Ui::CServerSiteDialogClass()), m_site(site)
{
	SetupDialog(*ui);
	bool readOnly = Mode::View == mode;
	setWindowTitle(readOnly ? "查看站点" : (Mode::Edit == mode ? "修改站点" : "新增站点"));
	ui->titleLabel->setText(windowTitle());
	ui->nameEdit->setText(QString::fromStdString(site.m_strName));
	ui->hostEdit->setText(QString::fromStdString(site.m_strHost));
	ui->portEdit->setText(QString::number(0 < site.m_nPort ? site.m_nPort : 8601));
	ui->portEdit->setValidator(new QIntValidator(1, 65535, ui->portEdit));
	for (QLineEdit* pEdit : { ui->nameEdit, ui->hostEdit, ui->portEdit })
	{
		pEdit->setFrame(false);
		pEdit->setReadOnly(readOnly);
		CSinglePixelBorder::Install(*pEdit);
	}
	if (readOnly)
	{
		ui->loginButton->hide();
		ui->cancelButton->setText("关闭");
		ui->cancelButton->setFocus();
		return;
	}
	connect(ui->loginButton, &QPushButton::clicked, this, &CServerSiteDialog::AcceptSite);
}

CServerSiteDialog::~CServerSiteDialog()
{
	delete ui;
}

const CHostInfo& CServerSiteDialog::GetSite() const
{
	return m_site;
}

void CServerSiteDialog::AcceptSite()
{
	QString name = ui->nameEdit->text().trimmed();
	QString host = ui->hostEdit->text().trimmed();
	if (name.isEmpty() || host.isEmpty())
	{
		CMessageDialog::Show(this, "主站名称和地址不能为空。", "保存失败");
		return;
	}

	bool portValid = false;
	int port = ui->portEdit->text().toInt(&portValid);
	if (!portValid || 1 > port || 65535 < port)
	{
		CMessageDialog::Show(this, "端口必须是 1 到 65535 之间的数字。", "端口错误");
		return;
	}

	m_site.m_strName = name.toStdString();
	m_site.m_strHost = host.toStdString();
	m_site.m_nPort = static_cast<unsigned int>(port);
	accept();
}
