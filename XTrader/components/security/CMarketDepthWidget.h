#pragma once
#include "../../service/hqmarket/defines_hqmarket.h"
#include <QWidget>

class CMarketDepthWidget final : public QWidget
{
public:
	explicit CMarketDepthWidget(QWidget* parent);
	void SetDepth(const CMarketDepth& depth, double reference, bool online);
	qint64 VolumeChange(bool buy, int index) const;

private:
	void paintEvent(QPaintEvent* ev) override;
	double m_reference{ 0 };
	bool m_delayed{ true };
	CMarketDepth m_depth;
	CMarketDepth m_previous;
};
