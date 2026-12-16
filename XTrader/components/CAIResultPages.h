#pragma once

#include "CAIMessageList.h"
#include "../request/ai.pb.h"
#include <QDateTime>
#include <QProgressBar>
#include <QHeaderView>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <algorithm>
#include <cmath>
#include <vector>

namespace AIView
{
	inline QString Time(qint64 timestamp)
	{
		return 0 < timestamp ? QDateTime::fromMSecsSinceEpoch(timestamp).toString("yyyy-MM-dd HH:mm:ss") : QStringLiteral("暂无");
	}

	inline QString Number(bool known, double value, const QString& suffix = QString(), bool sign = false)
	{
		if (!known || !std::isfinite(value))
		{
			return "暂无";
		}
		return (sign && 0 < value ? QStringLiteral("+") : QString()) + QString::number(value, 'f', 2) + suffix;
	}

	inline QString Symbol(const request::ai::Security& security)
	{
		return QString("%1 %2 %3").arg(QString::fromStdString(security.name()), QString::fromStdString(security.code()), QString::fromStdString(security.exchange())).simplified();
	}

	inline QString DraftName(const std::string& type)
	{
		if ("dual_ma_cross" == type)
		{
			return "双均线策略";
		}
		if ("price_breakout" == type)
		{
			return "价格突破";
		}
		if ("trailing_take_profit" == type)
		{
			return "移动止盈";
		}
		if ("take_profit_stop_loss" == type)
		{
			return "止盈止损";
		}
		return {};
	}

	inline QString ScreenName(const request::ai::ScreeningCriteria& criteria)
	{
		return 0 < criteria.breakout_days() ? QString("沪深 A 股 · 突破 %1 日高点").arg(criteria.breakout_days()) : QStringLiteral("沪深 A 股选股");
	}

	inline QString Change(const request::ai::StockRow& row)
	{
		return Number(row.has_change_percent(), row.change_percent(), "%", true);
	}

	inline QColor Trend(double value, bool dark)
	{
		if (0 < value)
		{
			return QColor(dark ? "#FF8086" : "#CF3346");
		}
		return QColor(dark ? "#45D7AB" : "#008666");
	}

	class CDataDelegate final : public QStyledItemDelegate
	{
	public:
		explicit CDataDelegate(QObject* parent) : QStyledItemDelegate(parent)
		{
		}

		void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
		{
			QStyleOptionViewItem cell(option);
			QVariant change = index.data(Qt::UserRole);
			if (change.isValid() && 0 != change.toDouble())
			{
				QColor color = Trend(change.toDouble(), option.widget->window()->property("darkTheme").toBool());
				cell.palette.setColor(QPalette::Text, color);
				cell.palette.setColor(QPalette::HighlightedText, color);
			}
			QStyledItemDelegate::paint(painter, cell, index);
			double fraction = index.data(Qt::UserRole + 1).toDouble();
			if (0 < fraction)
			{
				int width = cell.rect.width() - cell.fontMetrics.horizontalAdvance(index.data().toString()) - 28;
				if (10 < width)
				{
					painter->fillRect(cell.rect.left() + 10, cell.rect.center().y() - 3, qRound(width * fraction), 6, QColor("#5089F6"));
				}
			}
		}
	};

	class CAIPage : public QWidget
	{
	public:
		CAIPage(QWidget* parent, const QString& title, const QString& subtitle) : QWidget(parent)
		{
			setObjectName("aiResultPage");
			setAttribute(Qt::WA_StyledBackground);
			m_layout = new QVBoxLayout(this);
			m_layout->setContentsMargins(22, 20, 22, 20);
			m_layout->setSpacing(14);
			m_layout->addWidget(Label(this, title, "aiHeading"));
			m_layout->addWidget(Label(this, subtitle, "aiMuted"));
		}

	protected:
		QFrame* Panel(QLayout* layout)
		{
			QFrame* panel = new QFrame(this);
			panel->setObjectName("aiPanel");
			QVBoxLayout* body = new QVBoxLayout(panel);
			body->setContentsMargins(16, 12, 16, 12);
			body->setSpacing(5);
			layout->addWidget(panel);
			return panel;
		}

		void Metric(QLayout* row, const QString& title, const QString& value, double change = 0)
		{
			QFrame* panel = Panel(row);
			panel->layout()->addWidget(Label(panel, title, "aiMuted"));
			panel->layout()->addWidget(Label(panel, value, 0 < change ? "aiGain" : 0 > change ? "aiLoss"
																							  : "aiValue"));
		}

		QHBoxLayout* Row()
		{
			QHBoxLayout* row = new QHBoxLayout;
			m_layout->addLayout(row);
			return row;
		}

		QTableWidget* Table(const QStringList& headers, int count)
		{
			QTableWidget* table = new QTableWidget(count, static_cast<int>(headers.size()), this);
			table->setObjectName("aiTable");
			table->setHorizontalHeaderLabels(headers);
			table->setSelectionBehavior(QAbstractItemView::SelectRows);
			table->setSelectionMode(QAbstractItemView::SingleSelection);
			table->setEditTriggers(QAbstractItemView::NoEditTriggers);
			table->setShowGrid(false);
			table->verticalHeader()->setDefaultSectionSize(40);
			table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
			table->setItemDelegate(new CDataDelegate(table));
			m_layout->addWidget(table, 1);
			return table;
		}

		static void Cell(QTableWidget* table, int row, int column, const QString& text, double change = 0, double fraction = 0)
		{
			QTableWidgetItem* item = new QTableWidgetItem(text);
			if (0 != change)
			{
				item->setData(Qt::UserRole, change);
			}
			if (0 < fraction)
			{
				item->setData(Qt::UserRole + 1, fraction);
			}
			item->setTextAlignment(Qt::AlignVCenter | Qt::AlignRight);
			table->setItem(row, column, item);
		}

		QVBoxLayout* m_layout{ nullptr };
	};

	class CAIQuotePage final : public CAIPage
	{
	public:
		CAIQuotePage(QWidget* parent, const request::ai::QuoteDetail& quote, const QString& time) : CAIPage(parent, Symbol(quote.quote().security()), tr("行情快照 · HQMarket　%1").arg(time))
		{
			const request::ai::StockRow& stock = quote.quote();
			double change = stock.change_percent();
			QFrame* panel = Panel(m_layout);
			panel->layout()->addWidget(Label(panel, tr("最新价（元）"), "aiMuted"));
			QLabel* price = Label(panel, Number(quote.has_last_price(), quote.last_price()), "aiPrice");
			price->setProperty("trend", 0 < change ? "up" : 0 > change ? "down"
																	   : "flat");
			panel->layout()->addWidget(price);
			panel->layout()->addWidget(Label(panel, tr("涨跌幅　%1").arg(Change(stock)), 0 < change ? "aiGain" : 0 > change ? "aiLoss"
																															: "aiValue"));
			double ratio = stock.volume_ratio();
			if (stock.has_volume_ratio() && std::isfinite(ratio) && 0 <= ratio)
			{
				m_layout->addWidget(Label(this, tr("成交量对比"), "aiCardTitle"));
				double maximum = qMax(1.0, ratio);
				Volume(tr("当日累计量"), ratio, maximum);
				Volume(tr("五日均量"), 1, maximum);
			}
			m_layout->addStretch();
			m_watch = new QPushButton(tr("加入自选"), this);
			m_layout->addWidget(m_watch, 0, Qt::AlignRight);
		}

		QPushButton* m_watch{ nullptr };

	private:
		void Volume(const QString& label, double value, double maximum)
		{
			QHBoxLayout* row = Row();
			QLabel* caption = new QLabel(label, this);
			caption->setObjectName("aiVolumeLabel");
			row->addWidget(caption);
			QProgressBar* bar = new QProgressBar(this);
			bar->setObjectName("aiVolume");
			bar->setTextVisible(false);
			bar->setRange(0, 1000);
			bar->setValue(qRound(value / maximum * 1000));
			bar->setFixedHeight(10);
			row->addWidget(bar, 1);
			QLabel* amount = new QLabel(Number(true, value, tr(" 倍")), this);
			amount->setObjectName("aiVolumeLabel");
			row->addWidget(amount);
		}
	};

	class CAIScreenPage final : public CAIPage
	{
	public:
		CAIScreenPage(QWidget* parent, const request::ai::StockList& screen, const QString& time, bool history) : CAIPage(parent, ScreenName(screen.criteria()), tr("HQMarket 快照　%1").arg(time))
		{
			const request::ai::ScreeningCriteria& criteria = screen.criteria();
			QStringList filters;
			if (criteria.has_minimum_volume_ratio())
			{
				filters << tr("累计量 / 五日均量 ≥ %1").arg(criteria.minimum_volume_ratio());
			}
			if (criteria.exclude_st())
			{
				filters << tr("剔除 ST");
			}
			if (criteria.sort_by_volume_ratio())
			{
				filters << tr("按量比降序");
			}
			if (!filters.isEmpty())
			{
				m_layout->addWidget(Label(this, filters.join("　·　")));
			}
			QHBoxLayout* metrics = Row();
			int count = screen.rows_size();
			Metric(metrics, tr("命中 / 显示"), tr("%1 / %2 只").arg(screen.match_count()).arg(count));
			Metric(metrics, tr("数据不足 / 股票总数"), tr("%1 / %2 只").arg(screen.missing_data_count()).arg(screen.universe_count()));
			if (history)
			{
				m_layout->addWidget(Label(this, tr("历史快照仅供回看，按序号追问仍引用最新选股结果。"), "aiWarning"));
			}
			else if (0 < count)
			{
				m_layout->addWidget(Label(this, tr("可按序号追问，例如“查第 1 只的行情”"), "aiMuted"));
			}
			if (0 == count)
			{
				m_layout->addWidget(Label(this, tr("暂无符合筛选条件的股票")), 1);
				return;
			}
			m_table = Table({ tr("代码"), tr("名称"), tr("涨跌幅"), tr("累计量 / 五日均量") }, count);
			QHeaderView* header = m_table->horizontalHeader();
			header->setMinimumSectionSize(76);
			header->setSectionResizeMode(3, QHeaderView::Interactive);
			header->resizeSection(3, 184);
			double maximum = 0;
			for (const auto& stock : screen.rows())
			{
				maximum = qMax(maximum, stock.volume_ratio());
			}
			for (int row = 0; row < count; ++row)
			{
				const request::ai::StockRow& stock = screen.rows(row);
				m_table->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(stock.security().code())));
				m_table->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(stock.security().name())));
				Cell(m_table, row, 2, Change(stock), stock.change_percent());
				Cell(m_table, row, 3, Number(stock.has_volume_ratio(), stock.volume_ratio()), 0, 0 < maximum ? stock.volume_ratio() / maximum : 0);
			}
			if (history)
			{
				return;
			}
			QHBoxLayout* actions = Row();
			actions->addStretch();
			m_open = new QPushButton(tr("查看行情"), this);
			m_watch = new QPushButton(tr("加入自选"), this);
			m_open->setEnabled(false);
			m_watch->setEnabled(false);
			actions->addWidget(m_watch);
			actions->addWidget(m_open);
			connect(m_table, &QTableWidget::itemSelectionChanged, this, [this]()
			{
				bool selected = !m_table->selectedItems().isEmpty();
				m_open->setEnabled(selected);
				m_watch->setEnabled(selected);
			});
		}

		QPushButton* m_open{ nullptr };
		QPushButton* m_watch{ nullptr };
		QTableWidget* m_table{ nullptr };
	};

	class CAIPositionPage final : public CAIPage
	{
	public:
		CAIPositionPage(QWidget* parent, const request::ai::PositionSummary& summary, const QString& time) : CAIPage(parent, tr("账户持仓　%1").arg(QString::fromStdString(summary.account_label())), tr("持仓 %1 只　·　缺报价 %2 只　·　HQMarket 估值").arg(summary.rows_size()).arg(summary.unpriced_count()))
		{
			QHBoxLayout* metrics = Row();
			Metric(metrics, tr("持仓总市值（元）"), Number(summary.has_market_value(), summary.market_value()));
			Metric(metrics, tr("浮动盈亏（元）"), Number(summary.has_profit_loss(), summary.profit_loss(), {}, true), summary.profit_loss());
			Distribution(summary);
			int count = summary.rows_size();
			QTableWidget* table = Table({ tr("证券"), tr("持仓数量"), tr("市值（元）"), tr("市值占比"), tr("浮动盈亏（元）") }, count);
			table->verticalHeader()->hide();
			table->horizontalHeader()->setMinimumSectionSize(100);
			for (int row = 0; row < count; ++row)
			{
				const request::ai::PositionRow& position = summary.rows(row);
				QString symbol = Symbol(position.security());
				QTableWidgetItem* item = new QTableWidgetItem(symbol);
				item->setToolTip(symbol);
				table->setItem(row, 0, item);
				Cell(table, row, 1, QString::number(position.quantity()));
				Cell(table, row, 2, Number(position.has_market_value(), position.market_value()));
				Cell(table, row, 3, Number(position.has_weight_percent(), position.weight_percent(), "%"));
				Cell(table, row, 4, Number(position.has_profit_loss(), position.profit_loss(), {}, true), position.profit_loss());
			}
			m_layout->addWidget(Label(this, tr("持仓快照　%1　·　最早报价　%2").arg(time, Time(summary.oldest_quote_time_ms())), "aiMuted"));
		}

	private:
		void Distribution(const request::ai::PositionSummary& summary)
		{
			if (0 != summary.unpriced_count() || 0 >= summary.market_value())
			{
				return;
			}
			std::vector<const request::ai::PositionRow*> weights;
			weights.reserve(summary.rows_size());
			double total = 0;
			for (const auto& position : summary.rows())
			{
				double weight = position.weight_percent();
				if (!position.has_weight_percent() || !std::isfinite(weight) || 0 > weight || 100 < weight)
				{
					return;
				}
				weights.push_back(&position);
				total += weight;
			}
			if (0.1 < std::abs(total - 100))
			{
				return;
			}
			std::stable_sort(weights.begin(), weights.end(), [](const request::ai::PositionRow* left, const request::ai::PositionRow* right)
			{
				return left->weight_percent() > right->weight_percent();
			});
			QStringList colors = { "#5089F6", "#42B9CE", "#9283E7", "#DCA459", "#8598B4", "#A3ACBD" };
			QStringList legend;
			double remaining = total;
			double concentration = 0;
			QLabel* title = Label(this, tr("持仓分布"), "aiCardTitle");
			m_layout->addWidget(title);
			QHBoxLayout* bars = Row();
			bars->setSpacing(2);
			for (size_t i = 0; i < weights.size() && i < 6; ++i)
			{
				const request::ai::PositionRow& position = *weights[i];
				double weight = 5 == i ? remaining : position.weight_percent();
				remaining -= weight;
				if (3 > i)
				{
					concentration += weight;
				}
				if (0 >= weight)
				{
					continue;
				}
				QString name = 5 == i ? tr("其他") : QString::fromStdString(position.security().code());
				QString info = name + " " + Number(true, weight, "%");
				legend << info;
				QFrame* part = new QFrame(this);
				part->setObjectName("aiWeight");
				part->setStyleSheet(QString("background:%1;border-radius:3px;").arg(colors[i]));
				part->setFixedHeight(12);
				part->setToolTip(info);
				bars->addWidget(part, qMax(1, qRound(weight * 100)));
			}
			if (3 <= weights.size())
			{
				title->setText(tr("持仓分布　·　前三大持仓占比 %1").arg(Number(true, concentration, "%")));
			}
			m_layout->addWidget(Label(this, legend.join("　"), "aiMuted"));
		}
	};

	class CAIDraftPage final : public CAIPage
	{
	public:
		CAIDraftPage(QWidget* parent, const request::ai::StrategyDraft& draft, const QString& time) : CAIPage(parent, DraftName(draft.strategy_type()) + tr("草稿"), Symbol(draft.security()) + "　·　" + time)
		{
			m_layout->addWidget(Label(this, tr("未启用"), "aiWarning"));
			const auto& params = draft.parameters();
			auto value = [&params](const char* key)
			{
				const auto mIter = params.find(key);
				return params.end() == mIter || mIter->second.empty() ? QStringLiteral("暂无") : QString::fromStdString(mIter->second);
			};
			auto threshold = [&value](const char* key, const char* mode)
			{
				QString amount = value(key);
				QString unit = value(mode);
				return "暂无" == amount || "暂无" == unit ? QStringLiteral("暂无") : amount + ("percent" == unit ? "%" : " 元");
			};
			auto enabled = [&value, &threshold](const char* flag, const char* key, const char* mode)
			{
				QString state = value(flag);
				return "1" == state ? threshold(key, mode) : "0" == state ? QStringLiteral("关闭")
																		  : QStringLiteral("暂无");
			};
			QString sellMode = value("sell_mode");
			QString sell = "quantity" == sellMode ? tr("卖出 %1 股").arg(value("sell_value")) : "all" == sellMode ? tr("卖出全部持仓")
																												  : tr("暂无");
			QString buy = tr("买入 %1 股").arg(value("buy_value"));
			const std::string& type = draft.strategy_type();
			QHBoxLayout* metrics = Row();
			QStringList rules;
			if ("dual_ma_cross" == type)
			{
				QString period = value("bar_period");
				QString algorithm = value("ma_type");
				QString fast = value("short_window");
				QString slow = value("long_window");
				Metric(metrics, tr("短期均线"), fast + ("1d" == period ? " 日" : "1m" == period ? " 分钟"
																								: ""));
				Metric(metrics, tr("长期均线"), slow + ("1d" == period ? " 日" : "1m" == period ? " 分钟"
																								: ""));
				m_layout->addWidget(Label(this, tr("K 线周期　 %1").arg("1d" == period ? tr("日线") : "1m" == period ? tr("一分钟")
																													 : period)));
				m_layout->addWidget(Label(this, tr("均线算法　 %1").arg(algorithm.toUpper())));
				rules << tr("短期均线上穿长期均线　　%1").arg(buy) << tr("短期均线下穿长期均线　　%1").arg(sell);
			}
			else if ("price_breakout" == type)
			{
				QString direction = value("direction");
				QString action = value("action");
				Metric(metrics, tr("突破方向"), "up" == direction ? tr("向上突破") : "down" == direction ? tr("向下跌破")
																										 : tr("暂无"));
				Metric(metrics, tr("触发价格（元）"), value("trigger_price"));
				rules << tr("触发后　　%1").arg("buy" == action ? buy : "sell" == action ? sell
																						 : tr("暂无"));
			}
			else if ("trailing_take_profit" == type)
			{
				Metric(metrics, tr("启动阈值"), threshold("activation_value", "activation_mode"));
				Metric(metrics, tr("从高点回撤"), threshold("drawdown_value", "drawdown_mode"));
				rules << tr("启动后回撤达到阈值　　%1").arg(sell);
			}
			else
			{
				Metric(metrics, tr("止盈"), enabled("take_profit_enabled", "take_profit_value", "take_profit_mode"));
				Metric(metrics, tr("止损"), enabled("stop_loss_enabled", "stop_loss_value", "stop_loss_mode"));
				rules << tr("触发后　　%1").arg(sell);
			}
			m_layout->addWidget(Label(this, tr("交易规则"), "aiCardTitle"));
			for (const auto& rule : rules)
			{
				QFrame* panel = Panel(m_layout);
				panel->layout()->addWidget(Label(panel, rule));
			}
			m_layout->addStretch();
			m_layout->addWidget(Label(this, tr("草稿未启用。请在编辑器中选择账户并核对参数。"), "aiMuted"));
			m_open = new QPushButton(tr("打开策略编辑器"), this);
			m_open->setObjectName("aiOpenDraft");
			m_layout->addWidget(m_open, 0, Qt::AlignRight);
		}

		QPushButton* m_open{ nullptr };
	};
} // namespace AIView
