#pragma once
#include "../CMarketChartController.h"
class QToolButton;
class QStackedWidget;
class QLabel;
class CChartDrawingController;

class CSecurityChartPanel final : public QWidget
{
public:
	static constexpr int TabThickness = 25;

	explicit CSecurityChartPanel(QWidget* parent);
	CUICurve& Curve();
	bool CancelDrawing();
	CurveMode CandleMode() const;
	QToolButton* FullButton() const;
	void SetMode(CurveMode mode);
	void Bind(CMarketChartController& chart, const CSecurity& security, const QString& user);

private:
	void SetDays(int days);
	int m_days{ 1 };
	class QMenu* m_indicator;
	bool m_macd[2]{ false, true };
	CurveMode m_candle{ CurveMode::Day };
	CUICurve* m_curve;
	QStackedWidget* m_tools;
	QLabel* m_title;
	QToolButton* m_retry;
	QToolButton* m_full;
	QToolButton* m_average;
	QToolButton* m_adjust;
	CMarketChartController* m_controller{ nullptr };
	CChartDrawingController* m_drawing{ nullptr };
	QString m_key;
};
