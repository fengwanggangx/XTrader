#include "CServerSettingsDialog.h"
#include "CUIStyle.h"
#include "CTradeActionButton.h"
#include "CServerSiteDialog.h"
#include "ui_CServerSettingsDialog.h"

#include <QApplication>
#include <QElapsedTimer>
#include "CMessageDialog.h"
#include <QPushButton>
#include <QTcpSocket>
#include <limits>
#include <exception>

namespace
{
	QString MakeSiteText(const CHostInfo& site)
	{
		QString siteText = QStringLiteral("%1 (%2:%3)").arg(QString::fromStdString(site.m_strName), QString::fromStdString(site.m_strHost)).arg(site.m_nPort);
		return siteText;
	}
} // namespace

CServerSettingsDialog::CServerSettingsDialog(QWidget* pParent) : CStandardDialog(pParent), ui(new Ui::CServerSettingsDialogClass())
{
	SetupDialog(*ui, UIStyle::Load(":/styles/server-settings.qss"));
	SetupCombo(*ui->siteCombo);
	for (QPushButton* pButton : { ui->viewButton, ui->addButton, ui->editButton, ui->removeButton })
	{
		CSinglePixelBorder::Install(*pButton, 4.0);
	}
	QColor iconColor("#52769F");
	ui->viewButton->setIcon(CTradeActionButton::MakeIcon(":/strategy/mail-opened.svg", iconColor));
	ui->addButton->setIcon(CTradeActionButton::MakeIcon(":/strategy/circle-plus.svg", iconColor));
	ui->editButton->setIcon(CTradeActionButton::MakeIcon(":/strategy/pencil.svg", iconColor));
	ui->removeButton->setIcon(CTradeActionButton::MakeIcon(":/strategy/trash.svg", iconColor));
	ui->autoFastestCheck->setChecked(CHostMgr::InstanceRef().IsConnectFast());
	connect(ui->siteCombo, &QComboBox::currentIndexChanged, this, &CServerSettingsDialog::UpdateButtons);
	connect(ui->viewButton, &QPushButton::clicked, this, [this]()
	{
		OpenSite(true);
	});
	connect(ui->editButton, &QPushButton::clicked, this, [this]()
	{
		OpenSite(false);
	});
	connect(ui->autoFastestCheck, &QCheckBox::toggled, this, &CServerSettingsDialog::OnAutoFastestToggled);
	connect(ui->addButton, &QPushButton::clicked, this, &CServerSettingsDialog::AddSite);
	connect(ui->removeButton, &QPushButton::clicked, this, &CServerSettingsDialog::RemoveSite);
	connect(ui->loginButton, &QPushButton::clicked, this, &CServerSettingsDialog::AcceptSelection);
	LoadSites();
}

CServerSettingsDialog::~CServerSettingsDialog()
{
	delete ui;
}

void CServerSettingsDialog::LoadSites()
{
	ui->siteCombo->clear();
	const auto& hosts = CHostMgr::InstanceRef().GetHosts();
	int activeIndex = -1;
	for (const auto& v : hosts)
	{
		const auto& site = v.second;
		if (site.m_bEnabled && (0 > activeIndex))
		{
			activeIndex = ui->siteCombo->count();
		}
		ui->siteCombo->addItem(MakeSiteText(site), QString::fromStdString(site.m_strKey));
	}
	if (0 < ui->siteCombo->count())
	{
		ui->siteCombo->setCurrentIndex(0 <= activeIndex ? activeIndex : 0);
	}
	UpdateButtons();
}

void CServerSettingsDialog::UpdateButtons()
{
	bool hasSite = 0 <= ui->siteCombo->currentIndex();
	ui->viewButton->setEnabled(hasSite);
	ui->editButton->setEnabled(hasSite);
	ui->removeButton->setEnabled(hasSite);
	ui->autoFastestCheck->setEnabled(0 < ui->siteCombo->count());
	ui->loginButton->setEnabled(hasSite);
}

void CServerSettingsDialog::OpenSite(bool readOnly)
{
	std::string key = ui->siteCombo->currentData().toString().toStdString();
	for (const auto& v : CHostMgr::InstanceRef().GetHosts())
	{
		const auto& site = v.second;
		if (key == site.m_strKey)
		{
			CServerSiteDialog dialog(site, readOnly ? CServerSiteDialog::Mode::View : CServerSiteDialog::Mode::Edit, this);
			if (QDialog::Accepted != dialog.exec() || readOnly)
			{
				return;
			}
			const CHostInfo& updated = dialog.GetSite();
			try
			{
				if (CHostMgr::InstanceRef().Modify(updated))
				{
					ui->siteCombo->setItemText(ui->siteCombo->currentIndex(), MakeSiteText(updated));
					return;
				}
			}
			catch (const std::exception&)
			{
				CMessageDialog::Show(this, "无法写入 ini/system.ini。", "修改失败");
				return;
			}
			CMessageDialog::Show(this, "请检查站点信息及配置文件写入权限。", "修改失败");
			return;
		}
	}
}

void CServerSettingsDialog::OnAutoFastestToggled(bool checked)
{
	CHostMgr::InstanceRef().SetConnectFast(checked);
}

void CServerSettingsDialog::AddSite()
{
	CHostInfo site;
	site.m_strKey = CHostMgr::InstanceRef().Key();
	site.m_bEnabled = true;
	CServerSiteDialog dialog(site, CServerSiteDialog::Mode::Add, this);
	if (QDialog::Accepted != dialog.exec())
	{
		return;
	}
	const CHostInfo& newSite = dialog.GetSite();
	try
	{
		CHostMgr::InstanceRef().Add(newSite);
	}
	catch (const std::exception&)
	{
		CMessageDialog::Show(this, "无法写入 ini/system.ini。", "新增失败");
		return;
	}
	LoadSites();
	ui->siteCombo->setCurrentIndex(ui->siteCombo->findData(QString::fromStdString(newSite.m_strKey)));
}

void CServerSettingsDialog::RemoveSite()
{
	QString siteId = ui->siteCombo->currentData().toString();
	if (siteId.isEmpty())
	{
		return;
	}
	if (!CMessageDialog::Show(this, "确定删除当前站点？", "删除站点", CMessageDialog::Mode::Confirm))
	{
		return;
	}
	try
	{
		CHostMgr::InstanceRef().Remove(siteId.toStdString());
	}
	catch (const std::exception&)
	{
		CMessageDialog::Show(this, "无法删除当前站点。", "删除失败");
		return;
	}
	LoadSites();
}

void CServerSettingsDialog::AcceptSelection()
{
	QString siteKey = ui->siteCombo->currentData().toString();
	if (siteKey.isEmpty())
	{
		CMessageDialog::Show(this, "请选择一个有效站点。", "保存失败");
		return;
	}
	try
	{
		if (!CHostMgr::InstanceRef().SetActiveHost(siteKey.toStdString()))
		{
			CMessageDialog::Show(this, "无法保存当前选中站点，请检查配置文件写入权限。", "保存失败");
			return;
		}
	}
	catch (const std::exception&)
	{
		CMessageDialog::Show(this, "无法写入 ini/system.ini。", "保存失败");
		return;
	}
	accept();
}
