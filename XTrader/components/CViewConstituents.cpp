#include "CViewConstituents.h"
#include "CUIStyle.h"
#include "CMarketPageController.h"
#include "ui_CViewConstituents.h"

#include <QHeaderView>

CViewConstituents::CViewConstituents(QWidget* pParent) : QWidget(pParent), m_ui(std::make_unique<Ui::CViewConstituentsClass>())
{
}

void CViewConstituents::Initialize(CTraderServices& services)
{
	if (nullptr != m_pServices)
	{
		return;
	}
	m_pServices = &services;
	m_ui->setupUi(this);
	UIStyle::SetupSearchField(*m_ui->searchEdit);
	m_ui->quoteStatus->hide();
	m_ui->table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	m_ui->table->sortByColumn(-1, Qt::AscendingOrder);
	m_ui->table->SetSearchColumns({ 0, 1 });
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
		m_ui->countLabel->setText(QStringLiteral("· %1 只成分股").arg(nCount));
	});
	m_controller = std::make_unique<CMarketPageController>(*m_pServices, MarketTableMode::Constituents, m_ui->table, this);
}

CViewConstituents::~CViewConstituents() = default;

void CViewConstituents::SetSector(const CSectorInfo& sector, const std::vector<CSecurity>& securities)
{
	m_ui->titleLabel->setText(QString::fromStdString(sector.m_strName));
	m_controller->SetConstituents(securities);
	m_ui->countLabel->setText(QStringLiteral("· %1 只成分股").arg(securities.size()));
	m_waiting_for_quotes = securities;
	m_ui->quoteStatus->setText(QStringLiteral("等待行情"));
	m_ui->quoteStatus->setVisible(!m_waiting_for_quotes.empty());
	RefreshQuoteStatus();
}

void CViewConstituents::SetStatus(const QString& sector, const QString& status)
{
	if (!sector.isEmpty())
	{
		m_ui->titleLabel->setText(sector);
	}
	m_waiting_for_quotes.clear();
	m_ui->quoteStatus->hide();
	m_controller->SetConstituents({});
	m_ui->countLabel->setText(status);
}

void CViewConstituents::RefreshQuoteStatus()
{
	CQuote quote;
	for (const auto& security : m_waiting_for_quotes)
	{
		if (m_pServices->m_hq.FindQuote(security, quote) && 0.0 < quote.m_fLastPrice)
		{
			m_waiting_for_quotes.clear();
			m_ui->quoteStatus->hide();
			return;
		}
	}
}
