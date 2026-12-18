#pragma once
#include "../system/CTraderServices.h"

#include "../system/CLoginService.h"
#include "ui_CRegisterDialog.h"

#include "CStandardDialog.h"

class CRegisterDialog final : public CStandardDialog
{
	Q_OBJECT

public:
	explicit CRegisterDialog(CTraderServices& services, QWidget* parent = nullptr);
	~CRegisterDialog() override;

	void SetUser(const QString& user);
	QString User() const;

private slots:
	void Register();

private:
	Ui::CRegisterDialogClass m_ui;
	_TyCallbackId m_callbackId{ 0 };
	bool m_registrationPending{ false };

private:
	CTraderServices* m_pServices{ nullptr };
};
