#include "Workspace.h"

namespace c11 {

Workspace::Workspace(GhosttyRuntime &runtime,
                     const QString &title,
                     const QString &workingDirectory,
                     QObject *parent,
                     bool withInitialPanel)
    : QObject(parent)
    , m_id(QUuid::createUuid())
    , m_title(title)
    , m_runtime(runtime)
{
    // Create initial terminal panel. Session restore passes withInitialPanel=false
    // so it can populate the workspace from a snapshot without spawning (and then
    // discarding) a throwaway default shell.
    if (withInitialPanel) {
        auto *panel = createTerminalPanel(workingDirectory);
        m_focusedPanelId = panel->id();
    }
}

void Workspace::setLayout(std::unique_ptr<PaneLayout> layout)
{
    m_layout = std::move(layout);
    emit layoutChanged();
}

Workspace::~Workspace()
{
    qDeleteAll(m_panels);
}

void Workspace::setTitle(const QString &title)
{
    if (m_title != title) {
        m_title = title;
        emit titleChanged(effectiveTitle());
    }
}

void Workspace::setCustomTitle(const QString &title)
{
    m_customTitle = title;
    emit titleChanged(effectiveTitle());
}

QString Workspace::effectiveTitle() const
{
    return m_customTitle.isEmpty() ? m_title : m_customTitle;
}

void Workspace::setPinned(bool pinned)
{
    if (m_pinned != pinned) {
        m_pinned = pinned;
        emit pinnedChanged(pinned);
    }
}

TerminalPanel *Workspace::createTerminalPanel(const QString &workingDirectory,
                                               const QString &command)
{
    auto *panel = new TerminalPanel(m_runtime, m_id, workingDirectory, command, this);
    m_panels.insert(panel->id(), panel);

    if (!m_layout) {
        m_layout = PaneLayout::makeLeaf(panel->id());
    }

    connect(panel, &Panel::titleChanged, this, [this, panel]() {
        if (panel->id() == m_focusedPanelId) {
            setTitle(panel->displayTitle());
        }
    });

    emit panelAdded(panel->id());
    emit layoutChanged();
    return panel;
}

BrowserPanel *Workspace::createBrowserPanel(const QUrl &url)
{
    auto *panel = new BrowserPanel(m_id, url, this);
    m_panels.insert(panel->id(), panel);

    if (!m_layout) {
        m_layout = PaneLayout::makeLeaf(panel->id());
    }

    connect(panel, &Panel::titleChanged, this, [this, panel]() {
        if (panel->id() == m_focusedPanelId) {
            setTitle(panel->displayTitle());
        }
    });

    emit panelAdded(panel->id());
    emit layoutChanged();
    return panel;
}

MarkdownPanel *Workspace::createMarkdownPanel(const QString &filePath)
{
    auto *panel = new MarkdownPanel(m_id, filePath, this);
    m_panels.insert(panel->id(), panel);

    if (!m_layout) {
        m_layout = PaneLayout::makeLeaf(panel->id());
    }

    connect(panel, &Panel::titleChanged, this, [this, panel]() {
        if (panel->id() == m_focusedPanelId) {
            setTitle(panel->displayTitle());
        }
    });

    emit panelAdded(panel->id());
    emit layoutChanged();
    return panel;
}

void Workspace::removePanel(const QUuid &panelId)
{
    auto *panel = m_panels.value(panelId);
    if (!panel) return;

    panel->close();
    m_panels.remove(panelId);

    if (m_layout) {
        m_layout->removePanel(panelId);
    }

    // Update focus if the removed panel was focused
    if (m_focusedPanelId == panelId) {
        auto ids = orderedPanelIds();
        m_focusedPanelId = ids.empty() ? QUuid() : ids.front();
        emit focusedPanelChanged(m_focusedPanelId);
    }

    emit panelRemoved(panelId);
    emit layoutChanged();
    delete panel;
}

TerminalPanel *Workspace::addPane(const QString &workingDirectory)
{
    auto *panel = createTerminalPanel(workingDirectory);

    // createTerminalPanel seeds the layout for the first pane only. For later
    // panes we must splice the new leaf into the tree beside an existing one, or
    // it has a live shell but no slot and never renders. Prefer the focused pane;
    // fall back to any existing leaf if focus is unset (e.g. the ctor's initial
    // pane). The new pane itself isn't in the tree yet, so it's never the target.
    if (m_layout) {
        QUuid target = m_focusedPanelId;
        if (target.isNull() || !m_layout->findLeaf(target)) {
            for (const QUuid &id : m_layout->allPanelIds()) {
                if (id != panel->id()) { target = id; break; }
            }
        }
        if (!target.isNull() && target != panel->id() && m_layout->findLeaf(target)) {
            m_layout->splitLeaf(target, panel->id(),
                                PaneLayout::Direction::Horizontal);
        }
    }

    setFocusedPanelId(panel->id());
    emit layoutChanged();
    return panel;
}

void Workspace::splitPanel(const QUuid &existingPanelId,
                            PaneLayout::Direction direction,
                            const QString &workingDirectory,
                            bool insertAfter)
{
    if (!m_layout || !m_layout->findLeaf(existingPanelId)) return;

    auto *newPanel = createTerminalPanel(workingDirectory);
    m_layout->splitLeaf(existingPanelId, newPanel->id(), direction, insertAfter);

    setFocusedPanelId(newPanel->id());
    emit layoutChanged();
}

void Workspace::setFocusedPanelId(const QUuid &id)
{
    if (m_focusedPanelId != id && m_panels.contains(id)) {
        if (auto *old = m_panels.value(m_focusedPanelId)) {
            old->unfocus();
        }
        m_focusedPanelId = id;
        if (auto *p = m_panels.value(id)) {
            p->focus();
            // The title mirrors the focused pane; without this it kept the
            // previously focused (possibly closed) pane's title.
            setTitle(p->displayTitle());
        }
        emit focusedPanelChanged(id);
    }
}

std::vector<QUuid> Workspace::orderedPanelIds() const
{
    return m_layout ? m_layout->allPanelIds() : std::vector<QUuid>{};
}

} // namespace c11
