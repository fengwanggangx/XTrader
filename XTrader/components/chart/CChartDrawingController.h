#pragma once
#include "../CUICurve.h"
#include <QVariantList>
#include <QPointF>

class CChartDrawingController final : public QObject
{
public:
	CChartDrawingController(CUICurve& curve, QObject* parent);
	bool Cancel();
	void Refresh();
	void Command(int tool);
	void SetKey(const QString& key);

private:
	void Save();
	bool eventFilter(QObject* target, QEvent* ev) override;
	CUICurve& m_curve;
	QString m_key;
	QVariantList m_items;
	QVariantList m_original;

	QVector<QwtPlotCurve*> m_lines;
	int m_tool{ 0 };
	int m_selected{ -1 };
	bool m_dragging{ false };
	QPointF m_start;
};
