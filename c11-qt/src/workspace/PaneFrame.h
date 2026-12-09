#pragma once

#include "PaneLayout.h"
#include "panel/Panel.h"

#include <QWidget>
#include <QUuid>
#include <QPointer>

class QLabel;

namespace c11 {

class Workspace;
class GhosttyWidget;

// A per-pane chrome frame: a tab/title bar (close button, title, toolbar of
// action buttons) and a chevron sub-row, sitting above the panel's own content
// widget. Matches the macOS reference layout.
//
// One PaneFrame is created per panel and lives for the panel's lifetime. The
// panel's content widget (for terminals, the native GhosttyWidget) is reparented
// into the frame exactly once; thereafter only the frame is moved between
// QSplitters during layout rebuilds, so the native surface's parent never
// changes. Call takeContent() before deleting a frame so the panel (which owns
// its content widget) is not double-freed.
class PaneFrame : public QWidget {
    Q_OBJECT

public:
    PaneFrame(Workspace *ws, Panel *panel, QWidget *parent = nullptr);

    QUuid panelId() const { return m_panelId; }

    // Toggle the focused/active accent (orange) vs. muted styling.
    void setActive(bool active);

    // Reparent the hosted content widget out of this frame (to nullptr) and
    // return it, relinquishing any implicit ownership. Used right before the
    // frame is deleted so the owning Panel stays the sole owner of the content.
    QWidget *takeContent();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void setTitle(const QString &title);
    QWidget *buildTabBar();
    QWidget *buildChevronRow();

    Workspace *m_ws = nullptr;
    QUuid m_panelId;
    QPointer<QWidget> m_content;    // panel->contentWidget(), reparented in
    QPointer<GhosttyWidget> m_terminal; // null for browser/markdown panes
    QWidget *m_tabBar = nullptr;
    QWidget *m_toolbar = nullptr;   // action buttons; hidden when the pane is narrow
    QLabel *m_titleLabel = nullptr;
    QLabel *m_chevronLabel = nullptr;
    QString m_title;
    bool m_active = false;
};

} // namespace c11
