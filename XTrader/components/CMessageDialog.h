#pragma once

#include <QDialog>

class CMessageDialog final : public QDialog
{
public:
	enum class Mode
	{
		Notice,
		Confirm
	};

	static bool Show(QWidget* parent, const QString& message, const QString& title = QStringLiteral("提示"), Mode mode = Mode::Notice);

private:
	using QDialog::QDialog;
	bool eventFilter(QObject* object, QEvent* ev) override;
};
