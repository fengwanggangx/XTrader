#pragma once

#include <QAbstractTextDocumentLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSvgRenderer>
#include <QTextEdit>
#include <QVBoxLayout>

namespace AIView
{
	inline QLabel* Label(QWidget* parent, const QString& text, const char* name = "aiText")
	{
		QLabel* label = new QLabel(parent);
		label->setObjectName(name);
		label->setTextFormat(Qt::PlainText);
		label->setWordWrap(true);
		label->setText(text);
		label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
		return label;
	}

	class CIcon final : public QWidget
	{
	public:
		CIcon(QWidget* parent, const QString& path, int size) : QWidget(parent)
		{
			setFixedSize(size, size);
			if (path.endsWith(".svg"))
			{
				m_image = QPixmap(size * 2, size * 2);
				m_image.fill(Qt::transparent);
				QSvgRenderer svg(path);
				QPainter painter(&m_image);
				svg.render(&painter);
			}
			else
			{
				m_image = QPixmap(path).scaled(size * 2, size * 2, Qt::KeepAspectRatio, Qt::SmoothTransformation);
			}
		}

	private:
		void paintEvent(QPaintEvent*) override
		{
			QPixmap image = m_image;
			QPainter tint(&image);
			tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
			tint.fillRect(image.rect(), palette().windowText());
			tint.end();
			QPainter painter(this);
			painter.drawPixmap(rect(), image);
		}

		QPixmap m_image;
	};

	// A plain document gives selectable text and a fixed line height without parsing model output as HTML.
	class CMessageText final : public QTextEdit
	{
	public:
		CMessageText(QWidget* parent, const QString& text, const char* name) : QTextEdit(parent)
		{
			setObjectName(name);
			setReadOnly(true);
			setFrameShape(QFrame::NoFrame);
			setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
			setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
			setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
			QFont face("Microsoft YaHei UI");
			face.setPixelSize(14);
			setFont(face);
			QTextDocument* doc = document();
			doc->setDocumentMargin(0);
			setPlainText(text);
			QTextCursor cursor(doc);
			cursor.select(QTextCursor::Document);
			QTextBlockFormat format;
			format.setLineHeight(24, QTextBlockFormat::FixedHeight);
			cursor.setBlockFormat(format);
			setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
			connect(doc->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, this, [this](const QSizeF& size)
			{
				setFixedHeight(qMax(24, qCeil(size.height())));
			});
			setFixedHeight(qMax(24, qCeil(doc->size().height())));
		}

	private:
		void wheelEvent(QWheelEvent* ev) override
		{
			ev->ignore();
		}
	};

	class CAIUserMessage final : public QWidget
	{
	public:
		CAIUserMessage(QWidget* parent, const QString& text) : QWidget(parent)
		{
			QHBoxLayout* row = new QHBoxLayout(this);
			row->setContentsMargins(0, 0, 0, 0);
			row->addStretch();
			m_bubble = new QFrame(this);
			m_bubble->setObjectName("aiBubble");
			QVBoxLayout* layout = new QVBoxLayout(m_bubble);
			layout->setContentsMargins(14, 10, 14, 10);
			CMessageText* body = new CMessageText(m_bubble, text, "aiUserText");
			layout->addWidget(body);
			row->addWidget(m_bubble, 1);
			QFontMetrics metrics = body->fontMetrics();
			for (const auto& line : text.split('\n'))
			{
				m_width = qMax(m_width, metrics.horizontalAdvance(line) + 30);
			}
		}

	private:
		void resizeEvent(QResizeEvent* ev) override
		{
			m_bubble->setMaximumWidth(qMin(m_width, ev->size().width() * 85 / 100));
		}

		int m_width{ 40 };
		QFrame* m_bubble{ nullptr };
	};

	class CAIReplyMessage final : public QWidget
	{
	public:
		CAIReplyMessage(QWidget* parent, const QString& text, qint64 elapsed, const char* name) : QWidget(parent)
		{
			QVBoxLayout* layout = new QVBoxLayout(this);
			layout->setContentsMargins(0, 0, 0, 0);
			layout->setSpacing(6);
			if (0 <= elapsed)
			{
				QHBoxLayout* time = new QHBoxLayout;
				time->setSpacing(6);
				CIcon* clock = new CIcon(this, ":/ai/clock.svg", 16);
				clock->setObjectName("aiClock");
				time->addWidget(clock);
				time->addWidget(Label(this, tr("用时 %1 秒").arg(elapsed / 1000.0, 0, 'f', 1), "aiTime"), 1);
				layout->addLayout(time);
			}
			if (!text.isEmpty())
			{
				layout->addWidget(new CMessageText(this, text, name));
			}
		}
	};

	class CAIResultCard final : public QPushButton
	{
	public:
		CAIResultCard(QWidget* parent, const QString& icon, const QString& title, const QString& summary, const QString& action) : QPushButton(parent)
		{
			setObjectName("aiResultCard");
			setAccessibleName(title + " " + action);
			setCursor(Qt::PointingHandCursor);
			QHBoxLayout* row = new QHBoxLayout(this);
			row->setContentsMargins(14, 12, 14, 12);
			row->setSpacing(12);
			CIcon* badge = new CIcon(this, icon, 26);
			badge->setObjectName("aiBadge");
			row->addWidget(badge);
			QVBoxLayout* info = new QVBoxLayout;
			info->setSpacing(4);
			info->addWidget(Label(this, title, "aiCardTitle"));
			info->addWidget(Label(this, summary, "aiMuted"));
			row->addLayout(info, 1);
			QLabel* link = Label(this, action + "  ↗", "aiLink");
			link->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
			link->setWordWrap(false);
			row->addWidget(link);
			for (QWidget* child : findChildren<QWidget*>())
			{
				child->setAttribute(Qt::WA_TransparentForMouseEvents);
			}
			setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
		}

		QSize sizeHint() const override
		{
			return layout()->sizeHint();
		}
	};

	class CAIMessageList final : public QScrollArea
	{
	public:
		explicit CAIMessageList(QWidget* parent) : QScrollArea(parent)
		{
			setObjectName("aiHistory");
			setFrameShape(QFrame::NoFrame);
			setWidgetResizable(true);
			setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
			Clear();
			QScrollBar* bar = verticalScrollBar();
			connect(bar, &QScrollBar::rangeChanged, this, [this, bar](int, int maximum)
			{
				if (m_follow)
				{
					bar->setValue(maximum);
				}
			});
			connect(bar, &QScrollBar::valueChanged, this, [this, bar](int value)
			{
				m_follow = value >= bar->maximum() - 2;
			});
		}

		void Clear()
		{
			QWidget* content = new QWidget(this);
			content->setObjectName("aiMessages");
			m_layout = new QVBoxLayout(content);
			m_layout->setContentsMargins(12, 14, 12, 14);
			m_layout->setSpacing(14);
			m_layout->setSizeConstraint(QLayout::SetMinAndMaxSize);
			m_layout->addStretch();
			setWidget(content);
			m_follow = true;
		}

		void User(const QString& text)
		{
			Append(new CAIUserMessage(widget(), text));
		}

		void Reply(const QString& text, qint64 elapsed = -1, const char* name = "aiReply")
		{
			Append(new CAIReplyMessage(widget(), text, elapsed, name));
		}

		CAIResultCard* Card(const QString& icon, const QString& title, const QString& summary, const QString& action)
		{
			CAIResultCard* card = new CAIResultCard(widget(), icon, title, summary, action);
			Append(card);
			return card;
		}

	private:
		void Append(QWidget* message)
		{
			m_layout->insertWidget(m_layout->count() - 1, message);
		}

		bool m_follow{ true };
		QVBoxLayout* m_layout{ nullptr };
	};
} // namespace AIView
