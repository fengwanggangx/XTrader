#include "CViewSecurity.h"
#include "CSecurityController.h"
#include "CSecurityChartPanel.h"
#include "CSecurityQuotePanel.h"
#include "../CUIStyle.h"
#include "../../system/CLoginService.h"
#include "ui_CViewSecurity.h"
#include <QButtonGroup>
#include <QApplication>
#include <QPainter>
#include <QScrollArea>
#include <QShortcut>
#include <QSplitter>
#include <QToolButton>

namespace
{
	void ApplyDetailStyle(QWidget& content)
	{
		QString style = UIStyle::Load(":/styles/security-detail.qss");
		if (content.property("dark").toBool())
		{
			style.replace("[dark=\"true\"]", "");
		}
		content.setStyleSheet(style);
	}

	QIcon ChartIcon(bool candle)
	{
		QIcon icon;
		for (QIcon::State state : { QIcon::On, QIcon::Off })
		{
			QPixmap image(56, 48);
			image.fill(Qt::transparent);
			QPainter painter(&image);
			painter.setRenderHint(QPainter::Antialiasing);
			painter.setPen(QPen(QIcon::On == state ? QColor("#ecab34") : QColor("#909eae"), 3));
			if (candle)
			{
				for (int i = 0; i < 3; ++i)
				{
					int x = 10 + i * 18;
					int y = 1 == i ? 3 : 11;
					painter.drawLine(x, y, x, y + 31);
					painter.drawRect(x - 4, y + 8, 8, 15);
				}
			}
			else
			{
				painter.drawPolyline(QPolygon{ QPoint(3, 41), QPoint(19, 20), QPoint(30, 30), QPoint(52, 6) });
				painter.drawLine(37, 6, 52, 6);
				painter.drawLine(52, 6, 52, 21);
			}
			painter.end();
			icon.addPixmap(image, QIcon::Normal, state);
		}
		return icon;
	}
} // namespace

CViewSecurity::CViewSecurity(QWidget* parent) : QWidget(parent)
{
	Ui::CViewSecurity ui;
	ui.setupUi(this);
}

void CViewSecurity::Initialize(CTraderServices& services, const CSecurity& security)
{
	if (nullptr != m_content)
	{
		return;
	}
	m_security = security;
	m_content = new QWidget(this);
	m_content->setObjectName("securityDetail");
	m_content->setAttribute(Qt::WA_StyledBackground);
	m_content->setProperty("dark", QApplication::palette().color(QPalette::Window).lightness() < 128);
	ApplyDetailStyle(*m_content);
	m_content->installEventFilter(this);
	layout()->addWidget(m_content);
	QHBoxLayout* body = new QHBoxLayout(m_content);
	body->setContentsMargins(0, 0, 0, 0);
	body->setSpacing(0);
	QWidget* nav = new QWidget(m_content);
	nav->setFixedWidth(64);
	QVBoxLayout* buttons = new QVBoxLayout(nav);
	buttons->setContentsMargins(0, 6, 0, 0);
	QButtonGroup* group = new QButtonGroup(nav);
	m_time = new QToolButton(nav);
	m_time->setText("分时图");
	m_candle = new QToolButton(nav);
	m_candle->setText("K线图");
	for (QToolButton* button : { m_time, m_candle })
	{
		button->setObjectName("chartTab");
		button->setCheckable(true);
		button->setFixedSize(64, 76);
		button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
		button->setIconSize(QSize(28, 24));
		button->setIcon(ChartIcon(button == m_candle));
		group->addButton(button);
		buttons->addWidget(button);
	}
	buttons->addStretch();
	body->addWidget(nav);
	QSplitter* split = new QSplitter(Qt::Horizontal, m_content);
	split->setChildrenCollapsible(false);
	split->setHandleWidth(2);
	body->addWidget(split, 1);
	m_charts = new CSecurityChartPanel(split);
	QScrollArea* scroll = new QScrollArea(split);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setMinimumWidth(300);
	scroll->setMaximumWidth(480);
	CSecurityQuotePanel* quotes = new CSecurityQuotePanel(scroll);
	scroll->setWidget(quotes);
	split->addWidget(m_charts);
	split->addWidget(scroll);
	split->setStretchFactor(0, 1);
	split->setStretchFactor(1, 0);
	split->setSizes({ 1000, 384 });
	m_controller = new CSecurityController(services, security, *quotes, m_charts->Curve(), this);
	m_charts->Bind(m_controller->Chart(), security, QString::fromStdString(services.m_login.UserName()));
	connect(m_time, &QToolButton::clicked, this, [this]()
	{
		SetChartMode(CurveMode::Intraday);
	});
	connect(m_candle, &QToolButton::clicked, this, [this]()
	{
		SetChartMode(m_charts->CandleMode());
	});
	connect(m_charts->FullButton(), &QToolButton::clicked, this, [this]()
	{
		SetFullScreen(!m_content->isWindow());
	});
	QShortcut* full = new QShortcut(QKeySequence(Qt::Key_F11), m_content);
	connect(full, &QShortcut::activated, this, [this]()
	{
		SetFullScreen(!m_content->isWindow());
	});
	QShortcut* escape = new QShortcut(QKeySequence(Qt::Key_Escape), m_content);
	connect(escape, &QShortcut::activated, this, [this]()
	{
		if (!m_charts->CancelDrawing())
		{
			SetFullScreen(false);
		}
	});
	SetChartMode(CurveMode::Intraday);
}

const CSecurity& CViewSecurity::GetSecurity() const
{
	return m_security;
}

void CViewSecurity::SetChartMode(CurveMode mode)
{
	(CurveMode::Intraday == mode ? m_time : m_candle)->setChecked(true);
	m_charts->SetMode(mode);
}

void CViewSecurity::SetActive(bool active)
{
	if (nullptr != m_controller)
	{
		m_controller->SetActive(active);
	}
}

void CViewSecurity::showEvent(QShowEvent* ev)
{
	QWidget::showEvent(ev);
	SetActive(true);
}

void CViewSecurity::hideEvent(QHideEvent* ev)
{
	SetFullScreen(false);
	SetActive(false);
	QWidget::hideEvent(ev);
}

void CViewSecurity::SetFullScreen(bool enabled)
{
	if (nullptr == m_content || enabled == m_content->isWindow())
	{
		return;
	}
	if (enabled)
	{
		layout()->removeWidget(m_content);
		m_content->setWindowFlags(Qt::Window);
		m_content->showFullScreen();
	}
	else
	{
		m_content->hide();
		m_content->setWindowFlags(Qt::Widget);
		layout()->addWidget(m_content);
		m_content->show();
	}
	m_charts->FullButton()->setText(enabled ? "退出全屏" : "全屏");
}

bool CViewSecurity::eventFilter(QObject* target, QEvent* ev)
{
	if (target == m_content && QEvent::PaletteChange == ev->type())
	{
		bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
		if (dark != m_content->property("dark").toBool())
		{
			m_content->setProperty("dark", dark);
			ApplyDetailStyle(*m_content);
		}
	}
	if (target == m_content && QEvent::Close == ev->type() && m_content->isWindow())
	{
		ev->ignore();
		SetFullScreen(false);
		return true;
	}
	return QWidget::eventFilter(target, ev);
}
