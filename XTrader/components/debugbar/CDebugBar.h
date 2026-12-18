#pragma once
#include "CDebugBarModel.h"
#include <QDockWidget>
#include <QTimer>

class QMainWindow;
class QCheckBox;
class QTabBar;
class QLabel;
class QPlainTextEdit;
class QSplitter;
class QTableView;
class QBoxLayout;
class QToolButton;

class CDebugBar final : public QDockWidget
{
public:
	explicit CDebugBar(QMainWindow& host);
	~CDebugBar() override;
	void Open();

private:
	void Tick();
	void Clear();
	void Filter();
	void Details();
	void Arrange();
	void BuildTitle();
	void BuildPanel();
	void Place(Qt::DockWidgetArea area);
	void resizeEvent(QResizeEvent* ev) override;
	void closeEvent(QCloseEvent* ev) override;

	QMainWindow& m_host;
	QTimer m_timer;
	CDebugBarModel m_model;
	QTabBar* m_tabs{ nullptr };
	QLabel* m_title{ nullptr };
	QLabel* m_status{ nullptr };
	QSplitter* m_split{ nullptr };
	QTableView* m_table{ nullptr };
	QCheckBox* m_follow{ nullptr };
	QBoxLayout* m_tools{ nullptr };
	QPlainTextEdit* m_detail{ nullptr };
	std::array<QCheckBox*, 6> m_checks{};
	std::array<QToolButton*, 3> m_positions{};
	bool m_refreshing{ false };
	bool m_running{ false };
};
