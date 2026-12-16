#include "CChartDrawingController.h"
#include <QwtPlot.h>
#include <QMouseEvent>
#include <QSettings>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <algorithm>

namespace
{
	int Index(const std::vector<CMarketBar>& bars, qint64 time)
	{
		const auto vIter = std::lower_bound(bars.begin(), bars.end(), time, [](const CMarketBar& bar, qint64 value)
		{
			return bar.m_nBeginTime < value;
		});
		return static_cast<int>(vIter - bars.begin());
	}

	QVector<QPointF> Points(const QVariantList& item, const std::vector<CMarketBar>& bars, const std::vector<double>& positions, double right)
	{
		int type = item[0].toInt();
		QPointF first(positions[qMin(int(bars.size()) - 1, Index(bars, item[1].toLongLong()))], item[2].toDouble());
		QPointF last(positions[qMin(int(bars.size()) - 1, Index(bars, item[3].toLongLong()))], item[4].toDouble());
		if (2 == type)
		{
			return { { -1, first.y() }, { qMax(right, double(bars.size())), first.y() } };
		}
		if (3 == type)
		{
			return { { first.x(), 0 }, { first.x(), first.y() * 100 + 1 } };
		}
		if (4 == type)
		{
			return { first, { first.x(), last.y() }, last, { last.x(), first.y() }, first };
		}
		return { first, last };
	}
} // namespace

CChartDrawingController::CChartDrawingController(CUICurve& curve, QObject* parent) : QObject(parent), m_curve(curve)
{
	curve.m_pPricePlot->canvas()->installEventFilter(this);
}

void CChartDrawingController::SetKey(const QString& key)
{
	Cancel();
	m_key = "SecurityDrawings/" + key;
	m_items = QSettings("Mary", "Mary").value(m_key).toList();
	m_selected = -1;
	Refresh();
}

void CChartDrawingController::Save()
{
	QSettings("Mary", "Mary").setValue(m_key, m_items);
	Refresh();
}

bool CChartDrawingController::Cancel()
{
	bool active = m_dragging || 0 != m_tool || m_selected >= 0;
	if (m_dragging && m_selected >= 0)
	{
		if (m_original.empty())
		{
			m_items.removeAt(m_selected);
		}
		else
		{
			m_items[m_selected] = m_original;
		}
	}
	m_dragging = false;
	m_selected = -1;
	m_tool = 0;
	m_curve.m_pPricePlot->canvas()->unsetCursor();
	if (active)
	{
		Refresh();
	}
	return active;
}

void CChartDrawingController::Command(int tool)
{
	int selected = m_selected;
	Cancel();
	if (5 == tool || 6 == tool)
	{
		if (6 == tool)
		{
			m_items.clear();
		}
		else if (selected >= 0 && selected < m_items.size())
		{
			m_items.removeAt(selected);
		}
		Save();
		return;
	}
	m_tool = tool;
	if (0 != tool)
	{
		m_curve.m_pPricePlot->canvas()->setCursor(Qt::CrossCursor);
	}
}

void CChartDrawingController::Refresh()
{
	QwtPlot* plot = m_curve.m_pPricePlot;
	const auto& bars = m_curve.m_hoverBars;
	while (m_lines.size() < m_items.size())
	{
		QwtPlotCurve* line = new QwtPlotCurve();
		line->setItemAttribute(QwtPlotItem::AutoScale, false);
		line->setZ(80);
		line->attach(plot);
		m_lines.append(line);
	}
	for (int i = 0; i < m_lines.size(); ++i)
	{
		QwtPlotCurve* line = m_lines[i];
		line->setVisible(false);
		if (nullptr == bars || bars->empty() || i >= m_items.size())
		{
			continue;
		}
		QVariantList item = m_items[i].toList();
		if (5 != item.size())
		{
			continue;
		}
		line->setSamples(Points(item, *bars, m_curve.m_positions, plot->axisScaleDiv(QwtAxis::XBottom).upperBound()));
		line->setPen(QPen(i == m_selected ? QColor("#ffbf49") : QColor("#529aff"), 2));
		line->setVisible(true);
	}
	plot->replot();
}

bool CChartDrawingController::eventFilter(QObject*, QEvent* ev)
{
	QEvent::Type type = ev->type();
	if (QEvent::MouseButtonPress != type && QEvent::MouseButtonRelease != type && QEvent::MouseMove != type)
	{
		return false;
	}
	QMouseEvent* mouse = static_cast<QMouseEvent*>(ev);
	if (!m_dragging && (QEvent::MouseButtonPress != type || Qt::LeftButton != mouse->button()))
	{
		return false;
	}
	if (nullptr == m_curve.m_hoverBars || m_curve.m_hoverBars->empty())
	{
		return false;
	}
	const auto& bars = *m_curve.m_hoverBars;
	QwtPlot* plot = m_curve.m_pPricePlot;
	QPointF pos = mouse->position();
	int end = static_cast<int>(bars.size()) - 1;
	double position = plot->invTransform(QwtAxis::XBottom, pos.x());
	int x = m_curve.IndexAt(position);
	if (!m_dragging && CurveMode::Intraday == m_curve.GetMode() && 0.51 < qAbs(position - m_curve.m_positions[x]))
	{
		return false;
	}
	double y = plot->invTransform(QwtAxis::YLeft, pos.y());
	qint64 time = bars[x].m_nBeginTime;
	if (QEvent::MouseButtonPress == type)
	{
		m_start = QPointF(x, y);
		m_selected = -1;
		m_original.clear();
		if (0 != m_tool)
		{
			m_selected = static_cast<int>(m_items.size());
			m_items.append(QVariant(QVariantList{ m_tool, time, y, time, y }));
		}
		else
		{
			for (int i = static_cast<int>(m_items.size()) - 1; i >= 0; --i)
			{
				QVariantList item = m_items[i].toList();
				if (5 != item.size())
				{
					continue;
				}
				QPainterPath path;
				for (const QPointF& point : Points(item, bars, m_curve.m_positions, plot->axisScaleDiv(QwtAxis::XBottom).upperBound()))
				{
					QPointF pixel(plot->transform(QwtAxis::XBottom, point.x()), plot->transform(QwtAxis::YLeft, point.y()));
					if (0 == path.elementCount())
					{
						path.moveTo(pixel);
					}
					else
					{
						path.lineTo(pixel);
					}
				}
				QPainterPathStroker stroke;
				stroke.setWidth(12);
				if (stroke.createStroke(path).contains(pos))
				{
					m_selected = i;
					m_original = item;
					break;
				}
			}
		}
		m_dragging = m_selected >= 0;
		Refresh();
		return m_dragging;
	}
	QVariantList item = m_items[m_selected].toList();
	if (m_original.empty())
	{
		item[3] = time;
		item[4] = y;
	}
	else
	{
		for (int i : { 1, 3 })
		{
			int index = Index(bars, m_original[i].toLongLong()) + x - qRound(m_start.x());
			item[i] = static_cast<qint64>(bars[(std::clamp)(index, 0, end)].m_nBeginTime);
			item[i + 1] = m_original[i + 1].toDouble() + y - m_start.y();
		}
	}
	m_items[m_selected] = item;
	if (QEvent::MouseButtonRelease == type)
	{
		m_dragging = false;
		m_tool = 0;
		plot->canvas()->unsetCursor();
		Save();
	}
	else
	{
		Refresh();
	}
	return true;
}
