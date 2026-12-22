#ifndef XTRADER_COMPONENTS_CSERVERSITEDIALOG_H
#define XTRADER_COMPONENTS_CSERVERSITEDIALOG_H

#include "../system/CHostMgr.h"
#include "CStandardDialog.h"

QT_BEGIN_NAMESPACE
namespace Ui
{
	class CServerSiteDialogClass;
}
QT_END_NAMESPACE

class CServerSiteDialog final : public CStandardDialog
{
public:
	enum class Mode
	{
		View,
		Add,
		Edit
	};

	explicit CServerSiteDialog(const CHostInfo& site, Mode mode, QWidget* pParent = nullptr);
	~CServerSiteDialog() override;

	const CHostInfo& GetSite() const;

private:
	void AcceptSite();

	Ui::CServerSiteDialogClass* ui{ nullptr };
	CHostInfo m_site;
};

#endif
