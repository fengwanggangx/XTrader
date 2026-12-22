#ifndef XTRADER_COMPONENTS_CSERVERSETTINGSDIALOG_H
#define XTRADER_COMPONENTS_CSERVERSETTINGSDIALOG_H

#include "../system/CHostMgr.h"

#include "CStandardDialog.h"

QT_BEGIN_NAMESPACE
namespace Ui
{
	class CServerSettingsDialogClass;
}
QT_END_NAMESPACE

class CServerSettingsDialog final : public CStandardDialog
{
public:
	explicit CServerSettingsDialog(QWidget* pParent = nullptr);
	~CServerSettingsDialog() override;

private:
	void LoadSites();
	void UpdateButtons();
	void OpenSite(bool readOnly);
	void OnAutoFastestToggled(bool checked);
	void AddSite();
	void RemoveSite();
	void AcceptSelection();

	Ui::CServerSettingsDialogClass* ui{ nullptr };
};

#endif
