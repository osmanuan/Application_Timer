// Implements a virtualized card list with one reusable timer editor entry point.
#include "MainWindow.h"
#include "Icons.h"
#include <QListView>
#include <QLineEdit>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QButtonGroup>
#include <QBoxLayout>
#include <QCloseEvent>
#include <QKeyEvent>
#include <QToolButton>
#include <QShortcut>
#include <QScreen>

// Keep the blank strip below each card outside its interactive area.
class AppListView final : public QListView {
public:
    // Use the event position even when keyboard or touch input hides the cursor.
    QModelIndex indexAt(const QPoint &position) const override {
        const auto index = QListView::indexAt(position);
        if (index.isValid() && !visualRect(index).adjusted(0,0,0,-20).contains(position)) return {};
        return index;
    }
};

// Supply the number of visible rows without creating child widgets per app.
int AppListModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : visible.size();
}

// Expose names to keyboard navigation and descriptive text to screen readers.
QVariant AppListModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= visible.size()) return {};
    const auto &app = item(index.row());
    if (role == Qt::DisplayRole || role == Qt::AccessibleTextRole) return app.name;
    if (role == Qt::ToolTipRole || role == Qt::AccessibleDescriptionRole) {
        if (auto *r = rule(app.id)) return tr("Limit %1 · Click to edit, right-click to remove").arg(durationText(r->seconds));
        return tr("Set a timer for %1").arg(app.name);
    }
    return {};
}

// Store the sorted catalog before applying the active tab.
void AppListModel::setApps(QList<AppInfo> items) {
    all = std::move(items);
}

// Search available apps by display name, keeping saved timers intact.
void AppListModel::filter(bool adjusted, const QString &query) {
    beginResetModel();
    visible.clear();
    for (const auto &app : all) {
        if (app.id.isEmpty() || (adjusted && !rule(app.id))) continue;
        if (app.name.contains(query, Qt::CaseInsensitive)) visible.append(app);
    }
    endResetModel();
}

// Return a pointer to the rule until the next controller update.
const TimerRule *AppListModel::rule(const QString &id) const {
    const auto &rules = source->state().rules;
    auto it = rules.constFind(id);
    return it == rules.cend() ? nullptr : &it.value();
}

// Format the active schedule without extra controls on the card.
static QString scheduleLabel(const Schedule &s) {
    if (s.mode == Mode::Daily) return "mỗi ngày";
    if (s.mode == Mode::Custom) return QString("tùy chọn  ·  %1 ngày").arg(s.dates.size());
    QStringList names;
    for (int i=1; i<=7; ++i)
        if (s.weekdays.contains(i)) names << (i == 7 ? QString("CN") : "T" + QString::number(i+1));
    return names.join(", ");
}

// Render the pink-accented active card and keep the timer right aligned.
void AppCardDelegate::paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const {
    auto *model = static_cast<const AppListModel *>(index.model());
    const auto &app = model->item(index.row());
    const auto *rule = model->rule(app.id);
    const QRect box = option.rect.adjusted(1,1,-2,-20);
    const bool selected = option.state & QStyle::State_Selected;
    const bool hover = option.state & QStyle::State_MouseOver;
    const QColor pink("#ff969f");
    const QColor dim("#bababa");
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setRenderHint(QPainter::SmoothPixmapTransform);
    p->setBrush(selected ? QColor("#32292b") : hover ? QColor("#303030") : QColor("#262626"));
    p->setPen(selected ? QColor("#725055") : QColor("#393939"));
    p->drawRoundedRect(box, 8, 8);
    if (selected) {
        p->setPen(QPen(pink, 3, Qt::SolidLine, Qt::RoundCap));
        p->drawLine(box.left()+1, box.top()+10, box.left()+1, box.bottom()-10);
    }
    const int y = box.center().y();
    const QRect icon(box.left()+18, y-20, 40,40);
    if (!app.icon.isNull()) p->drawImage(icon, app.icon);
    else glyph(Glyph::Clock,dim).paint(p, icon.adjusted(5,5,-5,-5));
    const int left = icon.right()+15;
    const int right = box.right()-53;
    const int width = right-left-142;
    QFont font("Segoe UI");
    font.setPixelSize(16);
    font.setWeight(QFont::DemiBold);
    p->setFont(font);
    p->setPen(Qt::white);
    const QString label = p->fontMetrics().elidedText(app.name,Qt::ElideRight,width);
    p->drawText(QRect(left, rule ? y-26 : y-14, width,28),Qt::AlignVCenter,label);
    font.setPixelSize(13);
    font.setWeight(QFont::Normal);
    p->setFont(font);
    const auto today = QDate::currentDate();
    if (rule) {
        p->setPen(dim);
        p->drawText(QRect(left,y+3,width,22),Qt::AlignVCenter,
                    p->fontMetrics().elidedText(scheduleLabel(rule->schedule),Qt::ElideRight,width));
        const bool active = rule->schedule.applies(today);
        const int leftSeconds = rule->remaining(today);
        p->drawText(QRect(right-135,y+3,135,22),Qt::AlignRight|Qt::AlignVCenter,
                    active ? "of " + durationText(rule->seconds) : "Off today");
        font.setPixelSize(20);
        font.setWeight(QFont::DemiBold);
        p->setFont(font);
        p->setPen(!active ? dim : leftSeconds == 0 ? pink : QColor(Qt::white));
        p->drawText(QRect(right-135,y-26,135,29),Qt::AlignRight|Qt::AlignVCenter,
                    durationText(active ? leftSeconds : rule->seconds));
        glyph(Glyph::Pencil,selected||hover ? pink : dim).paint(p,QRect(box.right()-35,y-10,20,20));
    } else {
        const QRect button(box.right()-140,y-18,122,37);
        p->setPen(hover ? pink : QColor("#505050"));
        p->setBrush(QColor("#313131"));
        p->drawRoundedRect(button,5,5);
        glyph(Glyph::Clock,pink).paint(p,button.left()+12,y-9,18,18);
        p->setPen(Qt::white);
        font.setPixelSize(14);
        p->setFont(font);
        p->drawText(button.adjusted(38,0,0,0),Qt::AlignVCenter,"Set timer");
    }
    p->restore();
}

// Assemble the main window and connect mouse and keyboard navigation.
MainWindow::MainWindow(const UsageTracker *tracker) {
    setWindowTitle("Limit Timer");
    setMinimumSize(490, 360);
    auto space = screen()->availableGeometry().size();
    resize(qMin(660,space.width()-30), qMin(700,space.height()-70));
    auto *base = new QWidget;
    base->setObjectName("base");
    setCentralWidget(base);
    auto *layout = new QVBoxLayout(base);
    layout->setContentsMargins(26,22,22,0);
    layout->setSpacing(0);
    auto *top = new QHBoxLayout;
    auto *heading = new QLabel("Limit Timer");
    heading->setObjectName("title");
    top->addWidget(heading);
    top->addStretch();
    auto *picture = new QToolButton;
    picture->setObjectName("picture");
    picture->setToolTip("Choose the reminder picture");
    picture->setAccessibleName(picture->toolTip());
    picture->setIcon(glyph(Glyph::Photo));
    picture->setIconSize({21,21});
    picture->setFixedSize(39,39);
    picture->setCursor(Qt::PointingHandCursor);
    top->addWidget(picture);
    top->addSpacing(5);
    connect(picture, &QToolButton::clicked, this, &MainWindow::imageRequested);
    layout->addLayout(top);
    layout->addSpacing(14);
    auto *tabs = new QHBoxLayout;
    auto *group = new QButtonGroup(this);
    for (int i = 0; i < 2; ++i) {
        auto *b = new QPushButton(i ? "Điều chỉnh" : "All");
        b->setObjectName("tab");
        b->setCursor(Qt::PointingHandCursor);
        b->setCheckable(true);
        group->addButton(b,i);
        b->setChecked(i == 0);
        tabs->addWidget(b);
        tabs->addSpacing(16);
    }
    tabs->addStretch();
    layout->addLayout(tabs);
    auto *line = new QFrame;
    line->setObjectName("line");
    layout->addWidget(line);
    layout->addSpacing(14);
    search = new QLineEdit;
    search->setObjectName("appSearch");
    search->setPlaceholderText("Search apps by name");
    search->setAccessibleName(search->placeholderText());
    search->setFixedHeight(40);
    auto *find = search->addAction(glyph(Glyph::Search, QColor("#bdbdbd")), QLineEdit::LeadingPosition);
    connect(find, &QAction::triggered, search, [this] { search->setFocus(); });
    auto *clear = search->addAction(glyph(Glyph::Cancel), QLineEdit::TrailingPosition);
    clear->setText("Clear search");
    clear->setVisible(false);
    connect(clear, &QAction::triggered, search, &QLineEdit::clear);
    layout->addWidget(search);
    layout->addSpacing(14);
    notice = new QLabel;
    notice->setWordWrap(true);
    notice->setObjectName("notice");
    notice->hide();
    layout->addWidget(notice);
    empty = new QLabel("Finding installed apps…");
    empty->setObjectName("subtitle");
    empty->setAlignment(Qt::AlignCenter);
    layout->addWidget(empty,1);
    model = new AppListModel(this);
    model->setTracker(tracker);
    list = new AppListView;
    list->setObjectName("apps");
    list->setModel(model);
    list->setItemDelegate(new AppCardDelegate(list));
    list->setMouseTracking(true);
    list->setUniformItemSizes(true);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    list->hide();
    layout->addWidget(list,1);
    connect(search, &QLineEdit::textChanged, this, [this,clear](const QString &text) {
        clear->setVisible(!text.isEmpty());
        updateTimers(true);
    });
    auto *focusSearch = new QShortcut(QKeySequence::Find, this);
    connect(focusSearch, &QShortcut::activated, this, [this] {
        search->setFocus();
        search->selectAll();
    });
    auto *clearSearch = new QShortcut(QKeySequence(Qt::Key_Escape), search);
    clearSearch->setContext(Qt::WidgetShortcut);
    connect(clearSearch, &QShortcut::activated, search, &QLineEdit::clear);
    connect(group,&QButtonGroup::idClicked,this,[this](int index) {
        adjusted = index == 1;
        updateTimers(true);
    });
    connect(list,&QListView::clicked,this,&MainWindow::edit);
    connect(list,&QListView::customContextMenuRequested,this,&MainWindow::contextMenu);
    auto *enter = new QShortcut(QKeySequence(Qt::Key_Return),list);
    enter->setContext(Qt::WidgetShortcut);
    connect(enter,&QShortcut::activated,this,[this] { edit(list->currentIndex()); });
}

// Send the selected app to the timer editor.
void MainWindow::edit(const QModelIndex &index) {
    if (!index.isValid()) return;
    auto app = model->item(index.row());
    emit editRequested(app.id,app.name);
}

// Confirm deletion of a configured rule and its usage.
void MainWindow::contextMenu(const QPoint &position) {
    auto index = list->indexAt(position);
    if (!index.isValid()) return;
    const auto app = model->item(index.row());
    if (!model->rule(app.id)) return;
    QMenu menu(this);
    auto *remove = menu.addAction("Remove limit");
    if (menu.exec(list->viewport()->mapToGlobal(position)) == remove &&
        QMessageBox::question(this,"Remove limit","Remove the timer for " + app.name + "?") == QMessageBox::Yes)
        emit removeRequested(app.id);
}

// Refresh the current filter after catalog discovery.
void MainWindow::setApps(QList<AppInfo> apps) {
    loaded = true;
    model->setApps(std::move(apps));
    updateTimers(true);
}

// Refresh visible values once per second without recreating the model.
void MainWindow::updateTimers(bool refilter) {
    if (refilter) {
        const QString query = search->text().trimmed();
        model->filter(adjusted, query);
        bool none = model->rowCount() == 0;
        empty->setVisible(none);
        list->setVisible(!none);
        empty->setText(!loaded ? "Finding installed apps…"
                       : !query.isEmpty() ? "No matching apps in this tab."
                       : adjusted ? "No available apps with limits. Choose an app in All to set a timer."
                                  : "No apps found. Reopen the window to retry.");
    }
    list->viewport()->update();
}

// Show actionable diagnostics while retaining access to the list.
void MainWindow::showNotice(const QString &message) {
    notice->setText(message);
    notice->setVisible(!message.isEmpty());
}

// Keep the background monitor running on normal close.
void MainWindow::closeEvent(QCloseEvent *event) {
    hide();
    event->ignore();
}

// Request a fresh catalog each time the user restores the window.
void MainWindow::showEvent(QShowEvent *event) {
    QMainWindow::showEvent(event);
    emit opened();
}
