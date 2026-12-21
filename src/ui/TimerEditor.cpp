// Implements the reference-style timer editor, weekly row and multi-date picker.
#include "TimerEditor.h"
#include "Icons.h"
#include <QButtonGroup>
#include <QPushButton>
#include <QLineEdit>
#include <QLabel>
#include <QBoxLayout>
#include <QIntValidator>
#include <QKeyEvent>
#include <QTimer>
#include <QScreen>
#include <QTextCharFormat>
#include <QToolButton>
#include <algorithm>

// Track dates independently from the calendar's single keyboard focus.
DatePicker::DatePicker(const QSet<QDate> &dates, QWidget *parent)
    : QCalendarWidget(parent), chosen(dates) {
    setObjectName("customCalendar");
    setLocale(QLocale(QLocale::Vietnamese, QLocale::Vietnam));
    setFirstDayOfWeek(Qt::Monday);
    setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    setHorizontalHeaderFormat(QCalendarWidget::ShortDayNames);
    QTextCharFormat header;
    header.setBackground(QColor("#323232"));
    header.setForeground(QColor("#eaeaea"));
    setHeaderTextFormat(header);
    for (auto day : {Qt::Saturday, Qt::Sunday}) {
        auto format = weekdayTextFormat(day);
        format.setForeground(QColor("#ffacb3"));
        setWeekdayTextFormat(day, format);
    }
    if (auto *prev = findChild<QToolButton *>("qt_calendar_prevmonth"))
        prev->setIcon(glyph(Glyph::Previous));
    if (auto *next = findChild<QToolButton *>("qt_calendar_nextmonth"))
        next->setIcon(glyph(Glyph::Next));
    setMinimumDate(QDate(1900, 1, 1));
    setFixedHeight(236);
    if (!chosen.isEmpty()) setSelectedDate(*std::min_element(chosen.cbegin(), chosen.cend()));
    connect(this, &QCalendarWidget::clicked, this, [this](QDate d) {
        if (!chosen.remove(d)) chosen.insert(d);
        updateCells();
        emit changed();
    });
}

// Show selected dates with a solid accent and today's date with an outline.
void DatePicker::paintCell(QPainter *p, const QRect &rect, QDate date) const {
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const bool on = chosen.contains(date);
    const bool today = date == QDate::currentDate();
    const auto box = rect.adjusted(2, 2, -2, -2);
    if (on || today || (hasFocus() && date == selectedDate())) {
        p->setPen(QPen(on || today ? QColor("#ff969f") : QColor("#727272"), 1));
        if (on) p->setBrush(QColor("#ff969f"));
        p->drawRoundedRect(box, 5, 5);
    }
    p->setPen(on ? QColor("#1d1517") : date.month() == monthShown() ? QColor("#fff") : QColor("#929292"));
    p->drawText(rect, Qt::AlignCenter, QString::number(date.day()));
    p->restore();
}

// Construct the three aligned duration columns and the selected schedule.
TimerEditor::TimerEditor(const TimerRule &initial, QWidget *parent)
    : QDialog(parent), original(initial) {
    setObjectName("editor");
    setWindowTitle(initial.name);
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setFixedWidth(416);
    const bool compact = (parent ? parent->screen() : screen())->availableGeometry().height() < 756;
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(28, compact ? 10 : 29, 28, compact ? 10 : 24);
    layout->setSpacing(0);
    auto *heading = new QLabel("Edit timer");
    heading->setObjectName("title");
    layout->addWidget(heading);
    layout->addSpacing(compact ? 2 : 23);

    auto *up = new QHBoxLayout;
    auto *down = new QHBoxLayout;
    auto *frame = new QFrame;
    frame->setObjectName("time");
    auto *fields = new QHBoxLayout(frame);
    fields->setContentsMargins(5,5,5,6);
    fields->setSpacing(0);
    const QStringList labels{"Hours", "Minutes", "Seconds"};
    for (auto *line : {up,down}) {
        line->setContentsMargins(5,0,5,0);
        line->setSpacing(0);
    }
    for (int i = 0; i < 3; ++i) {
        if (i) {
            auto *colon = new QLabel(":");
            colon->setObjectName("colon");
            colon->setAlignment(Qt::AlignCenter);
            colon->setFixedWidth(39);
            fields->addWidget(colon);
            up->addSpacing(39);
            down->addSpacing(39);
        }
        for (int direction : {1,-1}) {
            auto *button = new QPushButton;
            button->setObjectName("arrow");
            button->setAutoDefault(false);
            button->setAutoRepeat(true);
            button->setAccessibleName((direction > 0 ? "Increase " : "Decrease ") + labels[i]);
            button->setIcon(glyph(direction > 0 ? Glyph::Up : Glyph::Down, QColor("#adadad")));
            button->setIconSize({24,24});
            button->setFixedHeight(compact ? 30 : 46);
            button->setFocusPolicy(Qt::NoFocus);
            button->setCursor(Qt::PointingHandCursor);
            connect(button, &QPushButton::clicked, this, [this,i,direction] { step(i, direction); });
            (direction > 0 ? up : down)->addWidget(button, 1);
        }
        auto *digit = new QLineEdit;
        digits[i] = digit;
        digit->setObjectName("digit");
        digit->setAccessibleName(labels[i]);
        digit->setFixedHeight(compact ? 61 : 88);
        digit->setMinimumWidth(0);
        digit->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        digit->setMaxLength(2);
        digit->setAlignment(Qt::AlignCenter);
        digit->setValidator(new QIntValidator(0, i ? 59 : 23, digit));
        setDigit(i, i == 0 ? initial.seconds / 3600 : i == 1 ? initial.seconds / 60 % 60 : initial.seconds % 60);
        digit->installEventFilter(this);
        fields->addWidget(digit, 1);
        connect(digit, &QLineEdit::textEdited, this, [this,i](const QString &value) {
            refresh();
            if (value.size() == 2 && i < 2 && digits[i]->hasAcceptableInput()) {
                digits[i+1]->setFocus();
                digits[i+1]->selectAll();
            }
        });
    }
    layout->addLayout(up);
    layout->addWidget(frame);
    layout->addLayout(down);
    layout->addSpacing(compact ? 4 : 23);

    modes = new QButtonGroup(this);
    auto *schedule = new QHBoxLayout;
    schedule->setSpacing(7);
    const QStringList choices{"mỗi ngày","mỗi tuần","tùy chọn"};
    for (int i = 0; i < 3; ++i) {
        auto *button = new QPushButton(choices[i]);
        button->setCheckable(true);
        button->setAutoDefault(false);
        button->setMinimumHeight(39);
        button->setCursor(Qt::PointingHandCursor);
        modes->addButton(button, i);
        button->setChecked(int(initial.schedule.mode) == i);
        schedule->addWidget(button, 1);
    }
    layout->addLayout(schedule);
    layout->addSpacing(compact ? 6 : 13);
    week = new QWidget;
    auto *row = new QHBoxLayout(week);
    row->setContentsMargins(0,0,0,compact ? 5 : 16);
    row->setSpacing(6);
    for (int i = 0; i < 7; ++i) {
        auto *day = new QPushButton(i == 6 ? "CN" : "T" + QString::number(i+2));
        days[i] = day;
        day->setObjectName("day");
        day->setToolTip(QLocale(QLocale::Vietnamese).dayName(i+1));
        day->setAutoDefault(false);
        day->setCheckable(true);
        day->setCursor(Qt::PointingHandCursor);
        day->setChecked(initial.schedule.weekdays.contains(i+1));
        day->setFixedHeight(36);
        row->addWidget(day, 1);
        connect(day, &QPushButton::toggled, this, &TimerEditor::refresh);
    }
    layout->addWidget(week);
    calendar = new DatePicker(initial.schedule.dates, this);
    if (compact) calendar->setFixedHeight(198);
    layout->addWidget(calendar);
    notice = new QLabel;
    notice->setObjectName("notice");
    notice->setFixedHeight(30);
    layout->addWidget(notice);
    auto *line = new QFrame;
    line->setObjectName("line");
    layout->addWidget(line);
    layout->addSpacing(compact ? 9 : 21);
    auto *actions = new QHBoxLayout;
    actions->setSpacing(10);
    save = new QPushButton(glyph(Glyph::Save, QColor("#171313")), " Save");
    save->setObjectName("primary");
    save->setDefault(true);
    auto *cancel = new QPushButton(glyph(Glyph::Cancel), " Cancel");
    cancel->setObjectName("cancel");
    cancel->setAutoDefault(false);
    for (auto *b : {save,cancel}) {
        b->setIconSize({20,20});
        b->setCursor(Qt::PointingHandCursor);
        b->setFixedHeight(42);
        actions->addWidget(b,1);
    }
    layout->addLayout(actions);
    connect(save, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(calendar, &DatePicker::changed, this, &TimerEditor::refresh);
    connect(modes, &QButtonGroup::idClicked, this, &TimerEditor::refresh);
    digits[0]->setFocus();
    layout->setSizeConstraint(QLayout::SetNoConstraint);
    refresh();
}

// Normalize numeric input when leaving a field and allow keyboard stepping.
bool TimerEditor::eventFilter(QObject *watched, QEvent *e) {
    for (int i = 0; i < 3; ++i) {
        if (digits[i] != watched) continue;
        if (e->type() == QEvent::FocusOut) {
            setDigit(i, qBound(0, digits[i]->text().toInt(), i ? 59 : 23));
            if (save) refresh();
        } else if (e->type() == QEvent::FocusIn || e->type() == QEvent::MouseButtonRelease) {
            QTimer::singleShot(0, digits[i], &QLineEdit::selectAll);
        } else if (e->type() == QEvent::KeyPress) {
            int key = static_cast<QKeyEvent *>(e)->key();
            if (key == Qt::Key_Up || key == Qt::Key_Down) {
                step(i, key == Qt::Key_Up ? 1 : -1);
                return true;
            }
        } else if (e->type() == QEvent::Wheel) {
            step(i, static_cast<QWheelEvent *>(e)->angleDelta().y() > 0 ? 1 : -1);
            return true;
        }
    }
    return QDialog::eventFilter(watched, e);
}

// Change a field without modifying its neighbors.
void TimerEditor::step(int i, int amount) {
    const int count = i ? 60 : 24;
    setDigit(i, (digits[i]->text().toInt() + amount + count) % count);
    digits[i]->setFocus();
    digits[i]->selectAll();
    refresh();
}

// Maintain the zero-padded HH:MM:SS appearance.
void TimerEditor::setDigit(int i, int value) {
    digits[i]->setText(QString("%1").arg(value, 2, 10, QChar('0')));
}

// Read a complete draft for validation or the Save action.
TimerRule TimerEditor::resultRule() const {
    auto rule = original;
    rule.seconds = digits[0]->text().toInt()*3600 + digits[1]->text().toInt()*60 + digits[2]->text().toInt();
    rule.schedule = {Mode(modes->checkedId()), {}, {}};
    if (rule.schedule.mode == Mode::Weekly)
        for (int i=0; i<7; ++i) { if (days[i]->isChecked()) rule.schedule.weekdays.insert(i+1); }
    if (rule.schedule.mode == Mode::Custom) rule.schedule.dates = calendar->dates();
    return rule;
}

// Validate each schedule and keep an expanded calendar within the desktop.
void TimerEditor::refresh() {
    const auto rule = resultRule();
    week->setVisible(rule.schedule.mode == Mode::Weekly);
    calendar->setVisible(rule.schedule.mode == Mode::Custom);
    QString message;
    if (rule.seconds <= 0) message = "Choose a duration greater than zero.";
    else if (!rule.schedule.valid())
        message = rule.schedule.mode == Mode::Weekly ? "Choose at least one weekday." : "Choose at least one date.";
    for (auto *digit : digits)
        if (!digit->hasAcceptableInput()) message = "Enter a valid time (00–23, 00–59, 00–59).";
    save->setEnabled(message.isEmpty());
    notice->setText(message);
    notice->setVisible(!message.isEmpty() || rule.schedule.mode == Mode::Custom);
    if (message.isEmpty() && rule.schedule.mode == Mode::Custom)
        notice->setText(QString("Selected dates: %1").arg(rule.schedule.dates.size()));
    layout()->invalidate();
    setFixedHeight(layout()->sizeHint().height());
    layout()->activate();
    if (isVisible() && screen()) {
        auto area = screen()->availableGeometry();
        if (frameGeometry().bottom() > area.bottom())
            move(x(), qMax(area.top(), area.bottom() - frameGeometry().height()));
    }
}
