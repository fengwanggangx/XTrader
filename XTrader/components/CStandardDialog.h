#pragma once
#include "CSinglePixelBorder.h"
#include "CUIStyle.h"
#include <QAbstractItemView>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QWindow>

class CStandardDialog : public QDialog
{
protected:
	explicit CStandardDialog(QWidget* pParent) : QDialog(pParent, Qt::Dialog | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
	{
	}

	template <class TUi>
	void SetupDialog(TUi& ui, const QString& strExtraStyle = {})
	{
		ui.setupUi(this);
		m_pTitleFrame = ui.titleFrame;
		m_pTitleLabel = ui.titleLabel;
		m_pTitleFrame->installEventFilter(this);
		m_pTitleLabel->installEventFilter(this);
		UIStyle::SetupWindowButton(*ui.closeButton);
		connect(ui.closeButton, &QPushButton::clicked, this, &QDialog::reject);
		connect(ui.cancelButton, &QPushButton::clicked, this, &QDialog::reject);
		setProperty("standardDialog", true);
		setStyleSheet(UIStyle::Load(":/styles/trade-account-login.qss") + strExtraStyle);
		CSinglePixelBorder::Install(*this);
		CSinglePixelBorder::Install(*ui.titleFrame, 0.0, Qt::BottomEdge);
		CSinglePixelBorder::Install(*ui.divider, 0.0, Qt::TopEdge);
		CSinglePixelBorder::Install(*ui.cancelButton, 4.0);
	}

	static void SetupCombo(QComboBox& combo)
	{
		CSinglePixelBorder::Install(combo);
		combo.setFrame(false);
		combo.setItemDelegate(new CComboItemDelegate(combo));
		combo.view()->setFrameShape(QFrame::NoFrame);
		QFrame* pPopup = qobject_cast<QFrame*>(combo.view()->parentWidget());
		if (nullptr != pPopup)
		{
			pPopup->setFrameShape(QFrame::NoFrame);
		}
		CSinglePixelBorder::Install(*combo.view());
	}

	bool eventFilter(QObject* pObject, QEvent* pEvent) override
	{
		if (((m_pTitleFrame == pObject) || (m_pTitleLabel == pObject)) &&
			(QEvent::MouseButtonPress == pEvent->type()))
		{
			QMouseEvent* pMouse = static_cast<QMouseEvent*>(pEvent);
			if ((Qt::LeftButton == pMouse->button()) && (nullptr != windowHandle()))
			{
				return windowHandle()->startSystemMove();
			}
		}
		return QDialog::eventFilter(pObject, pEvent);
	}

private:
	class CComboItemDelegate final : public QStyledItemDelegate
	{
	public:
		explicit CComboItemDelegate(QComboBox& combo) : QStyledItemDelegate(combo.view()), m_combo(combo)
		{
		}

		QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
		{
			QSize size = QStyledItemDelegate::sizeHint(option, index);
			size.setHeight(m_combo.height());
			return size;
		}

	private:
		QComboBox& m_combo;
	};

	QWidget* m_pTitleFrame{ nullptr };
	QWidget* m_pTitleLabel{ nullptr };
};
