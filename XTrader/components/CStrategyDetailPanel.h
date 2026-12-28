#pragma once
#include "CTableTypes.h"
#include "CTableData.h"
#include <QSplitter>
#include "CUIStyle.h"
#include <QDateTime>
#include <QApplication>
#include <QGridLayout>
#include <QFrame>
#include <QPainter>
#include <QHeaderView>
#include <QLabel>
#include <QHelpEvent>
#include <QToolTip>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QTabWidget>
#include <QTextBrowser>
#include <QJsonArray>
#include <QJsonObject>

namespace strategy
{
	inline QColor StatusColor(const QString& status, bool dark)
	{
		if (status == "运行中")
		{
			return QColor(dark ? "#47d7ae" : "#148566");
		}
		if (status == "异常")
		{
			return QColor(dark ? "#ff8383" : "#c43a3a");
		}
		if (status.contains("暂停") || status == "停止中")
		{
			return QColor(dark ? "#ffbf67" : "#a26309");
		}
		if (status == "启动中")
		{
			return QColor(dark ? "#72adff" : "#2667c7");
		}
		return QColor(dark ? "#b2c1d5" : "#536174");
	}

	class CInstanceDelegate final : public QStyledItemDelegate
	{
	public:
		using QStyledItemDelegate::QStyledItemDelegate;

		void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
		{
			QStyleOptionViewItem cell(option);
			bool selected = cell.state.testFlag(QStyle::State_Selected);
			bool dark = 128 > cell.palette.base().color().lightness();
			int column = index.column();
			painter->save();
			if (selected)
			{
				painter->fillRect(cell.rect, QColor(dark ? "#1e3e81" : "#edf5fd"));
				cell.state &= ~(QStyle::State_Selected | QStyle::State_HasFocus);
			}
			QString value = index.data().toString();
			painter->setFont(cell.font);
			QRect rect = cell.rect.adjusted(6, 0, -4, 0);
			if (5 == column)
			{
				QColor color = StatusColor(value, dark);
				QColor fill = color;
				fill.setAlpha(dark ? 55 : 28);
				painter->setRenderHint(QPainter::Antialiasing);
				painter->setPen(Qt::NoPen);
				painter->setBrush(fill);
				rect.setHeight(26);
				rect.moveCenter(cell.rect.center());
				painter->drawRoundedRect(rect, 4, 4);
				painter->setPen(color);
				if (!value.isEmpty())
				{
					value.prepend("● ");
				}
				painter->drawText(rect, Qt::AlignCenter, painter->fontMetrics().elidedText(value, Qt::ElideRight, rect.width()));
			}
			else
			{
				painter->setPen(cell.palette.text().color());
				painter->drawText(rect, Qt::AlignLeft | Qt::AlignVCenter, painter->fontMetrics().elidedText(value, Qt::ElideRight, rect.width()));
			}
			painter->setPen(cell.palette.mid().color());
			painter->drawLine(cell.rect.bottomLeft(), cell.rect.bottomRight());
			painter->restore();
		}

		bool helpEvent(QHelpEvent* ev, QAbstractItemView* view, const QStyleOptionViewItem& option, const QModelIndex& index) override
		{
			QToolTip::showText(ev->globalPos(), index.data().toString().toHtmlEscaped(), view);
			return true;
		}
	};

	inline void SetupInstanceTable(CDataTable& data, CUITable& table, QSplitter& splitter, const QString& key)
	{
		DefineTable(data, { { 1, "策略名称", DataType::String }, { 2, "策略模板", DataType::String }, { 3, "交易券商", DataType::String }, { 4, "交易账户", DataType::String }, { 5, "标的数量", DataType::Int64 }, { 6, "状态", DataType::String } });
		PublishTable(data, table, {});
		table.setShowGrid(false);
		table.setAlternatingRowColors(false);
		table.setItemDelegate(new CInstanceDelegate(&table));
		table.verticalHeader()->setDefaultSectionSize(40);
		QHeaderView* header = table.horizontalHeader();
		header->setFixedHeight(38);
		header->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
		table.SetHeaderTable(key);
		header->setStretchLastSection(false);
		int widths[] = { 80, 108, 80, 108, 74, 96 };
		for (int i = 0; i < 6; ++i)
		{
			table.setColumnWidth(i, widths[i]);
		}
		table.horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
		table.horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
		splitter.setHandleWidth(8);
		splitter.setChildrenCollapsible(false);
		splitter.setSizes({ 620, 500 });
	}

	class CStrategyDetailPanel
	{
	public:
		using _TyRows = QList<QStringList>;

		static QVBoxLayout* SectionLayout(QFrame* panel, const QString& title)
		{
			panel->setProperty("strategySection", true);
			QVBoxLayout* layout = new QVBoxLayout(panel);
			layout->setContentsMargins(10, 8, 10, 8);
			QHBoxLayout* heading = new QHBoxLayout();
			heading->setSpacing(8);
			QFrame* accent = new QFrame(panel);
			accent->setObjectName("strategySectionAccent");
			accent->setFixedSize(3, 13);
			heading->addWidget(accent, 0, Qt::AlignVCenter);
			QLabel* label = new QLabel(title, panel);
			label->setObjectName("strategySectionTitle");
			heading->addWidget(label, 1);
			layout->addLayout(heading);
			return layout;
		}

		static QTableWidget* SecuritiesTable(QVBoxLayout* page)
		{
			return Table(page, { "标的代码", "标的名称", "交易所" });
		}

		static void FillSecurities(QTableWidget* table, const _TyRows& rows)
		{
			Fill(table, rows, false);
		}

		void Setup(QTabWidget* tabs, QLabel* runtime)
		{
			QWidget* corner = new QWidget(tabs);
			QHBoxLayout* heading = new QHBoxLayout(corner);
			heading->setContentsMargins(0, 0, 4, 0);
			m_name = new QLabel(corner);
			m_name->setTextFormat(Qt::PlainText);
			m_name->setStyleSheet("font-size:17px;font-weight:600;");
			m_state = new QLabel(corner);
			heading->addWidget(m_name);
			heading->addWidget(m_state);
			tabs->setCornerWidget(corner);
			QVBoxLayout* basic = Page(tabs->widget(0));
			m_account = Table(Section(basic, "账户信息"), { "字段", "值" });
			m_account->horizontalHeader()->hide();
			m_account->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
			m_account->setColumnWidth(0, 150);
			m_securities = SecuritiesTable(Section(basic, "策略标的"));
			m_parameters = Table(Section(basic, "策略参数"), { "参数", "当前值", "说明" });
			basic->addStretch();
			QVBoxLayout* profit = Page(tabs->widget(1));
			Metrics(Section(profit, "盈亏统计"), { "累计盈亏", "浮动盈亏", "实现盈亏", "今日盈亏", "持仓市值", "策略总权益", "胜率", "盈亏比", "年化收益率" });
			QVBoxLayout* positions = Section(profit, "持仓信息");
			m_positions = Table(positions, { "标的代码", "持仓\n数量", "成本价", "当前价", "持仓市值", "持仓盈亏\n盈亏比例", "当日盈亏\n当日盈亏比" });
			m_positions->setStyleSheet("QTableWidget{font-size:12px;} QHeaderView::section{padding:3px;}");
			m_positions->setObjectName("strategyPositions");
			m_positions->horizontalHeader()->setMinimumHeight(44);
			m_positions->horizontalHeader()->setStretchLastSection(true);
			m_positions->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
			m_positions->verticalHeader()->setDefaultSectionSize(52);
			m_empty = new QLabel("暂无策略持仓数据", positions->parentWidget());
			Fill(m_positions, {});
			m_empty->setAlignment(Qt::AlignCenter);
			positions->addWidget(m_empty);
			profit->addStretch();
			QVBoxLayout* monitor = Page(tabs->widget(2));
			Metrics(Section(monitor, "运行指标"), { "启动时间", "运行时长", "累计盈亏", "持仓市值", "交易笔数", "策略状态", "浮动盈亏", "最大回撤", "风险度" });
			QVBoxLayout* logs = Section(monitor, "运行日志");
			m_logs = new QTextBrowser(logs->parentWidget());
			m_logs->setObjectName("strategyLogs");
			m_logs->setFrameShape(QFrame::NoFrame);
			m_logs->setMinimumHeight(190);
			m_logs->setToolTip("显示本次实例最近 32 条运行事件");
			m_logs->setPlaceholderText("暂无运行日志");
			logs->addWidget(m_logs);
			runtime->setTextFormat(Qt::PlainText);
			runtime->setWordWrap(true);
			Section(monitor, "运行详情")->addWidget(runtime);
			monitor->addStretch();
		}

		void Update(const QString& name, const QString& status, const _TyRows& account, const _TyRows& securities, const _TyRows& parameters)
		{
			m_name->setText(m_name->fontMetrics().elidedText(name, Qt::ElideRight, 86));
			m_name->setToolTip(name.toHtmlEscaped());
			m_state->setText(status.isEmpty() ? QString() : "● " + status);
			m_state->setVisible(!status.isEmpty());
			QColor color = StatusColor(status, 128 > QApplication::palette().window().color().lightness());
			m_state->setStyleSheet(QString("color:%1;background:rgba(%2,%3,%4,32);border-radius:4px;padding:2px 8px;").arg(color.name()).arg(color.red()).arg(color.green()).arg(color.blue()));
			Fill(m_account, account);
			Fill(m_securities, securities);
			Fill(m_parameters, parameters);
			m_metrics[14]->setText(m_state->text().isEmpty() ? "--" : m_state->text());
			m_metrics[14]->setStyleSheet("font-size:13px;color:" + color.name() + ";");
		}

		void Dashboard(quint64 id, const QJsonObject& panel, const QHash<QString, QString>& names)
		{
			qint64 start = panel.value("start").toInteger();
			qint64 end = panel.value("end").toInteger();
			if (0 < start)
			{
				m_metrics[9]->setText(QDateTime::fromMSecsSinceEpoch(start).toString("yyyy-MM-dd HH:mm:ss"));
				qint64 seconds = qMax<qint64>(0, ((0 < end ? end : QDateTime::currentMSecsSinceEpoch()) - start) / 1000);
				m_metrics[10]->setText(QString("%1天 %2小时 %3分").arg(seconds / 86400).arg(seconds / 3600 % 24).arg(seconds / 60 % 60));
			}
			else
			{
				m_metrics[9]->setText("--");
				m_metrics[10]->setText("--");
			}
			QJsonObject performance = panel.value("performance").toObject();
			QJsonArray logs = panel.value("logs").toArray();
			if (id != m_id || logs != m_entries)
			{
				int scroll = id == m_id ? m_logs->verticalScrollBar()->value() : 0;
				QString html;
				for (qsizetype index = logs.size(); 0 < index; --index)
				{
					QJsonObject entry = logs.at(index - 1).toObject();
					QString level = entry.value("level").toString();
					QString time = QDateTime::fromMSecsSinceEpoch(entry.value("time").toInteger()).toString("HH:mm:ss");
					QString color = "ERROR" == level ? "#d65353" : "WARN" == level ? "#bd831e"
																				   : "#4988bd";
					html += QString("<p style='margin:5px 0'>[%1] &nbsp;<span style='color:%2'><b>%3</b></span>&nbsp; %4</p>").arg(time, color, level.toHtmlEscaped(), entry.value("text").toString().toHtmlEscaped());
				}
				m_logs->setHtml(html);
				m_logs->verticalScrollBar()->setValue(scroll);
				m_entries = logs;
			}
			bool dark = 128 > QApplication::palette().window().color().lightness();
			if (id == m_id && performance == m_performance && m_name_count == names.size() && m_dark == dark)
			{
				return;
			}
			m_id = id;
			m_name_count = names.size();
			m_dark = dark;
			m_performance = performance;
			static QStringList keys = { "total", "floating", "realized", "today", "market", "equity", "win_rate", "payoff", "annualized", "", "", "total", "market", "trades", "", "floating", "drawdown", "risk" };
			for (int i = 0; i < keys.size(); ++i)
			{
				const QString& key = keys[i];
				if (key.isEmpty())
				{
					continue;
				}
				QJsonValue value = performance.value(key);
				QString text = "--";
				bool signedValue = 3 >= i || 11 == i || 15 == i;
				if (value.isDouble())
				{
					if (13 == i)
					{
						text = QString("%1 笔").arg(value.toInteger());
					}
					else if (7 == i || 17 == i)
					{
						text = QString::number(value.toDouble(), 'f', 2);
					}
					else if (6 == i || 8 == i || 16 == i)
					{
						text = QString::number(value.toDouble(), 'f', 2) + "%";
					}
					else
					{
						text = Money(value, signedValue);
					}
				}
				if ((1 == i || 3 == i) && value.isDouble())
				{
					qint64 basis = performance.value(1 == i ? "held_cost" : "today_base").toInteger();
					if (0 < basis)
					{
						text += QString(" (%1%2%)").arg(0 < value.toInteger() ? "+" : "").arg(100 * value.toDouble() / basis, 0, 'f', 2);
					}
				}
				if (13 == i && performance.contains("win_rate"))
				{
					text += QString(" (胜率 %1%)").arg(performance.value("win_rate").toDouble(), 0, 'f', 1);
				}
				if (6 == i && performance.contains("trades") && value.isDouble())
				{
					text += QString(" (%1笔成交)").arg(performance.value("trades").toInteger());
				}
				QLabel* label = m_metrics[i];
				label->setText(text);
				label->setToolTip(text + "\n仅统计当前委托与成交快照可归属的交易，胜率按非零盈亏卖出成交计算。");
				QPalette palette = label->palette();
				palette.setColor(QPalette::WindowText, signedValue && 0 != value.toInteger() ? ProfitColor(value.toInteger()) : label->parentWidget()->palette().windowText().color());
				label->setPalette(palette);
			}
			_TyRows rows;
			for (const QJsonValue& value : performance.value("positions").toArray())
			{
				QJsonObject position = value.toObject();
				QString symbol = position.value("symbol").toString();
				qint64 quantity = position.value("quantity").toInteger();
				if (0 >= quantity)
				{
					continue;
				}
				QJsonValue cost = position.value("cost"), market = position.value("value"), daily = position.value("today");
				QJsonValue profit = market.isDouble() && cost.isDouble() ? QJsonValue(market.toInteger() - cost.toInteger()) : QJsonValue();
				rows.append({ symbol + "\n" + names.value(symbol, "--"), QLocale(QLocale::English).toString(quantity), Price(cost, quantity), Price(market, quantity), Money(market, false), Change(profit, cost), Change(daily, position.value("today_base")) });
			}
			m_empty->setVisible(rows.isEmpty());
			m_empty->setText(performance.contains("positions") ? "当前无持仓" : "暂无可归属的策略持仓数据");
			if (!rows.isEmpty())
			{
				rows.append({ "汇总", "", "", "", Money(performance.value("market"), false), Money(performance.value("floating"), true), Money(performance.value("today"), true) });
			}
			Fill(m_positions, rows);
			for (int row = 0; row < rows.size(); ++row)
			{
				for (int col : { 5, 6 })
				{
					QTableWidgetItem* item = m_positions->item(row, col);
					QString text = item->text();
					if (text.startsWith('+') || (text.startsWith('-') && !text.startsWith("--")))
					{
						item->setForeground(ProfitColor(text.startsWith('+') ? 1 : -1));
					}
					else
					{
						item->setForeground(QBrush());
					}
				}
			}
		}

	private:
		static QString Price(const QJsonValue& value, qint64 quantity)
		{
			return value.isDouble() ? QString::number(value.toDouble() / 100 / quantity, 'f', 2) : "--";
		}

		static QString Money(const QJsonValue& value, bool sign)
		{
			if (!value.isDouble())
			{
				return "--";
			}
			return (sign && 0 < value.toInteger() ? QString("+") : QString()) + QLocale(QLocale::English).toString(value.toDouble() / 100, 'f', 2);
		}

		static QString Change(const QJsonValue& value, const QJsonValue& basis)
		{
			QString text = Money(value, true);
			if (value.isDouble() && 0 < basis.toInteger())
			{
				text += "\n";
				if (0 < value.toInteger())
				{
					text += "+";
				}
				text += QString::number(100 * value.toDouble() / basis.toDouble(), 'f', 2) + "%";
			}
			return text;
		}

		static QColor ProfitColor(qint64 cents)
		{
			return 0 < cents ? UIStyle::PriceUp : UIStyle::PriceDown();
		}

		quint64 m_id{};
		bool m_dark{};
		qsizetype m_name_count{ -1 };
		QJsonObject m_performance;
		QJsonArray m_entries;
		static QVBoxLayout* Page(QWidget* page)
		{
			QVBoxLayout* layout = new QVBoxLayout(page);
			layout->setContentsMargins(7, 0, 7, 0);
			QScrollArea* scroll = new QScrollArea(page);
			scroll->setFrameShape(QFrame::NoFrame);
			scroll->setWidgetResizable(true);
			QWidget* body = new QWidget(scroll);
			scroll->setWidget(body);
			layout->addWidget(scroll);
			QVBoxLayout* content = new QVBoxLayout(body);
			content->setContentsMargins(4, 6, 4, 8);
			content->setSpacing(8);
			return content;
		}

		static QVBoxLayout* Section(QVBoxLayout* page, const QString& title)
		{
			QFrame* panel = new QFrame(page->parentWidget());
			page->addWidget(panel);
			return SectionLayout(panel, title);
		}

		static QTableWidget* Table(QVBoxLayout* layout, const QStringList& headers)
		{
			QTableWidget* table = new QTableWidget(0, headers.size(), layout->parentWidget());
			table->setHorizontalHeaderLabels(headers);
			table->verticalHeader()->hide();
			table->verticalHeader()->setDefaultSectionSize(36);
			table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
			table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
			table->setShowGrid(false);
			table->setFrameShape(QFrame::NoFrame);
			table->setEditTriggers(QAbstractItemView::NoEditTriggers);
			table->setSelectionMode(QAbstractItemView::NoSelection);
			table->setWordWrap(false);
			layout->addWidget(table);
			return table;
		}

		static void Fill(QTableWidget* table, const _TyRows& rows, bool bFitHeight = true)
		{
			int count = rows.size();
			table->setRowCount(count);
			for (int row = 0; row < count; ++row)
			{
				for (int col = 0; col < rows[row].size(); ++col)
				{
					QTableWidgetItem* item = table->item(row, col);
					if (nullptr == item)
					{
						item = new QTableWidgetItem;
						table->setItem(row, col, item);
					}
					QString value = rows[row][col].isEmpty() && 7 != table->columnCount() ? "--" : rows[row][col];
					item->setText(value);
					item->setToolTip(value.toHtmlEscaped());
				}
			}
			if (!bFitHeight)
			{
				return;
			}
			table->setFixedHeight((table->horizontalHeader()->isHidden() ? 0 : table->horizontalHeader()->sizeHint().height()) + qMin(10, count) * table->verticalHeader()->defaultSectionSize() + 2 + (7 == table->columnCount() ? 20 : 0));
		}

		void Metrics(QVBoxLayout* layout, const QStringList& titles)
		{
			QGridLayout* grid = new QGridLayout;
			grid->setVerticalSpacing(8);
			layout->addLayout(grid);
			for (int i = 0; i < titles.size(); ++i)
			{
				QLabel* title = new QLabel(titles[i], layout->parentWidget());
				title->setStyleSheet("font-size:12px;color:palette(placeholder-text);");
				QLabel* value = new QLabel("--", layout->parentWidget());
				value->setStyleSheet("font-size:13px;");
				value->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
				grid->addWidget(title, 2 * (i / 3), i % 3);
				grid->addWidget(value, 2 * (i / 3) + 1, i % 3);
				grid->setColumnStretch(i % 3, 1);
				value->setObjectName("strategyMetric" + QString::number(m_metrics.size()));
				m_metrics.append(value);
			}
		}

		QLabel* m_name{};
		QLabel* m_state{};
		QLabel* m_empty{};
		QTextBrowser* m_logs{};
		QList<QLabel*> m_metrics;
		QTableWidget* m_account{};
		QTableWidget* m_securities{};
		QTableWidget* m_parameters{};
		QTableWidget* m_positions{};
	};
} // namespace strategy
