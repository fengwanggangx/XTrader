#include "../XTrader/components/security/CSecurityQuotePanel.h"
#include "../XTrader/components/security/CMarketDepthWidget.h"
#include "../XTrader/components/CMarketPageController.h"
#include "../XTrader/system/CBootLoader.h"
#include "../XTrader/components/CViewHQMarket.h"
#include "../XTrader/components/security/CViewSecurity.h"
#include "../XTrader/components/security/CSecurityChartPanel.h"
#include "../XTrader/components/security/CTradeTickWidget.h"
#include "../XTrader/service/hqmarket/CMarketIndicator.h"
#include <QApplication>
#include <QDateTime>
#include <QLabel>
#include <QScrollArea>
#include <QFontDatabase>
#include <QToolButton>
#include <QTabWidget>
#include <QPushButton>
#include <QTabBar>
#include "../XTrader/components/CUIStyle.h"
#include <QwtPlot.h>
#include <cmath>
#include <stdexcept>
#include <iostream>

namespace
{
	void Check(bool success, const char* text)
	{
		if (!success)
		{
			throw std::runtime_error(text);
		}
	}

	CMarketBar Bar(int month, int day, int hour, int minute, double price)
	{
		CMarketBar bar;
		bar.m_nBeginTime = QDateTime(QDate(2026, month, day), QTime(hour, minute)).toMSecsSinceEpoch();
		bar.m_fOpen = price;
		bar.m_fHigh = price + 1;
		bar.m_fLow = price - 1;
		bar.m_fClose = price;
		bar.m_nVolume = 10;
		return bar;
	}

	void TestDepthRefresh()
	{
		CMarketDepthWidget widget(nullptr);
		widget.resize(254, 260);
		CMarketDepth depth;
		depth.m_security = CSecurity("002050", "三花智控", Exchange::szse);
		depth.m_nExchangeTime = 2000;
		depth.m_bids = { { 35.93, 8300 } };
		depth.m_asks = { { 35.94, 900 } };
		widget.SetDepth(depth, 34.24, true);
		QImage initial = widget.grab().toImage();
		depth.m_bids.front().m_nVolume = 100;
		depth.m_nExchangeTime = 1000;
		widget.SetDepth(depth, 34.24, true);
		Check(initial == widget.grab().toImage(), "ignore out-of-order depth");
		depth.m_nExchangeTime = 3000;
		widget.SetDepth(depth, 34.24, true);
		Check(initial != widget.grab().toImage(), "refresh current quantities");
	}

	void TestData()
	{
		CMarketDepth depth;
		depth.m_bids = { { 9, 100 }, { 8, 200 } };
		depth.m_asks = { { 10, 40 }, { 11, 40 }, { 12, 40 }, { 13, 40 }, { 14, 40 }, { 15, 900 } };
		CDepthTotals totals = SummarizeDepth(depth);
		Check(300 == totals.m_buy && 200 == totals.m_sell && 200 == totals.m_maximum, "five levels");
		std::vector<CMarketBar> bars = { Bar(1, 1, 10, 0, 10), Bar(1, 2, 10, 0, 11) };
		std::vector<CMacd> values = CMarketIndicator::Macd(bars);
		Check(2 == values.size() && 0 == values.front().m_histogram && std::abs(values.back().m_histogram - 0.127635327635) < 1e-9, "MACD");
	}

	void TestAxes()
	{
		CUICurve curve;
		curve.SetDetail();
		curve.resize(1240, 800);
		curve.show();
		curve.SetMode(CurveMode::Intraday);
		curve.SetReferencePrice(24.86, 25.29, 24.37);
		curve.SetBars({ Bar(1, 5, 9, 30, 25.08), Bar(1, 5, 11, 30, 24.74) });
		QApplication::processEvents();
		QwtPlot* price = curve.findChild<QwtPlot*>("pricePlot");
		QwtPlot* volume = curve.findChild<QwtPlot*>("volumePlot");
		QwtPlot* macd = curve.findChild<QwtPlot*>("macdPlot");
		Check(price && volume && macd, "chart panels");
		const QwtScaleDiv& time = price->axisScaleDiv(QwtAxis::XBottom);
		Check(time.ticks(QwtScaleDiv::MajorTick) == QList<double>{ 0, 60, 120, 180, 240 }, "full session");
		const QwtScaleDiv& scale = price->axisScaleDiv(QwtAxis::YLeft);
		Check(qAbs(scale.lowerBound() - 24.37) < 1e-6 && qAbs(scale.upperBound() - 25.35) < 1e-6, "quote bounds");
		const auto prices = scale.ticks(QwtScaleDiv::MajorTick);
		const auto percents = price->axisScaleDiv(QwtAxis::YRight).ticks(QwtScaleDiv::MajorTick);
		Check(prices.size() == percents.size() && 0 < prices.size(), "paired scales");
		for (int i = 0; i < prices.size(); ++i)
		{
			Check(qAbs((prices[i] / 24.86 - 1) * 100 - percents[i]) < 1e-6, "percent");
		}
		for (QwtPlot* plot : { volume, macd })
		{
			Check(plot->axisScaleDiv(QwtAxis::XBottom) == time, "time alignment");
			Check(plot->canvas()->geometry().left() == price->canvas()->geometry().left() && plot->canvas()->width() == price->canvas()->width(), "pixel alignment");
		}
		Check(!price->isAxisVisible(QwtAxis::XBottom) && !volume->isAxisVisible(QwtAxis::XBottom) && macd->isAxisVisible(QwtAxis::XBottom), "bottom labels");
		curve.SetIndicator(4, false);
		Check(volume->isAxisVisible(QwtAxis::XBottom) && macd->isHidden(), "volume labels");
		curve.SetHongKong(true);
		curve.SetIntradayDays(5);
		curve.SetBars({ Bar(1, 5, 12, 0, 24), Bar(1, 6, 16, 0, 25) });
		Check(660 == price->axisScaleDiv(QwtAxis::XBottom).upperBound(), "HK sessions");
		curve.SetHongKong(false);
		curve.SetMode(CurveMode::Day);
		std::vector<CMarketBar> bars;
		for (int i = 1; i <= 20; ++i)
		{
			bars.push_back(Bar(1, i, 10, 0, 10 == i ? 100 : 10));
		}
		curve.SetBars(bars);
		price->setAxisScale(QwtAxis::XBottom, 0, 6);
		price->replot();
		QApplication::processEvents();
		Check(price->isAxisVisible(QwtAxis::YRight) && !price->isAxisVisible(QwtAxis::YLeft), "candle side");
		Check(12 > price->axisScaleDiv(QwtAxis::YRight).upperBound(), "visible prices");
		Check(volume->axisScaleDiv(QwtAxis::XBottom) == price->axisScaleDiv(QwtAxis::XBottom), "zoom alignment");
	}

	void TestPeriods(CUICurve& curve)
	{
		QwtPlot* plot = curve.findChild<QwtPlot*>("pricePlot");
		Check(nullptr != plot, "price plot");
		QwtPlotTradingCurve* candles = nullptr;
		for (QwtPlotItem* item : plot->itemList())
		{
			if (nullptr != dynamic_cast<QwtPlotTradingCurve*>(item))
			{
				candles = static_cast<QwtPlotTradingCurve*>(item);
			}
		}
		Check(nullptr != candles, "candles");
		curve.SetMode(CurveMode::Quarter);
		curve.SetBars({ Bar(1, 5, 10, 0, 10), Bar(2, 2, 10, 0, 12), Bar(4, 1, 10, 0, 9) });
		Check(2 == candles->dataSize() && 12 == candles->sample(0).close && 10 == candles->sample(0).open, "quarter");
		curve.SetMode(CurveMode::Year);
		Check(1 == candles->dataSize() && 13 == candles->sample(0).high && 8 == candles->sample(0).low, "year");
		curve.SetHongKong(true);
		curve.SetMode(CurveMode::Minute60);
		curve.SetBars({ Bar(1, 5, 11, 59, 10), Bar(1, 5, 13, 0, 12), Bar(1, 5, 13, 5, 11), Bar(1, 6, 13, 0, 9) });
		Check(3 == candles->dataSize(), "session separation");
		curve.SetMode(CurveMode::Minute1);
		Check(4 == candles->dataSize(), "one minute");
		curve.SetHongKong(false);
	}

	void TestActivation(CTraderServices& services)
	{
		CUITable table;
		CMarketPageController controller(services, MarketTableMode::AShare, &table, nullptr);
		CDataTable data;
		DefineTable(data, { { 1, "代码", DataType::String }, { 2, "名称", DataType::String } });
		CSecurity security("600797", "浙大网新", Exchange::sse);
		PublishTable(data, table, { { 42, { security.String(), security.m_strName } } });
		int hits = 0;
		QObject::connect(&controller, &CMarketPageController::SecurityDetailRequested, &table, [&hits, &security](const CSecurity& selected)
		{
			Check(security.String() == selected.String(), "selected security");
			++hits;
		});
		CTableOperation op;
		op.m_kind = TableOperationKind::Activate;
		op.m_rowId = 42;
		op.m_columnId = 2;
		op.m_version = data.GetView().GetVersion();
		op.m_generation = data.GetView().GetSourceId();
		table.OperationRequested(op);
		op.m_columnId = 1;
		++op.m_version;
		table.OperationRequested(op);
		Check(0 == hits, "ignore name and stale events");
		--op.m_version;
		table.OperationRequested(op);
		Check(1 == hits, "activate code");
	}

	void TestTabs()
	{
		CLoginService login;
		CStrategyService strategy;
		CHQService hq;
		CAccountService account;
		CWatchlistService watch;
		CTraderServices services{ login, strategy, hq, account, watch };
		TestActivation(services);
		CViewHQMarket market;
		market.Initialize(services);
		market.resize(1540, 960);
		QPalette palette = QApplication::palette();
		palette.setColor(QPalette::Window, QColor("#122130"));
		palette.setColor(QPalette::WindowText, QColor("#dce8f6"));
		palette.setColor(QPalette::Base, QColor("#0e192b"));
		palette.setColor(QPalette::Text, QColor("#c8d8e7"));
		palette.setColor(QPalette::AlternateBase, QColor("#122130"));
		QApplication::setPalette(palette);
		market.show();
		QTabWidget* tabs = market.findChild<QTabWidget*>("marketTabs");
		Check(nullptr != tabs, "market tabs");
		int count = tabs->count();
		CSecurity security("600797", "浙大网新", Exchange::sse);
		market.OpenSecurityTab(security);
		market.OpenSecurityTab(security);
		QApplication::processEvents();
		Check(count + 1 == tabs->count(), "duplicate security");
		CViewSecurity* page = dynamic_cast<CViewSecurity*>(tabs->currentWidget());
		Check(nullptr != page, "security page");
		CSecurityChartPanel* panel = dynamic_cast<CSecurityChartPanel*>(page->findChild<QWidget*>("CSecurityChartPanel"));
		Check(nullptr != panel && CurveMode::Intraday == panel->Curve().GetMode(), "default mode");
		const auto chartTabs = page->findChildren<QToolButton*>("chartTab");
		Check(2 == chartTabs.size(), "vertical chart tabs");
		for (QToolButton* tab : chartTabs)
		{
			Check(34 == tab->width(), "vertical chart tab width");
		}
		int periods = 0;
		for (QToolButton* button : panel->findChildren<QToolButton*>())
		{
			if (button->property("period").isValid())
			{
				Check(25 == button->height(), "period tab height");
				++periods;
			}
		}
		Check(12 == periods, "intraday and candle tabs");
		CSecurityQuotePanel* quotePanel = dynamic_cast<CSecurityQuotePanel*>(page->findChild<QWidget*>("CSecurityQuotePanel"));
		Check(nullptr != quotePanel, "quote panel");
		QPushButton* watchButton = quotePanel->WatchButton();
		quotePanel->SetWatchlist(false);
		QImage addIcon = watchButton->icon().pixmap(watchButton->iconSize()).toImage();
		Check("自选" == watchButton->text() && "加入自选" == watchButton->toolTip() && !addIcon.isNull(), "add watch icon");
		quotePanel->SetWatchlist(true);
		QImage minusIcon = watchButton->icon().pixmap(watchButton->iconSize()).toImage();
		Check("自选" == watchButton->text() && "删除自选" == watchButton->toolTip() && !minusIcon.isNull() && addIcon != minusIcon, "minus watch icon");
		quotePanel->SetWatchlist({});
		Check(!watchButton->isEnabled(), "unknown watch state");
		CTradeTickWidget* ticks = dynamic_cast<CTradeTickWidget*>(page->findChild<QWidget*>("CTradeTickWidget"));
		Check(nullptr != ticks, "trade panel");
		CUITable* table = ticks->findChild<CUITable*>();
		Check(nullptr != table && 0 == table->DataModel()->rowCount() && 4 == table->DataModel()->columnCount(), "unconnected trades");
		QScrollArea* scroll = page->findChild<QScrollArea*>();
		Check(nullptr != scroll && 254 == scroll->minimumWidth() && 254 == scroll->maximumWidth() && 254 == scroll->width(), "fixed quote width");
		QwtPlot* plot = panel->Curve().findChild<QwtPlot*>("pricePlot");
		QApplication::processEvents();
		Check(nullptr != plot && palette.color(QPalette::Window) == plot->canvasBackground().color(), "chart theme background");
		const auto labels = table->viewport()->findChildren<QLabel*>();
		Check(1 == labels.size() && labels.front()->isVisible() && "逐笔成交暂未接入" == labels.front()->text(), "single trade placeholder");
		ticks->Append({});
		Check("暂无成交" == labels.front()->text(), "empty trade feed");
		CMarketTrade trade{ security, "1", 1500000, 9.12, 400, 0 };
		ticks->Append({ trade, trade });
		Check(1 == table->DataModel()->rowCount(), "trade deduplication");
		Check(!labels.front()->isVisible(), "hide placeholder on trade");
		ticks->Clear();
		Check(labels.front()->isVisible() && "逐笔成交暂未接入" == labels.front()->text(), "restore trade placeholder");
		page->SetChartMode(CurveMode::Day);
		TestAxes();
		TestPeriods(panel->Curve());
		if (qEnvironmentVariableIsSet("SECURITY_TEST_CAPTURE"))
		{
			page->SetChartMode(CurveMode::Day);
			std::vector<CMarketBar> bars;
			for (int i = 0; i < 65; ++i)
			{
				CMarketBar bar = Bar(1, 1, 10, 0, 10 + std::sin(i * 0.3));
				bar.m_nBeginTime += 86400000LL * i;
				bar.m_fOpen = 10 + std::sin((i - 1) * 0.3);
				bar.m_fHigh = (std::max)(bar.m_fOpen, bar.m_fClose) + 0.1;
				bar.m_fLow = (std::min)(bar.m_fOpen, bar.m_fClose) - 0.1;
				bar.m_nVolume = 12000 + i * 278 % 6000;
				bars.emplace_back(bar);
			}
			panel->Curve().SetBars(bars);
			CSecurityQuotePanel* quotes = dynamic_cast<CSecurityQuotePanel*>(page->findChild<QWidget*>("CSecurityQuotePanel"));
			Check(nullptr != quotes, "quote panel");
			CQuote snapshot(security);
			snapshot.m_fLastPrice = bars.back().m_fClose;
			snapshot.m_fPreClose = 10.1;
			snapshot.m_high = 10.5;
			snapshot.m_low = 10.02;
			snapshot.m_open = 10.04;
			snapshot.m_nVolume = 1800000;
			snapshot.m_turnover = 1827000000;
			CMarketDepth depth;
			depth.m_security = security;
			for (int i = 0; i < 5; ++i)
			{
				depth.m_bids.push_back({ 10.34 - i * 0.01, 12000 + i * 7900 });
				depth.m_asks.push_back({ 10.35 + i * 0.01, 38000 - i * 4500 });
			}
			quotes->Update(snapshot, depth, true);
			Check(quotes->findChild<QLabel*>("priceChange")->font().bold(), "bold price change");
			for (QLabel* field : quotes->findChildren<QLabel*>("quoteValue"))
			{
				Check(field->font().bold(), "bold quote values");
			}

			page->findChild<QLabel*>("chartTitle")->setText(panel->Curve().Legend());
			QApplication::processEvents();
			page->grab().scaledToWidth(1050, Qt::SmoothTransformation).save("x64/Release/SecurityTests/preview.png");
			page->SetChartMode(CurveMode::Intraday);
			bars.clear();
			for (int i = 0; i < 240; ++i)
			{
				int minutes = (i < 120 ? 570 : 660) + i;
				CMarketBar bar = Bar(1, 5, minutes / 60, minutes % 60, 10.1 + 0.001 * i + 0.11 * std::sin(i * 0.105) + 0.02 * std::cos(i * 1.7));
				bar.m_nVolume = 2000 + i * 4201 % 3700;
				bars.emplace_back(bar);
			}
			bars.back().m_fClose = snapshot.m_fLastPrice;
			panel->Curve().SetReferencePrice(snapshot.m_fPreClose);
			panel->Curve().SetBars(bars);
			page->findChild<QLabel*>("chartTitle")->setText(panel->Curve().Legend());
			QApplication::processEvents();
			page->grab().scaledToWidth(1050, Qt::SmoothTransformation).save("x64/Release/SecurityTests/intraday.png");
		}
		page->SetChartMode(CurveMode::Month);
		page->SetFullScreen(true);
		QApplication::processEvents();
		page->SetFullScreen(false);
		Check(page == tabs->currentWidget() && CurveMode::Month == panel->Curve().GetMode(), "fullscreen restore");
		tabs->tabBar()->setStyleSheet(UIStyle::Load(":/styles/theme.qss"));
		for (int i = 0; i < 8; ++i)
		{
			market.OpenSecurityTab(CSecurity("000001", "平安银行", Exchange::szse));
			Check(count + 2 == tabs->count(), "second security");
			QPushButton* close = qobject_cast<QPushButton*>(tabs->tabBar()->tabButton(tabs->currentIndex(), QTabBar::RightSide));
			Check(nullptr != close, "tab close button");
			close->ensurePolished();
			Check(!close->icon().pixmap(16, 16).isNull(), "window close icon");
			close->click();
			QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
			Check(page == tabs->currentWidget(), "close restore");
		}
		tabs->tabCloseRequested(tabs->currentIndex());
		QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
		Check(count == tabs->count(), "close");
	}
} // namespace

class CSecurityDetailTests
{
public:
	static void CheckHistory()
	{
		CHQService service;
		CMarketChartController chart(service, nullptr);
		chart.m_active = true;
		chart.m_mode = CurveMode::Day;
		CMarketChartController::CSeries& series = chart.m_series[static_cast<size_t>(MarketBarPeriod::Day)];
		series.m_id = 8;
		int updates = 0;
		QObject::connect(&chart, &CMarketChartController::BarsChanged, &chart, [&updates](CurveMode, const std::vector<CMarketBar>&)
		{
			++updates;
		});
		std::vector<CMarketBar> bars = { Bar(2, 3, 10, 0, 13) };
		chart.Receive(7, MarketBarPeriod::Day, bars, {});
		chart.Receive(8, MarketBarPeriod::Minute, bars, {});
		Check(0 == updates && series.m_bars.empty(), "late and unrelated responses");
		chart.Receive(8, MarketBarPeriod::Day, bars, {});
		Check(1 == updates && 1 == series.m_bars.size(), "matching history");
		series.m_id = 9;
		chart.SetActive(false);
		chart.Receive(9, MarketBarPeriod::Day, bars, {});
		Check(1 == updates, "inactive page");
	}
};

int main(int argc, char** argv)
{
	QApplication app(argc, argv);
	int id = QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyh.ttc");
	if (id >= 0)
	{
		app.setFont(QFont(QFontDatabase::applicationFontFamilies(id).first(), 10));
	}
	try
	{
		TestData();
		TestDepthRefresh();
		CSecurityDetailTests::CheckHistory();
		TestTabs();
		std::cout << "Security detail tests passed" << std::endl;
		return 0;
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << std::endl;
		return 1;
	}
}
