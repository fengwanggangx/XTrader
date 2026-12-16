#include "CSecurityChartPanel.h"
#include "../chart/CChartDrawingController.h"
#include "ui_CSecurityChartPanel.h"
#include <QActionGroup>
#include <QLabel>
#include <QMenu>
#include <QStackedWidget>
#include <QToolButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QUrl>

namespace
{
	QToolButton* Button(QHBoxLayout* row, const QString& text)
	{
		QToolButton* button = new QToolButton(row->parentWidget());
		button->setText(text);
		button->setFixedSize(28 + text.size() * 12, CSecurityChartPanel::TabThickness);
		row->addWidget(button);
		return button;
	}
	QMenu* Menu(QToolButton* button)
	{
		QMenu* menu = new QMenu(button);
		button->setMenu(menu);
		button->setPopupMode(QToolButton::InstantPopup);
		return menu;
	}
} // namespace

CSecurityChartPanel::CSecurityChartPanel(QWidget* parent) : QWidget(parent)
{
	Ui::CSecurityChartPanel ui;
	ui.setupUi(this);
	QScrollArea* area = new QScrollArea(this);
	area->setFrameShape(QFrame::NoFrame);
	area->setWidgetResizable(true);
	area->setFixedHeight(TabThickness);
	area->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	QScrollBar* bar = area->horizontalScrollBar();
	connect(bar, &QScrollBar::rangeChanged, area, [area, bar](int minimum, int maximum)
	{
		area->setFixedHeight(TabThickness + (minimum < maximum ? bar->sizeHint().height() : 0));
	});
	QWidget* tools = new QWidget(area);
	tools->setObjectName("chartTools");
	area->setWidget(tools);
	QHBoxLayout* row = new QHBoxLayout(tools);
	row->setContentsMargins(4, 0, 4, 0);
	row->setSpacing(2);
	m_tools = new QStackedWidget(tools);
	row->addWidget(m_tools, 1);
	ui.body->addWidget(area);
	m_title = new QLabel(this);
	m_title->setObjectName("chartTitle");
	m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	m_retry = new QToolButton(this);
	m_retry->setText("重试");
	m_retry->hide();
	QHBoxLayout* title = new QHBoxLayout();
	title->addWidget(m_title, 1);
	title->addWidget(m_retry);
	ui.body->addLayout(title);
	m_curve = new CUICurve(this);
	m_curve->SetDetail();
	ui.body->addWidget(m_curve, 1);
	for (int i = 0; i < 2; ++i)
	{
		QWidget* page = new QWidget(m_tools);
		m_tools->addWidget(page);
		QHBoxLayout* periods = new QHBoxLayout(page);
		periods->setContentsMargins(0, 0, 0, 0);
		periods->setSpacing(0);
		QStringList names = 0 == i ? QStringList{ "当日", "五日" } : QStringList{ "日K", "周K", "月K", "季K", "年K", "1分", "5分", "15分", "30分", "60分" };
		CurveMode modes[] = { CurveMode::Day, CurveMode::Week, CurveMode::Month, CurveMode::Quarter, CurveMode::Year, CurveMode::Minute1, CurveMode::Minute5, CurveMode::Minute15, CurveMode::Minute30, CurveMode::Minute60 };
		for (int j = 0; j < names.size(); ++j)
		{
			QToolButton* button = Button(periods, names[j]);
			button->setFixedWidth(49);
			button->setProperty("period", static_cast<int>(modes[j]));
			button->setCheckable(true);
			button->setAutoExclusive(true);
			button->setChecked(0 == j);
			connect(button, &QToolButton::clicked, this, [this, i, j, mode = modes[j]]()
			{
				if (0 == i)
				{
					SetDays(0 == j ? 1 : 5);
				}
				else
				{
					SetMode(mode);
				}
			});
		}
		periods->addStretch();
	}
	m_average = Button(row, "均价线");
	m_average->setCheckable(true);
	m_average->setChecked(true);
	connect(m_average, &QToolButton::toggled, m_curve, &CUICurve::SetAverageVisible);
	m_adjust = Button(row, "不复权");
	QMenu* adjust = Menu(m_adjust);
	QAction* raw = adjust->addAction("不复权");
	raw->setCheckable(true);
	raw->setChecked(true);
	raw->setEnabled(false);
	for (const QString& name : QStringList{ "前复权", "后复权" })
	{
		adjust->addAction(name)->setEnabled(false);
	}
	m_adjust->setToolTip("行情源当前仅提供不复权数据");
	QMenu* indicator = Menu(Button(row, "指标"));
	m_indicator = indicator;
	for (int i = 0; i < 5; ++i)
	{
		QAction* action = indicator->addAction(QStringList{ "MA5", "MA10", "MA20", "MA60", "MACD" }[i]);
		action->setCheckable(true);
		action->setChecked(true);
		connect(action, &QAction::toggled, this, [this, i](bool enabled)
		{
			if (4 == i)
			{
				m_macd[CurveMode::Intraday == m_curve->GetMode() ? 0 : 1] = enabled;
			}
			m_curve->SetIndicator(i, enabled);
		});
	}
	m_drawing = new CChartDrawingController(*m_curve, this);
	QMenu* draw = Menu(Button(row, "画线"));
	QStringList actions = { "选择 / 移动", "趋势线", "水平线", "垂直线", "矩形", "删除选中", "清空" };
	for (int i = 0; i < actions.size(); ++i)
	{
		draw->addAction(actions[i], this, [this, i]()
		{
			m_drawing->Command(i);
		});
	}
	m_full = Button(row, "全屏");
	m_full->setFixedWidth(85);
}

void CSecurityChartPanel::Bind(CMarketChartController& chart, const CSecurity& security, const QString& user)
{
	m_controller = &chart;
	m_key = QString::fromLatin1(QUrl::toPercentEncoding(user)) + "/" + QString::fromStdString(security.String());
	m_curve->SetHongKong(Exchange::hkex == security.m_hq);
	connect(m_retry, &QToolButton::clicked, &chart, &CMarketChartController::Refresh);
	connect(&chart, &CMarketChartController::StateChanged, this, [this](const QString& text, const QString& detail)
	{
		m_title->setText(text);
		m_title->setToolTip(detail);
		m_retry->setVisible(!text.isEmpty() && !text.startsWith("正在"));
	});
	connect(&chart, &CMarketChartController::BarsChanged, this, [this, name = QString::fromStdString(security.m_strName)](CurveMode mode, const std::vector<CMarketBar>& bars)
	{
		if (mode != m_curve->GetMode() || bars.empty())
		{
			return;
		}
		m_curve->SetBars(bars);
		m_drawing->Refresh();
		m_title->setText(name + "    " + m_curve->Legend());
		m_retry->hide();
	});
}

void CSecurityChartPanel::SetDays(int days)
{
	m_days = days;
	SetMode(CurveMode::Intraday);
}

void CSecurityChartPanel::SetMode(CurveMode mode)
{
	bool time = CurveMode::Intraday == mode;
	if (!time)
	{
		m_candle = mode;
	}
	m_tools->setCurrentIndex(time ? 0 : 1);
	if (!time)
	{
		for (QToolButton* button : m_tools->currentWidget()->findChildren<QToolButton*>())
		{
			if (button->property("period").toInt() == static_cast<int>(mode))
			{
				button->setChecked(true);
			}
		}
	}
	QList<QAction*> actions = m_indicator->actions();
	for (int i = 0; i < 4; ++i)
	{
		actions[i]->setVisible(!time);
	}
	QSignalBlocker blocker(actions[4]);
	actions[4]->setChecked(m_macd[time ? 0 : 1]);
	m_title->setText("等待行情");
	m_retry->hide();
	m_average->setVisible(time);
	m_adjust->setVisible(!time);
	m_curve->Clear();
	m_curve->SetMode(mode);
	m_curve->SetIndicator(4, m_macd[time ? 0 : 1]);
	m_curve->SetIntradayDays(m_days);
	m_drawing->SetKey(m_key + QString("/%1/%2/none").arg(static_cast<int>(mode)).arg(time ? m_days : 0));
	if (time)
	{
		m_controller->SetIntradayDays(m_days);
	}
	else
	{
		m_controller->RequestHistory(mode);
	}
}

CUICurve& CSecurityChartPanel::Curve()
{
	return *m_curve;
}
CurveMode CSecurityChartPanel::CandleMode() const
{
	return m_candle;
}
QToolButton* CSecurityChartPanel::FullButton() const
{
	return m_full;
}
bool CSecurityChartPanel::CancelDrawing()
{
	return m_drawing->Cancel();
}
