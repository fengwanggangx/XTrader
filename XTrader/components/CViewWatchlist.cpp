#include "CViewWatchlist.h"
#include "CUIStyle.h"
#include "CMarketPageController.h"
#include "ui_CViewWatchlist.h"
#include "../service/watchlist/CWatchlistService.h"
#include "../system/CLoginService.h"

#include <QHeaderView>
#include <QPainter>
#include <QMargins>
#include "CMessageDialog.h"
#include <QPointer>
#include <QShortcut>
#include <QTabBar>
#include <QTimer>
#include <QVBoxLayout>

namespace
{
	CurveMode CurveModeFromTab(int nIndex)
	{
		switch (nIndex)
		{
		case 0:
			return CurveMode::Day;
		case 1:
			return CurveMode::Week;
		case 2:
			return CurveMode::Month;
		case 3:
			return CurveMode::Minute5;
		case 4:
			return CurveMode::Minute15;
		case 5:
			return CurveMode::Minute30;
		case 6:
			return CurveMode::Minute60;
		default:
			return CurveMode::Day;
		}
	}
} // namespace

CViewWatchlist::CViewWatchlist(QWidget* pParent) : QWidget(pParent), m_ui(std::make_unique<Ui::CViewWatchlistClass>())
{
}

void CViewWatchlist::UpdateAddIcon(bool hovered)
{
	QPixmap icon = QIcon(":/strategy/circle-plus.svg").pixmap(QSize(20, 20), devicePixelRatioF());
	QPainter painter(&icon);
	painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
	QColor hoverColor = window()->property("darkTheme").toBool() ? QColor("#3A6EF7") : QColor("#4D82F9");
	painter.fillRect(icon.rect(), hovered ? hoverColor : QColor("#909090"));
	painter.end();
	m_ui->addButton->setIcon(QIcon(icon));
}

bool CViewWatchlist::eventFilter(QObject* object, QEvent* ev)
{
	if (object == m_ui->addButton && (QEvent::Enter == ev->type() || QEvent::Leave == ev->type()))
	{
		UpdateAddIcon(QEvent::Enter == ev->type());
	}
	return QWidget::eventFilter(object, ev);
}

void CViewWatchlist::Initialize(CTraderServices& services)
{
	if (nullptr != m_pServices)
	{
		return;
	}
	m_pServices = &services;
	m_ui->setupUi(this);
	UIStyle::SetupSearchField(*m_ui->searchEdit);
	UpdateAddIcon(false);
	m_ui->addButton->installEventFilter(this);
	m_ui->addButton->setIconSize(QSize(20, 20));
	m_ui->table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	m_ui->table->sortByColumn(-1, Qt::AscendingOrder);
	m_ui->table->SetSearchColumns({ 0, 1, static_cast<int>(MarketQuoteColumn::PinyinFullAliases) - 1, static_cast<int>(MarketQuoteColumn::PinyinShortAliases) - 1 });
	connect(m_ui->searchEdit, &QLineEdit::textChanged, m_ui->table, &CUITable::Search);
	connect(m_ui->searchEdit, &QLineEdit::returnPressed, this, [this]()
	{
		m_ui->table->Search(m_ui->searchEdit->text());
	});
	connect(m_ui->table, &CUITable::OperationRequested, this, [this](const CTableOperation& operation)
	{
		if (TableOperationKind::ResultsChanged != operation.m_kind)
		{
			return;
		}
		int nCount = operation.m_value.toInt();
		m_ui->countLabel->setText(QString("共%1只").arg(nCount));
	});
	m_controller = std::make_unique<CMarketPageController>(*m_pServices, MarketTableMode::Watchlist, m_ui->table, this);
	QPointer<CViewWatchlist> safeThis(this);
	m_watchlistToken = m_pServices->m_watchlist.Subscribe([safeThis](const CWatchlistEvent& event)
	{
		if (safeThis.isNull())
		{
			return;
		}
		QMetaObject::invokeMethod(safeThis.data(), [safeThis, event]()
		{
			if (safeThis.isNull())
			{
				return;
			}
			if (event.m_bReset)
			{
				safeThis->m_controller->SetWatchlist({});
				return;
			}
			if (!event.m_strError.empty())
			{
				CMessageDialog::Show(safeThis.data(), QString::fromStdString(event.m_strError), "自选股");
				return;
			}
			safeThis->m_controller->SetWatchlist(event.m_securities);
			if (_TyRequest::WATCHLIST_ADD == event.m_type)
			{
				CMessageDialog::Show(safeThis.data(), "已添加到自选", "自选股");
			}
			else if (_TyRequest::WATCHLIST_REMOVE == event.m_type)
			{
				CMessageDialog::Show(safeThis.data(), "已从自选中删除", "自选股");
			}
		}, Qt::QueuedConnection);
	});
	if (m_pServices->m_login.IsAuthenticated())
	{
		m_pServices->m_watchlist.Query();
	}
	m_controller->SetCharts(m_ui->stockTitle, m_ui->priceLabel, m_ui->chartState, m_ui->intradayCurve, m_ui->candleCurve);
	m_ui->intradayLabel->hide();
	m_ui->intradayFrameLayout->insertWidget(1, m_controller->CreateIntradayControls(m_ui->intradayFrame));
	QMargins intradayMargins = m_ui->intradayFrameLayout->contentsMargins();
	int nIntradayLeft = intradayMargins.left();
	intradayMargins.setLeft(0);
	intradayMargins.setRight(0);
	intradayMargins.setBottom(0);
	m_ui->intradayFrameLayout->setContentsMargins(intradayMargins);
	QMargins stockMargins = m_ui->stockInfoLayout->contentsMargins();
	stockMargins.setLeft(nIntradayLeft);
	m_ui->stockInfoLayout->setContentsMargins(stockMargins);
	m_ui->intradayCurve->setContentsMargins(nIntradayLeft, 0, nIntradayLeft, 0);
	QMargins candleMargins = m_ui->candleFrameLayout->contentsMargins();
	int nCandleLeft = candleMargins.left();
	candleMargins.setLeft(0);
	candleMargins.setRight(0);
	candleMargins.setTop(0);
	candleMargins.setBottom(candleMargins.bottom() / 2);
	m_ui->candleFrameLayout->setContentsMargins(candleMargins);
	m_ui->candleCurve->setContentsMargins(nCandleLeft, 0, nCandleLeft, 0);
	m_ui->chartSplitter->setHandleWidth(24);
	QWidget* pPeriodBar = new QWidget(m_ui->candleFrame);
	pPeriodBar->setObjectName("candlePeriodBar");
	pPeriodBar->setAttribute(Qt::WA_StyledBackground, true);
	pPeriodBar->setFixedHeight(30);
	QVBoxLayout* pPeriodLayout = new QVBoxLayout(pPeriodBar);
	pPeriodLayout->setContentsMargins(0, 1, 0, 1);
	pPeriodLayout->setSpacing(0);
	m_ui->candleFrameLayout->removeWidget(m_ui->periodTabs);
	m_ui->periodTabs->setFixedHeight(28);
	pPeriodLayout->addWidget(m_ui->periodTabs);
	m_ui->candleFrameLayout->insertWidget(0, pPeriodBar);
	m_ui->periodTabs->tabBar()->setDrawBase(false);
	m_ui->periodTabs->addTab(new QWidget(m_ui->periodTabs), "5分");
	m_ui->periodTabs->addTab(new QWidget(m_ui->periodTabs), "15分");
	m_ui->periodTabs->addTab(new QWidget(m_ui->periodTabs), "30分");
	m_ui->periodTabs->addTab(new QWidget(m_ui->periodTabs), "60分");
	m_ui->periodTabs->tabBar()->setExpanding(false);
	connect(m_ui->periodTabs, &QTabWidget::currentChanged, this, [this](int nIndex)
	{
		m_controller->RequestHistory(CurveModeFromTab(nIndex));
	});
	m_ui->splitter->setStretchFactor(0, 50);
	m_ui->splitter->setStretchFactor(1, 50);
	m_ui->chartSplitter->setSizes({ 420, 420 });

	connect(m_ui->addButton, &QPushButton::clicked, this, [this]()
	{
		QString strCode = CMessageDialog::GetMultiLineText(this, "添加自选股", "输入证券代码或名称，多个用换行、空格或逗号分隔");
		if (!strCode.isEmpty())
		{
			QString strResult = m_controller->AddWatchlist(strCode);
			if (!strResult.isEmpty())
			{
				CMessageDialog::Show(this, strResult, "自选股");
			}
		}
	});
	QShortcut* pDeleteShortcut = new QShortcut(QKeySequence::Delete, m_ui->table);
	connect(pDeleteShortcut, &QShortcut::activated, this, [this]()
	{
		QString strResult = m_controller->RemoveSelectedWatchlist();
		if (!strResult.isEmpty())
		{
			CMessageDialog::Show(this, strResult, "自选股");
		}
	});
}

CViewWatchlist::~CViewWatchlist()
{
	if ((nullptr != m_pServices) && (0 != m_watchlistToken))
	{
		m_pServices->m_watchlist.Unsubscribe(m_watchlistToken);
	}
}

void CViewWatchlist::showEvent(QShowEvent* pEvent)
{
	QWidget::showEvent(pEvent);
	if (nullptr == m_pServices)
	{
		return;
	}
	if (!m_bLayoutInitialized)
	{
		m_bLayoutInitialized = true;
		QTimer::singleShot(0, this, [this]()
		{
			int nWidth = m_ui->splitter->width() - m_ui->splitter->handleWidth();
			m_ui->splitter->setSizes({ nWidth / 2, nWidth / 2 });
		});
	}
}
