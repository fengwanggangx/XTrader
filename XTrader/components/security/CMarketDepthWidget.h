#pragma once
#include "../../service/hqmarket/defines_hqmarket.h"
#include <QWidget>

class CMarketDepthWidget final : public QWidget
{
public:
	explicit CMarketDepthWidget(QWidget* parent);
	void SetDepth(const CMarketDepth& depth, double reference);

private:
	void paintEvent(QPaintEvent* ev) override;
	double m_reference{ 0 };
	CMarketDepth m_depth;
};
