#include "CSecurityQuotePanel.h"
#include "CMarketDepthWidget.h"
#include "CTradeTickWidget.h"
#include "ui_CSecurityQuotePanel.h"
#include <QDateTime>
#include <QFrame>
#include <QEvent>
#include <QPainter>
#include <QLabel>
#include <QPushButton>
#include <QLocale>
#include <QStyle>

namespace
{
	void Color(QLabel* label, double delta)
	{
		QString tone = delta > 0 ? "up" : delta < 0 ? "down"
													: "neutral";
		if (tone != label->property("tone").toString())
		{
			label->setProperty("tone", tone);
			label->style()->unpolish(label);
			label->style()->polish(label);
		}
	}
} // namespace

CSecurityQuotePanel::CSecurityQuotePanel(QWidget* parent) : QWidget(parent)
{
	Ui::CSecurityQuotePanel ui;
	ui.setupUi(this);
	setAttribute(Qt::WA_StyledBackground);
	ui.body->setContentsMargins(1, 0, 0, 0);
	QGridLayout* summary = new QGridLayout();
	summary->setContentsMargins(8, 8, 8, 8);
	summary->setHorizontalSpacing(4);
	summary->setRowMinimumHeight(0, 38);
	summary->setRowMinimumHeight(1, 50);
	m_title = new QLabel(this);
	m_title->setObjectName("securityTitle");
	m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	m_watch = new QPushButton("自选", this);
	m_watch->setObjectName("watchButton");
	m_watch->setIconSize(QSize(10, 14));
	SetWatchlist({});
	m_price = new QLabel("--", this);
	m_price->setObjectName("lastPrice");
	m_change = new QLabel(this);
	m_change->setObjectName("priceChange");
	m_time = new QLabel(this);
	m_time->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	QHBoxLayout* titleRow = new QHBoxLayout();
	titleRow->setSpacing(3);
	titleRow->addWidget(m_title, 1);
	titleRow->addWidget(m_watch);
	summary->addLayout(titleRow, 0, 0, 1, 3);
	summary->addWidget(m_price, 1, 0);
	summary->addWidget(m_change, 1, 1);
	summary->addWidget(m_time, 1, 2);
	ui.body->addLayout(summary);
	m_depth = new CMarketDepthWidget(this);
	ui.body->addWidget(m_depth);
	QFrame* details = new QFrame(this);
	details->setObjectName("quoteFields");
	QGridLayout* fields = new QGridLayout(details);
	fields->setContentsMargins(5, 4, 5, 4);
	fields->setHorizontalSpacing(5);
	fields->setColumnStretch(1, 1);
	fields->setColumnStretch(3, 1);
	QStringList names = { "今开", "昨收", "最高", "最低", "涨停", "跌停", "成交量", "成交额", "换手率", "振幅", "量比", "流通值" };
	for (int i = 0; i < 12; ++i)
	{
		int col = i % 2 * 2;
		QLabel* label = new QLabel(names[i], details);
		label->setObjectName("caption");
		fields->addWidget(label, i / 2, col);
		m_fields[i] = new QLabel("--", details);
		m_fields[i]->setObjectName("quoteValue");
		if (0 == col)
		{
			m_fields[i]->setContentsMargins(0, 0, 10, 0);
		}
		m_fields[i]->setAlignment(Qt::AlignVCenter | Qt::AlignRight);
		fields->addWidget(m_fields[i], i / 2, col + 1);
		fields->setRowMinimumHeight(i / 2, 25);
	}
	ui.body->addWidget(details);
	ui.body->addWidget(new CTradeTickWidget(this), 1);
}

QPushButton* CSecurityQuotePanel::WatchButton() const
{
	return m_watch;
}

void CSecurityQuotePanel::SetSecurity(const CSecurity& security)
{
	bool hk = Exchange::hkex == security.m_hq;
	m_precision = hk ? 3 : 2;
	if (Exchange::sse == security.m_hq || Exchange::szse == security.m_hq || Exchange::bse == security.m_hq)
	{
		m_fields[6]->setToolTip("成交量（股）");
	}
	m_title->setText(QString::fromStdString(security.m_strName + "  " + security.String()));
	m_title->setToolTip(QString::fromStdString(security.String()));
}

void CSecurityQuotePanel::SetWatchlist(std::optional<bool> included)
{
	m_watch->setEnabled(included.has_value());
	m_included = included.value_or(false);
	UpdateWatchIcon();
	m_watch->setToolTip(m_included ? "删除自选" : "加入自选");
}

void CSecurityQuotePanel::UpdateWatchIcon()
{
	QIcon source(m_included ? ":/market/minus.svg" : ":/market/add.svg");
	QSize size = m_watch->iconSize();
	QPixmap icon = source.pixmap(QSize(size.height(), size.height()), devicePixelRatioF());
	// Trim the SVG side margins without shrinking the symbol.
	int margin = qRound((size.height() - size.width()) * icon.devicePixelRatio() / 2);
	icon = icon.copy(icon.rect().adjusted(margin, 0, -margin, 0));
	QPainter painter(&icon);
	painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
	painter.fillRect(icon.rect(), palette().color(QPalette::WindowText));
	painter.end();
	m_watch->setIcon(QIcon(icon));
}

void CSecurityQuotePanel::changeEvent(QEvent* ev)
{
	QWidget::changeEvent(ev);
	if (nullptr != m_watch && (QEvent::PaletteChange == ev->type() || QEvent::DevicePixelRatioChange == ev->type()))
	{
		UpdateWatchIcon();
	}
}

void CSecurityQuotePanel::Update(const CQuote& quote, const CMarketDepth& depth, bool online)
{
	double last = quote.m_fLastPrice;
	double ref = quote.m_fPreClose;
	bool valid = last > 0 && ref > 0;
	double delta = valid ? last - ref : 0;
	QString sign = delta > 0 ? "+" : "";
	m_price->setText(last > 0 ? QString::number(last, 'f', m_precision) : "--");
	m_change->setText(valid ? QString("%1%2\n%1%3%").arg(sign, QString::number(delta, 'f', m_precision), QString::number(delta * 100 / ref, 'f', 2)) : "--");
	Color(m_price, delta);
	Color(m_change, delta);
	QString time = quote.m_exchange_time > 0 ? QDateTime::fromMSecsSinceEpoch(quote.m_exchange_time).toString("HH:mm:ss") : "--";
	m_time->setText((!online ? QStringLiteral("已断开") : quote.m_bStale ? QStringLiteral("已延迟")
													  : depth.m_bStale	 ? QStringLiteral("盘口延迟")
													  : last > 0		 ? QStringLiteral("行情时间")
																		 : QStringLiteral("等待行情")) +
					"<br><b>" + time + "</b>");
	m_depth->SetDepth(depth, ref, online);
	double prices[] = { quote.m_open, ref, quote.m_high, quote.m_low, quote.m_limit_up, quote.m_limit_down };
	for (int i = 0; i < 6; ++i)
	{
		double value = prices[i];
		m_fields[i]->setText(i >= 4 && quote.m_unlimited ? "不限" : value > 0 ? QString::number(value, 'f', m_precision)
																			  : "--");
		Color(m_fields[i], value > 0 && ref > 0 ? value - ref : 0);
	}
	double values[] = { static_cast<double>(quote.m_nVolume), quote.m_turnover / 100.0 };
	for (int i = 0; i < 2; ++i)
	{
		double value = values[i];
		m_fields[i + 6]->setText(value >= 1e8 ? QString::number(value / 1e8, 'f', 2) + "亿" : value >= 1e4 ? QString::number(value / 1e4, 'f', 2) + "万"
																						  : value > 0	   ? QString::number(value, 'f', i * 2)
																										   : "--");
	}
	m_fields[9]->setText(ref > 0 && quote.m_low > 0 && quote.m_high >= quote.m_low ? QString::number(100 * (quote.m_high - quote.m_low) / ref, 'f', 2) + "%" : "--");
}
