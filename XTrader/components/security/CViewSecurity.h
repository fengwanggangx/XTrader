#pragma once
#include "../../system/CTraderServices.h"
#include "../CUICurve.h"
class CSecurityController;
class CSecurityChartPanel;
class QToolButton;

class CViewSecurity final : public QWidget
{
public:
	explicit CViewSecurity(QWidget* parent);
	void SetActive(bool active);
	void SetChartMode(CurveMode mode);
	void SetFullScreen(bool enabled);
	const CSecurity& GetSecurity() const;
	void Initialize(CTraderServices& services, const CSecurity& security);

private:
	void hideEvent(QHideEvent* ev) override;
	void showEvent(QShowEvent* ev) override;
	bool eventFilter(QObject* target, QEvent* ev) override;
	CSecurity m_security;
	QWidget* m_content{ nullptr };
	QToolButton* m_time{ nullptr };
	QToolButton* m_candle{ nullptr };
	CSecurityController* m_controller{ nullptr };
	CSecurityChartPanel* m_charts{ nullptr };
};
