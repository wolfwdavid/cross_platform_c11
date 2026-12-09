#include "PaneFrame.h"

#include "Workspace.h"
#include "panel/TerminalPanel.h"
#include "theme/ThemeManager.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QMenu>
#include <QApplication>
#include <QPainter>
#include <QPixmap>
#include <QIcon>
#include <QPushButton>
#include <QMouseEvent>
#include <QFileDialog>
#include <QUrl>

namespace c11 {

namespace {

QColor accentColor()
{
    const QColor c = ThemeManager::instance().activeTheme().accentColor;
    return c.isValid() ? c : QColor("#e88a1a");
}

constexpr const char *kMutedColor = "#888888";

enum class Glyph { Terminal, Globe, Doc, SplitRight, SplitDown, Plus, Close };

// Line icons drawn in code: no asset files, crisp at any display scale, and
// they take the theme's text colour (emoji glyphs were coloured and uneven).
QIcon paintIcon(Glyph g)
{
    const qreal dpr = qApp->devicePixelRatio();
    QPixmap pm(QSize(16, 16) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(qApp->palette().color(QPalette::WindowText), 1.3,
                  Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const QRectF box(2.5, 3.5, 11, 9);
    switch (g) {
    case Glyph::Terminal:
        p.drawPolyline(QPolygonF{{3, 4.5}, {7, 8}, {3, 11.5}});
        p.drawLine(QPointF(8.5, 12), QPointF(13, 12));
        break;
    case Glyph::Globe:
        p.drawEllipse(QPointF(8, 8), 5.5, 5.5);
        p.drawEllipse(QPointF(8, 8), 2.3, 5.5);
        p.drawLine(QPointF(2.5, 8), QPointF(13.5, 8));
        break;
    case Glyph::Doc:
        p.drawPolygon(QPolygonF{{4, 2.5}, {9.5, 2.5}, {12, 5}, {12, 13.5}, {4, 13.5}});
        p.drawLine(QPointF(6, 8), QPointF(10, 8));
        p.drawLine(QPointF(6, 10.5), QPointF(10, 10.5));
        break;
    case Glyph::SplitRight:
        p.drawRoundedRect(box, 1.5, 1.5);
        p.drawLine(QPointF(8, 3.5), QPointF(8, 12.5));
        break;
    case Glyph::SplitDown:
        p.drawRoundedRect(box, 1.5, 1.5);
        p.drawLine(QPointF(2.5, 8), QPointF(13.5, 8));
        break;
    case Glyph::Plus:
        p.drawLine(QPointF(8, 3.5), QPointF(8, 12.5));
        p.drawLine(QPointF(3.5, 8), QPointF(12.5, 8));
        break;
    case Glyph::Close:
        p.drawLine(QPointF(4.5, 4.5), QPointF(11.5, 11.5));
        p.drawLine(QPointF(11.5, 4.5), QPointF(4.5, 11.5));
        break;
    }
    return QIcon(pm);
}

// A compact, flat toolbar button with a tooltip.
QToolButton *makeToolButton(const QString &tip, QWidget *parent)
{
    auto *b = new QToolButton(parent);
    b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);
    b->setAutoRaise(true);
    b->setFocusPolicy(Qt::NoFocus);
    b->setFixedSize(22, 22);
    return b;
}

QToolButton *makeToolButton(Glyph g, const QString &tip, QWidget *parent)
{
    auto *b = makeToolButton(tip, parent);
    b->setIcon(paintIcon(g));
    b->setIconSize(QSize(16, 16));
    return b;
}

} // namespace

PaneFrame::PaneFrame(Workspace *ws, Panel *panel, QWidget *parent)
    : QWidget(parent)
    , m_ws(ws)
    , m_panelId(panel->id())
{
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(0);

    if (auto *tp = dynamic_cast<TerminalPanel *>(panel)) m_terminal = tp->ghosttyWidget();

    m_tabBar = buildTabBar();
    box->addWidget(m_tabBar);
    box->addWidget(buildChevronRow());

    // Host the panel's content widget below the chrome — reparented in once.
    m_content = panel->contentWidget();
    if (m_content) {
        m_content->setParent(this);
        box->addWidget(m_content, 1);
    } else {
        box->addStretch(1);
    }

    setTitle(panel->displayTitle());
    connect(panel, &Panel::titleChanged, this, &PaneFrame::setTitle);

    // Clicking inside the terminal surface should also move workspace focus so
    // the accent follows the click. focusInEvent is a cold path (not typing).
    if (auto *tp = dynamic_cast<TerminalPanel *>(panel)) {
        if (auto *gw = tp->ghosttyWidget()) {
            connect(gw, &GhosttyWidget::focusReceived, this, [this]() {
                if (m_ws) m_ws->setFocusedPanelId(m_panelId);
            });
        }
    }

    setActive(false);
}

QWidget *PaneFrame::buildTabBar()
{
    auto *bar = new QWidget(this);
    bar->setObjectName("paneTabBar");
    bar->setFixedHeight(28);
    // Ignored: the chrome must not set a minimum pane width. Otherwise many
    // side-by-side panes force the window wider than the screen; clip instead.
    bar->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(6, 0, 6, 0);
    row->setSpacing(2);

    // Left: close (X) button.
    auto *closeLeft = makeToolButton(Glyph::Close, tr("Close pane"), bar);
    connect(closeLeft, &QToolButton::clicked, this, [this]() {
        if (m_ws) m_ws->removePanel(m_panelId);
    });
    row->addWidget(closeLeft);

    // Title.
    m_titleLabel = new QLabel(bar);
    m_titleLabel->setObjectName("paneTitle");
    row->addWidget(m_titleLabel);
    row->addStretch(1);

    // Right: toolbar of actions, grouped so a narrow pane can hide them whole
    // (see resizeEvent) instead of squashing them on top of each other.
    m_toolbar = new QWidget(bar);
    row->addWidget(m_toolbar);
    row = new QHBoxLayout(m_toolbar);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(2);
    bar = m_toolbar;
    // Font size menu; terminal panes only (ghostty owns the font).
    if (m_terminal) {
        auto *font = makeToolButton(tr("Font size"), bar);
        font->setText("A");
        auto *menu = new QMenu(font);
        const auto add = [this, menu](const QString &label, const char *action) {
            menu->addAction(label, this, [this, action]() {
                if (m_terminal) m_terminal->bindingAction(action);
            });
        };
        add(tr("Bigger"), "increase_font_size:1");
        add(tr("Smaller"), "decrease_font_size:1");
        add(tr("Reset"), "reset_font_size");
        font->setMenu(menu);
        font->setPopupMode(QToolButton::InstantPopup);
        font->setStyleSheet("QToolButton::menu-indicator { image: none; }");
        row->addWidget(font);
    }

    auto *terminal = makeToolButton(Glyph::Terminal, tr("New terminal pane"), bar);
    connect(terminal, &QToolButton::clicked, this, [this]() {
        if (m_ws) m_ws->addPane();
    });
    row->addWidget(terminal);

    auto *globe = makeToolButton(Glyph::Globe, tr("Open browser"), bar);
    connect(globe, &QToolButton::clicked, this, [this]() {
        if (!m_ws) return;
        auto *p = m_ws->createBrowserPanel(QUrl("https://duckduckgo.com"));
        if (m_ws->layout())
            m_ws->layout()->splitLeaf(m_panelId, p->id(), PaneLayout::Direction::Horizontal);
        m_ws->setFocusedPanelId(p->id());
        emit m_ws->layoutChanged();
    });
    row->addWidget(globe);

    auto *doc = makeToolButton(Glyph::Doc, tr("Open markdown"), bar);
    connect(doc, &QToolButton::clicked, this, [this]() {
        if (!m_ws) return;
        QString path = QFileDialog::getOpenFileName(this, tr("Open Markdown File"),
                                                    QString(), tr("Markdown (*.md *.markdown);;All (*)"));
        if (path.isEmpty()) return;
        auto *p = m_ws->createMarkdownPanel(path);
        if (m_ws->layout())
            m_ws->layout()->splitLeaf(m_panelId, p->id(), PaneLayout::Direction::Horizontal);
        m_ws->setFocusedPanelId(p->id());
        emit m_ws->layoutChanged();
    });
    row->addWidget(doc);

    auto *splitRight = makeToolButton(Glyph::SplitRight, tr("Split right"), bar);
    connect(splitRight, &QToolButton::clicked, this, [this]() {
        if (m_ws) m_ws->splitPanel(m_panelId, PaneLayout::Direction::Horizontal);
    });
    row->addWidget(splitRight);

    auto *splitDown = makeToolButton(Glyph::SplitDown, tr("Split down"), bar);
    connect(splitDown, &QToolButton::clicked, this, [this]() {
        if (m_ws) m_ws->splitPanel(m_panelId, PaneLayout::Direction::Vertical);
    });
    row->addWidget(splitDown);

    auto *add = makeToolButton(Glyph::Plus, tr("New pane"), bar);
    connect(add, &QToolButton::clicked, this, [this]() {
        if (m_ws) m_ws->addPane();
    });
    row->addWidget(add);

    auto *closeRight = makeToolButton(Glyph::Close, tr("Close pane"), bar);
    connect(closeRight, &QToolButton::clicked, this, [this]() {
        if (m_ws) m_ws->removePanel(m_panelId);
    });
    row->addWidget(closeRight);

    return bar->parentWidget();
}

QWidget *PaneFrame::buildChevronRow()
{
    auto *rowW = new QWidget(this);
    rowW->setObjectName("paneChevronRow");
    rowW->setFixedHeight(22);
    rowW->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    auto *row = new QHBoxLayout(rowW);
    row->setContentsMargins(8, 0, 8, 0);
    row->setSpacing(6);

    m_chevronLabel = new QLabel(rowW);
    m_chevronLabel->setObjectName("paneChevron");
    row->addWidget(m_chevronLabel);
    row->addStretch(1);

    auto *chevron = new QLabel(QString::fromUtf8("›"), rowW); // ›
    chevron->setObjectName("paneChevronGlyph");
    row->addWidget(chevron);

    return rowW;
}

void PaneFrame::setTitle(const QString &title)
{
    m_title = title;
    if (m_titleLabel) m_titleLabel->setText(title);
    if (m_chevronLabel) m_chevronLabel->setText(title);
}

void PaneFrame::setActive(bool active)
{
    m_active = active;
    const QString color = active ? accentColor().name() : QString::fromLatin1(kMutedColor);
    const QString weight = active ? "600" : "400";
    if (m_titleLabel)
        m_titleLabel->setStyleSheet(QString("color: %1; font-weight: %2;").arg(color, weight));
    if (m_chevronLabel)
        m_chevronLabel->setStyleSheet(QString("color: %1;").arg(color));
    if (m_tabBar)
        m_tabBar->setStyleSheet(active
            ? QString("#paneTabBar { border-top: 2px solid %1; }").arg(accentColor().name())
            : QString("#paneTabBar { border-top: 2px solid transparent; }"));
}

QWidget *PaneFrame::takeContent()
{
    QWidget *c = m_content;
    if (m_content) {
        m_content->setParent(nullptr);
        m_content = nullptr;
    }
    return c;
}

void PaneFrame::resizeEvent(QResizeEvent *event)
{
    // 8 buttons + close + a few title characters need roughly this much.
    if (m_toolbar) m_toolbar->setVisible(width() >= 300);
    QWidget::resizeEvent(event);
}

void PaneFrame::mousePressEvent(QMouseEvent *event)
{
    if (m_ws) m_ws->setFocusedPanelId(m_panelId);
    QWidget::mousePressEvent(event);
}

} // namespace c11
