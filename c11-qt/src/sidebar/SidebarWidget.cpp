#include "SidebarWidget.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QToolButton>
#include <QLabel>
#include <QFrame>

namespace c11 {

SidebarWidget::SidebarWidget(WorkspaceManager &manager, QWidget *parent)
    : QWidget(parent)
    , m_manager(manager)
{
    setFixedWidth(170);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_list = new QListWidget(this);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(m_list, 1);

    auto *addButton = new QPushButton("+", this);
    addButton->setToolTip(tr("New Workspace"));
    addButton->setFixedHeight(28);
    layout->addWidget(addButton);

    // Bottom status area: notifications, workspace nav, update, dev-build label.
    layout->addWidget(buildBottomArea());

    connect(addButton, &QPushButton::clicked, this, [this]() {
        m_manager.addWorkspace();
    });

    connect(m_list, &QListWidget::itemClicked, this, &SidebarWidget::onItemClicked);

    connect(&m_manager, &WorkspaceManager::workspaceAdded,
            this, &SidebarWidget::onWorkspaceAdded);
    connect(&m_manager, &WorkspaceManager::workspaceRemoved,
            this, &SidebarWidget::onWorkspaceRemoved);
    connect(&m_manager, &WorkspaceManager::selectedWorkspaceChanged,
            this, &SidebarWidget::onSelectionChanged);

    // Populate existing workspaces
    for (int i = 0; i < m_manager.count(); ++i) {
        onWorkspaceAdded(m_manager.workspace(i), i);
    }
    onSelectionChanged(m_manager.selectedWorkspaceId());
}

void SidebarWidget::setVisible(bool visible)
{
    m_visible = visible;
    QWidget::setVisible(visible);
}

void SidebarWidget::toggleVisibility()
{
    setVisible(!m_visible);
}

void SidebarWidget::onWorkspaceAdded(Workspace *workspace, int index)
{
    auto *item = new QListWidgetItem();
    item->setData(Qt::UserRole, workspace->id().toString());
    m_list->insertItem(index, item);
    updateItem(index, workspace);

    connect(workspace, &Workspace::titleChanged, this, [this, workspace]() {
        int idx = m_manager.indexOf(workspace->id());
        if (idx >= 0) updateItem(idx, workspace);
    });
}

void SidebarWidget::onWorkspaceRemoved(const QUuid &id, int index)
{
    Q_UNUSED(id);
    delete m_list->takeItem(index);
}

void SidebarWidget::onSelectionChanged(const QUuid &id)
{
    m_updatingSelection = true;
    for (int i = 0; i < m_list->count(); ++i) {
        auto *item = m_list->item(i);
        bool selected = QUuid::fromString(item->data(Qt::UserRole).toString()) == id;
        item->setSelected(selected);
        if (selected) m_list->setCurrentRow(i);
    }
    m_updatingSelection = false;
}

void SidebarWidget::onItemClicked(QListWidgetItem *item)
{
    if (m_updatingSelection) return;
    auto id = QUuid::fromString(item->data(Qt::UserRole).toString());
    m_manager.selectWorkspace(id);
}

void SidebarWidget::updateItem(int index, Workspace *workspace)
{
    auto *item = m_list->item(index);
    if (item) {
        item->setText(workspace->effectiveTitle());
    }
}

QWidget *SidebarWidget::buildBottomArea()
{
    auto *area = new QWidget(this);
    area->setObjectName("sidebarBottom");
    auto *col = new QVBoxLayout(area);
    col->setContentsMargins(8, 6, 8, 8);
    col->setSpacing(6);

    // Divider above the bottom area.
    auto *divider = new QFrame(area);
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Plain);
    col->addWidget(divider);

    // Notifications list (self-hides until a notification arrives).
    m_notifications = new NotificationsWidget(area);
    col->addWidget(m_notifications);

    // "Next Notification" affordance + cycle button.
    auto *notifRow = new QHBoxLayout();
    notifRow->setContentsMargins(0, 0, 0, 0);
    notifRow->setSpacing(4);
    auto *notifLabel = new QLabel(tr("Next Notification"), area);
    notifRow->addWidget(notifLabel);
    notifRow->addStretch(1);
    auto *notifNext = new QToolButton(area);
    notifNext->setText(QString::fromUtf8("›")); // ›
    notifNext->setToolTip(tr("Next notification"));
    notifNext->setAutoRaise(true);
    notifNext->setFocusPolicy(Qt::NoFocus);
    notifRow->addWidget(notifNext);
    col->addLayout(notifRow);

    // Workspace navigation arrows (previous / next).
    auto *navRow = new QHBoxLayout();
    navRow->setContentsMargins(0, 0, 0, 0);
    navRow->setSpacing(4);
    auto *up = new QToolButton(area);
    up->setText(QString::fromUtf8("▲")); // ▲
    up->setToolTip(tr("Previous workspace"));
    up->setAutoRaise(true);
    up->setFocusPolicy(Qt::NoFocus);
    auto *down = new QToolButton(area);
    down->setText(QString::fromUtf8("▼")); // ▼
    down->setToolTip(tr("Next workspace"));
    down->setAutoRaise(true);
    down->setFocusPolicy(Qt::NoFocus);
    navRow->addWidget(up);
    navRow->addWidget(down);
    navRow->addStretch(1);
    col->addLayout(navRow);

    connect(up, &QToolButton::clicked, this, [this]() {
        m_manager.selectPreviousWorkspace();
    });
    connect(down, &QToolButton::clicked, this, [this]() {
        m_manager.selectNextWorkspace();
    });

    // Update indicator (placeholder — auto-update isn't wired on Windows yet).
    auto *updateLabel = new QLabel(tr("Update Available: 0"), area);
    updateLabel->setObjectName("sidebarUpdate");
    col->addWidget(updateLabel);

    // Dev-build banner.
    auto *devLabel = new QLabel(tr("THIS IS A DEV BUILD"), area);
    devLabel->setObjectName("sidebarDevBuild");
    devLabel->setStyleSheet("color: #e05555; font-weight: 600;");
    devLabel->setAlignment(Qt::AlignHCenter);
    col->addWidget(devLabel);

    return area;
}

} // namespace c11
