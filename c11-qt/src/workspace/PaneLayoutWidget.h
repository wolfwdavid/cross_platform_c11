#pragma once

#include "PaneLayout.h"
#include "panel/Panel.h"

#include <QWidget>
#include <QSplitter>
#include <QStackedWidget>
#include <QMap>
#include <QUuid>
#include <functional>

namespace c11 {

class Workspace;
class PaneFrame;

// Renders a PaneLayout tree as nested QSplitters. Each leaf maps to a panel,
// wrapped in a persistent PaneFrame (per-pane tab/title bar) that hosts the
// panel's content widget.
class PaneLayoutWidget : public QWidget {
    Q_OBJECT

public:
    // PanelResolver: given a panel UUID, return its owning Panel.
    using PanelResolver = std::function<Panel *(const QUuid &)>;

    PaneLayoutWidget(Workspace *workspace, PanelResolver resolver, QWidget *parent = nullptr);
    ~PaneLayoutWidget() override;

    void setLayout(const PaneLayout &layout);
    void clear();

signals:
    void panelFocused(const QUuid &panelId);

private:
    QWidget *buildWidget(const PaneLayout &node);
    // Create-or-get the persistent frame for a panel; reparents the panel's
    // content widget into the frame on first creation.
    PaneFrame *frameFor(const QUuid &panelId);
    void destroyFrame(const QUuid &panelId);
    void syncActiveFrame(const QUuid &focusedId);

    Workspace *m_workspace = nullptr;
    PanelResolver m_resolver;
    QWidget *m_rootWidget = nullptr;
    QMap<QUuid, PaneFrame *> m_frames;
};

} // namespace c11
