#include "PaneLayoutWidget.h"

#include "PaneFrame.h"
#include "Workspace.h"

#include <QVBoxLayout>
#include <QSplitter>

namespace c11 {

PaneLayoutWidget::PaneLayoutWidget(Workspace *workspace, PanelResolver resolver, QWidget *parent)
    : QWidget(parent)
    , m_workspace(workspace)
    , m_resolver(std::move(resolver))
{
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(0);

    if (m_workspace) {
        connect(m_workspace, &Workspace::focusedPanelChanged,
                this, &PaneLayoutWidget::syncActiveFrame);
        connect(m_workspace, &Workspace::panelRemoved,
                this, &PaneLayoutWidget::destroyFrame);
    }
}

PaneLayoutWidget::~PaneLayoutWidget()
{
    // Drop the splitter scaffolding first (detaches frames to nullptr), then
    // release each frame's hosted content (owned by its Panel) and delete the
    // frames we own. Never free a live panel widget here.
    clear();
    for (auto *frame : m_frames) {
        if (frame) {
            frame->takeContent();
            delete frame;
        }
    }
    m_frames.clear();
}

void PaneLayoutWidget::setLayout(const PaneLayout &layout)
{
    clear();
    m_rootWidget = buildWidget(layout);
    if (m_rootWidget) {
        static_cast<QVBoxLayout *>(this->layout())->addWidget(m_rootWidget);
    }
    if (m_workspace) {
        syncActiveFrame(m_workspace->focusedPanelId());
    }
}

void PaneLayoutWidget::clear()
{
    if (m_rootWidget) {
        // Detach all leaf widgets (PaneFrames) so they aren't deleted with the
        // splitter scaffolding. Frames are owned by m_frames and must survive a
        // layout rebuild (e.g. a split reuses the existing panes).
        auto detachAll = [](QWidget *w, auto &self) -> void {
            if (auto *splitter = qobject_cast<QSplitter *>(w)) {
                for (int i = splitter->count() - 1; i >= 0; --i) {
                    self(splitter->widget(i), self);
                }
            } else if (w) {
                w->setParent(nullptr);
            }
        };
        detachAll(m_rootWidget, detachAll);

        // Only delete the splitter tree. When the root is a single pane,
        // m_rootWidget IS a PaneFrame — deleting it here would destroy a live
        // pane. detachAll already reparented leaves out of the tree.
        if (qobject_cast<QSplitter *>(m_rootWidget)) {
            delete m_rootWidget;
        }
        m_rootWidget = nullptr;
    }
}

QWidget *PaneLayoutWidget::buildWidget(const PaneLayout &node)
{
    if (node.isLeaf()) {
        return frameFor(node.leaf().panelId); // may be nullptr if panel not found
    }

    const auto &s = node.split();
    auto *splitter = new QSplitter(
        s.direction == PaneLayout::Direction::Horizontal
            ? Qt::Horizontal : Qt::Vertical);
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(2);

    auto *first = buildWidget(*s.first);
    auto *second = buildWidget(*s.second);

    if (first) splitter->addWidget(first);
    if (second) splitter->addWidget(second);

    // Apply ratio
    if (first && second) {
        int total = (s.direction == PaneLayout::Direction::Horizontal)
                    ? width() : height();
        if (total <= 0) total = 1000; // default before first layout
        int firstSize = static_cast<int>(total * s.ratio);
        int secondSize = total - firstSize;
        splitter->setSizes({firstSize, secondSize});
    }

    return splitter;
}

PaneFrame *PaneLayoutWidget::frameFor(const QUuid &panelId)
{
    if (auto *existing = m_frames.value(panelId)) {
        return existing;
    }
    Panel *panel = m_resolver ? m_resolver(panelId) : nullptr;
    if (!panel) return nullptr;

    auto *frame = new PaneFrame(m_workspace, panel, this);
    m_frames.insert(panelId, frame);
    return frame;
}

void PaneLayoutWidget::destroyFrame(const QUuid &panelId)
{
    auto *frame = m_frames.take(panelId);
    if (!frame) return;
    // Release the hosted content (owned by the Panel, which is deleted by the
    // workspace right after panelRemoved) before deleting the frame.
    frame->takeContent();
    delete frame;
}

void PaneLayoutWidget::syncActiveFrame(const QUuid &focusedId)
{
    for (auto it = m_frames.constBegin(); it != m_frames.constEnd(); ++it) {
        if (it.value()) it.value()->setActive(it.key() == focusedId);
    }
}

} // namespace c11
