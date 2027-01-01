#include "CDebugBar.h"
#include "../CUIStyle.h"
#include <QAction>
#include <QBoxLayout>
#include <QCheckBox>
#include <QCloseEvent>
#include <QHeaderView>
#include <QLabel>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QSplitter>
#include <QTabBar>
#include <QTableView>
#include <QToolButton>

CDebugBar::CDebugBar(QMainWindow& host) : QDockWidget("DebugBar", &host), m_host(host)
{
	setObjectName("DebugBar");
	setAllowedAreas(Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea);
	toggleViewAction()->setVisible(false);
	toggleViewAction()->setEnabled(false);
	setContextMenuPolicy(Qt::PreventContextMenu);
	BuildTitle();
	BuildPanel();
	UIStyle::Apply(*this, ":/styles/debug-bar.qss");
	connect(this, &QDockWidget::dockLocationChanged, this, [this]()
	{
		Arrange();
	});
	connect(this, &QDockWidget::topLevelChanged, this, [this](bool floating)
	{
		QString hint = floating ? "恢复停靠" : "独立悬浮";
		m_positions[2]->setToolTip(hint);
		m_positions[2]->setAccessibleName(hint);
		Arrange();
	});
	connect(&m_timer, &QTimer::timeout, this, &CDebugBar::Tick);
}

CDebugBar::~CDebugBar()
{
	if (m_running)
	{
		DebugBar::Stop();
	}
}

void CDebugBar::BuildTitle()
{
	QWidget* grip = new QWidget(this);
	grip->setObjectName("grip");
	grip->setFixedHeight(40);
	QHBoxLayout* layout = new QHBoxLayout(grip);
	layout->setContentsMargins(10, 7, 6, 7);
	QLabel* name = new QLabel("⠿  DebugBar", grip);
	name->setAttribute(Qt::WA_TransparentForMouseEvents);
	layout->addWidget(name, 1);
	QStringList hints{ "右侧停靠", "底部停靠", "独立悬浮", "关闭并清空 (Ctrl+Alt+Shift+D)" };
	QStringList paths{ ":/debugbar/layout-sidebar-right.svg", ":/debugbar/layout-sidebar-bottom.svg", ":/debugbar/window-pop-out.svg" };
	for (int i = 0; i < 4; ++i)
	{
		QToolButton* button = new QToolButton(grip);
		button->setFixedSize(26, 26);
		button->setIconSize(QSize(18, 18));
		button->setToolTip(hints[i]);
		button->setAccessibleName(hints[i]);
		layout->addWidget(button);
		if (3 == i)
		{
			button->setObjectName("quit");
			UIStyle::SetupWindowButton(*button, ":/ai/x.svg", QColor("#90bdee"), UIStyle::WindowButtonHoverDark);
			connect(button, &QToolButton::clicked, this, &QWidget::close);
			continue;
		}
		m_positions[i] = button;
		button->setCheckable(true);
		QString path = paths[i];
		QString activePath = 2 == i ? QStringLiteral(":/debugbar/window-pop-in.svg") : path;
		UIStyle::SetupWindowButton(*button, path, QColor("#90bdee"), UIStyle::WindowButtonHoverDark);
		connect(button, &QToolButton::toggled, button, [button, path, activePath](bool checked)
		{
			UIStyle::SetupWindowButton(*button, checked ? activePath : path, checked ? QColor("#006fff") : QColor("#90bdee"), UIStyle::WindowButtonHoverDark);
		});
		connect(button, &QToolButton::clicked, this, [this, i]()
		{
			if (2 == i && isFloating())
			{
				setFloating(false);
				return;
			}
			Place(0 == i ? Qt::RightDockWidgetArea : (1 == i ? Qt::BottomDockWidgetArea : Qt::NoDockWidgetArea));
		});
	}
	setTitleBarWidget(grip);
}

void CDebugBar::BuildPanel()
{
	QWidget* panel = new QWidget(this);
	QVBoxLayout* body = new QVBoxLayout(panel);
	body->setContentsMargins(0, 0, 0, 0);
	body->setSpacing(0);
	QWidget* tools = new QWidget(panel);
	tools->setObjectName("tools");
	m_tools = new QHBoxLayout(tools);
	m_tools->setContentsMargins(10, 7, 10, 7);
	QHBoxLayout* filters = new QHBoxLayout;
	filters->setSpacing(10);
	QStringList labels{ "发送", "接收", "日志", "Debug", "行情推送", "心跳" };
	QStringList colors{ "#63b0ff", "#45ddbe", "#f0bc68" };
	for (int i = 0; i < 6; ++i)
	{
		QCheckBox* check = new QCheckBox(labels[i], tools);
		m_checks[i] = check;
		check->setChecked(i < 3);
		if (i < 3)
		{
			check->setStyleSheet("color:" + colors[i]);
		}
		if (i >= 4)
		{
			check->setToolTip("勾选后逐条采集，取消即停采并隐藏已有记录");
		}
		filters->addWidget(check);
		connect(check, &QCheckBox::toggled, this, &CDebugBar::Filter);
	}
	filters->addStretch();
	m_tools->addLayout(filters);
	QHBoxLayout* actions = new QHBoxLayout;
	actions->addStretch();
	m_follow = new QCheckBox("自动滚动", tools);
	m_follow->setChecked(true);
	actions->addWidget(m_follow);
	QPushButton* clear = new QPushButton("清空", tools);
	actions->addWidget(clear);
	m_tools->addLayout(actions);
	body->addWidget(tools);
	m_split = new QSplitter(Qt::Vertical, panel);
	m_split->setHandleWidth(2);
	m_split->setChildrenCollapsible(false);
	body->addWidget(m_split, 1);
	m_table = new QTableView(m_split);
	m_table->setModel(&m_model);
	m_table->setShowGrid(false);
	m_table->setAlternatingRowColors(true);
	m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
	m_table->setSelectionMode(QAbstractItemView::SingleSelection);
	m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_table->setWordWrap(false);
	m_table->verticalHeader()->hide();
	m_table->verticalHeader()->setDefaultSectionSize(29);
	QHeaderView* header = m_table->horizontalHeader();
	header->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	header->setSectionResizeMode(3, QHeaderView::Stretch);
	header->setMinimumSectionSize(48);
	m_table->setColumnWidth(0, 126);
	m_table->setColumnWidth(1, 68);
	m_table->setColumnWidth(2, 64);
	m_table->setColumnWidth(4, 274);
	m_table->setColumnWidth(5, 90);
	QWidget* info = new QWidget(m_split);
	QVBoxLayout* details = new QVBoxLayout(info);
	details->setContentsMargins(0, 0, 0, 0);
	details->setSpacing(0);
	QWidget* caption = new QWidget(info);
	caption->setObjectName("caption");
	QHBoxLayout* top = new QHBoxLayout(caption);
	top->setContentsMargins(12, 0, 6, 0);
	m_title = new QLabel(caption);
	m_title->setTextFormat(Qt::PlainText);
	m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	top->addWidget(m_title, 1);
	m_tabs = new QTabBar(caption);
	m_tabs->setExpanding(false);
	m_tabs->setDrawBase(false);
	m_tabs->addTab("请求");
	m_tabs->addTab("响应");
	m_tabs->addTab("日志");
	top->addWidget(m_tabs);
	details->addWidget(caption);
	m_detail = new QPlainTextEdit(info);
	m_detail->setReadOnly(true);
	m_detail->setPlaceholderText("选择记录查看脱敏明细");
	details->addWidget(m_detail);
	m_split->addWidget(m_table);
	m_split->addWidget(info);
	m_split->setStretchFactor(0, 1);
	m_split->setStretchFactor(1, 0);
	m_split->setSizes({ 500, 220 });
	m_status = new QLabel(panel);
	m_status->setObjectName("status");
	m_status->setFixedHeight(26);
	body->addWidget(m_status);
	setWidget(panel);
	connect(clear, &QPushButton::clicked, this, &CDebugBar::Clear);
	connect(m_tabs, &QTabBar::currentChanged, this, &CDebugBar::Details);
	connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, [this](const QModelIndex& index)
	{
		const DebugRecord* item = m_model.At(index.row());
		if (nullptr != item)
		{
			m_tabs->setCurrentIndex(static_cast<int>(item->m_kind));
		}
		Details();
	});
	connect(m_follow, &QCheckBox::toggled, this, [this](bool on)
	{
		if (on)
		{
			m_table->scrollToBottom();
		}
	});
	QScrollBar* scroll = m_table->verticalScrollBar();
	connect(scroll, &QScrollBar::valueChanged, this, [this, scroll](int value)
	{
		if (!m_refreshing)
		{
			m_follow->setChecked(value >= scroll->maximum());
		}
	});
}

void CDebugBar::Place(Qt::DockWidgetArea area)
{
	QSettings settings("XTrader", "XTrader");
	if (Qt::NoDockWidgetArea == area)
	{
		if (Qt::NoDockWidgetArea == m_host.dockWidgetArea(this))
		{
			m_host.addDockWidget(Qt::RightDockWidgetArea, this);
		}
		setFloating(true);
		if (!restoreGeometry(settings.value("DebugBar/geometry").toByteArray()))
		{
			resize(1000, 600);
			move(m_host.mapToGlobal(m_host.rect().center()) - rect().center());
		}
	}
	else
	{
		if (isFloating())
		{
			setFloating(false);
		}
		m_host.addDockWidget(area, this);
		bool right = Qt::RightDockWidgetArea == area;
		int size = settings.value(right ? "DebugBar/width" : "DebugBar/height", right ? 520 : 320).toInt();
		show();
		QTimer::singleShot(0, this, [this, area, size, right]()
		{
			if (m_running && !isFloating() && area == m_host.dockWidgetArea(this))
			{
				m_host.resizeDocks({ this }, { size }, right ? Qt::Horizontal : Qt::Vertical);
			}
		});
	}
	show();
	Arrange();
}

void CDebugBar::Open()
{
	QSettings settings("XTrader", "XTrader");
	int area = settings.value("DebugBar/area", int(Qt::RightDockWidgetArea)).toInt();
	m_running = true;
	for (int i = 0; i < 6; ++i)
	{
		m_checks[i]->setChecked(i < 3);
	}
	m_follow->setChecked(true);
	Clear();
	Place(0 == area ? Qt::NoDockWidgetArea : (Qt::BottomDockWidgetArea == area ? Qt::BottomDockWidgetArea : Qt::RightDockWidgetArea));
	m_timer.start(100);
}

void CDebugBar::closeEvent(QCloseEvent* ev)
{
	if (m_running)
	{
		m_running = false;
		m_timer.stop();
		DebugBar::Stop();
		m_model.Clear();
		Details();
		m_status->clear();
		QSettings settings("XTrader", "XTrader");
		Qt::DockWidgetArea area = isFloating() ? Qt::NoDockWidgetArea : m_host.dockWidgetArea(this);
		settings.setValue("DebugBar/area", int(area));
		if (isFloating())
		{
			settings.setValue("DebugBar/geometry", saveGeometry());
		}
		else if (Qt::RightDockWidgetArea == area)
		{
			settings.setValue("DebugBar/width", width());
		}
		else
		{
			settings.setValue("DebugBar/height", height());
		}
	}
	QDockWidget::closeEvent(ev);
}

void CDebugBar::resizeEvent(QResizeEvent* ev)
{
	QDockWidget::resizeEvent(ev);
	Arrange();
}

void CDebugBar::Arrange()
{
	if (nullptr == m_detail)
	{
		return;
	}
	bool floating = isFloating();
	bool bottom = !floating && Qt::BottomDockWidgetArea == m_host.dockWidgetArea(this);
	m_positions[0]->setChecked(!floating && !bottom);
	m_positions[1]->setChecked(bottom);
	m_positions[2]->setChecked(floating);
	m_tools->setDirection(width() < 620 ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
	Qt::Orientation direction = bottom && width() >= 820 ? Qt::Horizontal : Qt::Vertical;
	if (direction != m_split->orientation())
	{
		m_split->setOrientation(direction);
		m_split->setSizes(Qt::Horizontal == direction ? QList<int>{ width() - 465, 465 } : QList<int>{ height() - 330, 220 });
	}
	m_table->setColumnHidden(4, width() - (Qt::Horizontal == direction ? 465 : 0) < 750);
}

void CDebugBar::Filter()
{
	std::array<bool, 6> filters{};
	for (int i = 0; i < 6; ++i)
	{
		filters[i] = m_checks[i]->isChecked();
	}
	DebugBar::SetCapture(filters[4], filters[5]);
	m_refreshing = true;
	m_model.Filter(filters);
	Details();
	if (m_follow->isChecked())
	{
		m_table->scrollToBottom();
	}
	m_refreshing = false;
}

void CDebugBar::Clear()
{
	DebugBar::Start();
	m_model.Clear();
	Filter();
	Tick();
}

void CDebugBar::Details()
{
	int row = m_table->currentIndex().row();
	const DebugRecord* selected = m_model.At(row);
	if (nullptr == selected)
	{
		m_title->setText("明细");
		m_detail->clear();
		return;
	}
	m_title->setText(DebugKind::Log == selected->m_kind ? selected->m_module : QString("#%1   %2").arg(selected->m_id).arg(selected->m_event));
	const DebugRecord* item = m_model.Related(row, static_cast<DebugKind>(m_tabs->currentIndex()));
	if (nullptr == item)
	{
		m_detail->setPlainText("暂无关联记录");
		return;
	}
	m_detail->setPlainText(item->m_detail);
}

void CDebugBar::Tick()
{
	std::vector<DebugRecord> batch = DebugBar::TakeBatch();
	if (!batch.empty())
	{
		m_refreshing = true;
		const DebugRecord* selected = m_model.At(m_table->currentIndex().row());
		bool refresh = false;
		if (nullptr != selected && 0 != selected->m_pair)
		{
			for (const auto& item : batch)
			{
				if (item.m_pair == selected->m_pair)
				{
					refresh = true;
				}
			}
		}
		m_model.Append(std::move(batch));
		if (refresh)
		{
			Details();
		}
		if (m_follow->isChecked())
		{
			m_table->scrollToBottom();
		}
		m_refreshing = false;
	}
	m_status->setText(QString("<span style='color:#45ddbe'>● 正在记录</span>　　 %1　　 丢弃 %2").arg(m_model.Counts()).arg(DebugBar::Dropped()));
}
