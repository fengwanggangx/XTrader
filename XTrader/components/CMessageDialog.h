#pragma once

#include <QDialog>

namespace Ui
{
	class CMessageDialog;
}

class CMessageDialog final : public QDialog
{
public:
	enum class Mode
	{
		Notice,
		Confirm
	};

	static bool Show(QWidget* parent, const QString& message, const QString& title = QStringLiteral("提示"), Mode mode = Mode::Notice);
	static QString GetMultiLineText(QWidget* parent, const QString& title, const QString& prompt);

private:
	CMessageDialog(QWidget* parent, Ui::CMessageDialog& ui, const QString& title);
	bool eventFilter(QObject* object, QEvent* ev) override;
};
