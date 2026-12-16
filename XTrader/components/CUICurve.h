#ifndef XTRADER_COMPONENTS_CUICURVE_H
#define XTRADER_COMPONENTS_CUICURVE_H

#include "../service/hqmarket/CHQService.h"

#include <QWidget>

#include <memory>
#include <QHash>
#include <vector>

namespace Ui
{
	class CUICurveClass;
}

class QwtPlot;
class QwtPlotCurve;
class QwtPlotHistogram;
class QwtPlotTradingCurve;
class QwtPlotGrid;
class QwtPlotPicker;
class QwtPlotMarker;

enum class CurveMode
{
	Intraday,
	Day,
	Week,
	Month,
	Minute5,
	Minute15,
	Minute30,
	Minute60,
	Minute1,
	Quarter,
	Year
};

class CUICurve final : public QWidget
{
public:
	explicit CUICurve(QWidget* pParent = nullptr);
	~CUICurve() override;

	void SetMode(CurveMode mode);
	CurveMode GetMode() const noexcept;
	bool IsMinuteMode() const noexcept;
	void SetIntradayDays(int nDays);
	int AvailableTradingDays() const;
	void SetHongKong(bool enabled);
	void SetReferencePrice(double fPrice, double high = 0, double low = 0);
	void SetBars(const std::vector<CMarketBar>& bars);
	void Clear();
	void SetDetail();
	QString Legend() const;
	void SetAverageVisible(bool visible);
	void SetIndicator(int index, bool enabled);
	friend class CChartDrawingController;

protected:
	void changeEvent(QEvent* pEvent) override;
	bool eventFilter(QObject* pObject, QEvent* pEvent) override;

private:
	void ApplyPalette();
	void RefreshMacd(const std::vector<CMarketBar>& bars, int first, int end);
	int IndexAt(double x) const;
	bool m_detail{ false };
	bool m_refreshing{ false };
	QHash<int, QPair<double, double>> m_ranges;
	int RangeKey() const;
	bool m_average{ true };
	bool m_indicators[5]{ true, true, true, true, true };
	QwtPlot* m_macd{ nullptr };
	QwtPlotCurve* m_series[4]{};
	QwtPlotMarker* m_cursor{ nullptr };
	QwtPlotMarker* m_reference{ nullptr };
	QString m_legend;

	void SchedulePaletteUpdate();
	void InitializePlots();
	void AlignAxes();
	void UpdateAxes();
	void ScheduleAxes();
	void resizeEvent(QResizeEvent* ev) override;

	bool m_axes_pending{ false };
	double m_daily_high{ 0 };
	double m_daily_low{ 0 };
	double m_span{ 0 };
	qint64 m_session{ 0 };
	std::vector<double> m_positions;
	void Refresh();
	void HideCrosshair();
	std::shared_ptr<const std::vector<CMarketBar>> ModeBars() const;
	std::shared_ptr<const std::vector<CMarketBar>> DisplayBars() const;
	std::shared_ptr<const std::vector<CMarketBar>> AggregateBars(bool bMonthly) const;
	std::shared_ptr<const std::vector<CMarketBar>> AggregateMinuteBars(int nMinutes) const;

private:
	std::unique_ptr<Ui::CUICurveClass> m_ui;
	bool m_bApplyingPalette{ false };
	bool m_bPaletteUpdatePending{ false };
	bool m_bSynchronizingScale{ false };
	CurveMode m_mode{ CurveMode::Day };
	int m_nIntradayDays{ 1 };
	bool m_hong_kong{ false };
	double m_fReferencePrice{ 0.0 };
	std::shared_ptr<const std::vector<CMarketBar>> m_bars;
	std::shared_ptr<const std::vector<CMarketBar>> m_hoverBars;
	int m_nHoverIndex{ -1 };
	double m_fHoverPrice{ 0.0 };
	QwtPlot* m_pPricePlot{ nullptr };
	QwtPlot* m_pVolumePlot{ nullptr };
	QwtPlotTradingCurve* m_pTradingCurve{ nullptr };
	QwtPlotCurve* m_pIntradayCurve{ nullptr };
	QwtPlotCurve* m_pAverageCurve{ nullptr };
	QwtPlotCurve* m_pMovingAverage5{ nullptr };
	QwtPlotCurve* m_pMovingAverage10{ nullptr };
	QwtPlotCurve* m_pMovingAverage20{ nullptr };
	QwtPlotCurve* m_pMovingAverage60{ nullptr };
	QwtPlotHistogram* m_pVolumeCurve{ nullptr };
	QwtPlotMarker* m_pHighMarker{ nullptr };
	QwtPlotMarker* m_pLowMarker{ nullptr };
	QwtPlotGrid* m_pPriceGrid{ nullptr };
	QwtPlotGrid* m_pVolumeGrid{ nullptr };
	QwtPlotPicker* m_pPicker{ nullptr };
	QwtPlotMarker* m_pPriceVerticalMarker{ nullptr };
	QwtPlotMarker* m_pPriceHorizontalMarker{ nullptr };
	QwtPlotMarker* m_pVolumeMarker{ nullptr };
};

#endif
