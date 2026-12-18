#pragma once

#include "CUIStyle.h"
#include <botan/argon2fmt.h>
#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPainter>
#include <QToolButton>
#include <QVBoxLayout>

class CWindowLock final : public QWidget
{
public:
	CWindowLock(QMainWindow& window, QToolButton& button, const QAbstractButton& logout, const QAbstractButton& minimizeButton, const QAbstractButton& closeButton, std::string unlockHash)
		: QWidget(&window), m_window(window), m_lock_button(button), m_unlock_hash(std::move(unlockHash))
	{
		hide();
		m_face_icon.setFixedSize(80, 80);

		m_password.setAccessibleName(tr("密码"));
		m_password.setFixedSize(224, 36);
		m_password.setEchoMode(QLineEdit::Password);
		m_password.setPlaceholderText(tr("输入登录密码，按回车解锁"));
		m_password.setStyleSheet("QLineEdit { background: transparent; color: palette(text); placeholder-text-color: palette(button-text); border: 1px solid #a8bad2; border-radius: 6px; padding: 0 10px; } QLineEdit:focus { border-color: #4d82f9; }");
		m_error.setStyleSheet("color: #b42318;");
		m_error.setFixedHeight(24);

		SetupButton(m_relogin, logout);
		SetupButton(m_minimize, minimizeButton);
		SetupButton(m_close, closeButton);
		m_actions.addStretch();
		m_actions.addWidget(&m_relogin);
		m_actions.addWidget(&m_minimize);
		m_actions.addWidget(&m_close);

		m_layout.setContentsMargins(20, 20, 20, 20);
		m_layout.addSpacing(m_relogin.height());
		m_layout.addStretch();
		m_layout.addWidget(&m_face_icon, 0, Qt::AlignCenter);
		m_layout.addSpacing(18);
		m_layout.addWidget(&m_password, 0, Qt::AlignCenter);
		m_layout.addWidget(&m_error, 0, Qt::AlignCenter);
		m_layout.addStretch();
		m_layout.addLayout(&m_actions);

		connect(&m_minimize, &QToolButton::clicked, &window, &QWidget::showMinimized);
		connect(&m_close, &QToolButton::clicked, &window, &QWidget::close);

		connect(&m_password, &QLineEdit::returnPressed, this, &CWindowLock::TryUnlock);
		connect(&m_password, &QLineEdit::textEdited, &m_error, &QLabel::clear);
	}

	QToolButton* ReloginButton()
	{
		return &m_relogin;
	}

	void Lock()
	{
		setGeometry(m_window.rect());
		QColor faceColor = QApplication::palette().color(QPalette::ButtonText);
		m_face_icon.setPixmap(UIStyle::WindowPixmap(":/images/face-id.svg", faceColor, m_face_icon.size(), devicePixelRatioF()));
		UIStyle::SetupWindowButton(m_relogin, ":/images/logout.svg");
		UIStyle::SetupWindowButton(m_minimize, ":/market/minus.svg");
		UIStyle::SetupWindowButton(m_close);
		m_background = m_window.grab().scaled(size() / 18, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
		m_window.centralWidget()->setEnabled(false);
		m_error.clear();
		show();
		raise();
		m_password.setFocus();
	}

protected:
	void paintEvent(QPaintEvent*) override
	{
		QPainter painter(this);
		painter.setRenderHint(QPainter::SmoothPixmapTransform);
		painter.drawPixmap(rect(), m_background);
		painter.fillRect(rect(), QColor(255, 255, 255, 13));
	}

private:
	static void SetupButton(QToolButton& button, const QAbstractButton& source)
	{
		button.setFixedSize(source.size() * 2);
		button.setIconSize(source.iconSize() * 2);
		QString tooltip = source.toolTip();
		button.setToolTip(tooltip);
		button.setAccessibleName(tooltip);
		button.setStyleSheet("QToolButton { background: transparent; border: none; padding: 0; }");
	}

	void TryUnlock()
	{
		QByteArray password = m_password.text().toUtf8();
		m_password.clear();
		bool valid = !password.isEmpty() && Botan::argon2_check_pwhash(password.data(), password.size(), m_unlock_hash);
		password.fill(0);
		if (!valid)
		{
			m_error.setText(tr("请输入正确的登录密码"));
			m_password.setFocus();
			return;
		}
		hide();
		m_background = QPixmap();
		m_window.centralWidget()->setEnabled(true);
		m_lock_button.setFocus();
	}

	QMainWindow& m_window;
	QToolButton& m_lock_button;
	std::string m_unlock_hash;
	QPixmap m_background;

	QToolButton m_close{ this };
	QToolButton m_relogin{ this };
	QToolButton m_minimize{ this };
	QLabel m_face_icon{ this };
	QLineEdit m_password{ this };
	QLabel m_error{ this };
	QVBoxLayout m_layout{ this };
	QHBoxLayout m_actions;
};
