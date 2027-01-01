#include "CRegisterDialog.h"

#include "../basic/QtCallbackBridge.h"
#include "../system/CHostMgr.h"

#include "CMessageDialog.h"
#include <QPointer>
#include <QPushButton>

#include <optional>
#include <utility>

CRegisterDialog::CRegisterDialog(CTraderServices& services, QWidget* parent) : CStandardDialog(parent)
{
	m_pServices = &services;
	SetupDialog(m_ui);
	for (QLineEdit* pEdit : { m_ui.userEdit, m_ui.passwordEdit, m_ui.confirmPasswordEdit })
	{
		pEdit->setFrame(false);
		CSinglePixelBorder::Install(*pEdit);
	}
	connect(m_ui.loginButton, &QPushButton::clicked, this, &CRegisterDialog::Register);
	QPointer<CRegisterDialog> safeThis(this);
	m_callbackId = m_pServices->m_login.Subscribe([safeThis](const AuthEvent& event)
	{
		if (AuthOperation::Register != event.m_operation)
		{
			return;
		}
		PostToQt(safeThis, [event](CRegisterDialog* pSelf)
		{
			if (AuthState::Success == event.m_state)
			{
				pSelf->m_registrationPending = false;
				CMessageDialog::Show(pSelf, QString::fromStdString(event.m_message), "注册成功");
				pSelf->accept();
			}
			else if (AuthState::Failed == event.m_state)
			{
				pSelf->m_registrationPending = false;
				pSelf->m_ui.loginButton->setEnabled(true);
				CMessageDialog::Show(pSelf, QString::fromStdString(event.m_message), "注册失败");
			}
		});
	});
}

CRegisterDialog::~CRegisterDialog()
{
	m_pServices->m_login.Unsubscribe(m_callbackId);
	if (m_registrationPending)
	{
		m_pServices->m_login.Cancel();
	}
}

void CRegisterDialog::SetUser(const QString& user)
{
	m_ui.userEdit->setText(user);
}

QString CRegisterDialog::User() const
{
	return m_ui.userEdit->text().trimmed();
}

void CRegisterDialog::Register()
{
	QString user = User();
	QString password = m_ui.passwordEdit->text();
	if (user.isEmpty() || password.isEmpty())
	{
		CMessageDialog::Show(this, "账号和密码不能为空。", "注册失败");
		return;
	}
	if (password != m_ui.confirmPasswordEdit->text())
	{
		CMessageDialog::Show(this, "两次输入的密码不一致。", "注册失败");
		return;
	}

	std::optional<CHostInfo> site = CHostMgr::InstanceRef().GetActiveHost();
	if (!site.has_value())
	{
		CMessageDialog::Show(this, "没有可用的服务器配置。", "注册失败");
		return;
	}

	m_ui.loginButton->setEnabled(false);
	CAuthParam param;
	param.m_operation = AuthOperation::Register;
	param.m_strUser = user.toStdString();
	param.m_strPassword = password.toStdString();
	param.m_host = std::move(*site);
	m_registrationPending = m_pServices->m_login.Authenticate(param);
}
