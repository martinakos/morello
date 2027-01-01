/*
 * ct_dialog_widgets.cc
 *
 * Copyright 2026 Martin Tosas <https://github.com/martinakos>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
 * MA 02110-1301, USA.
 */

#include "ct_dialog_widgets.h"
#include "ct_icons.h"
#include "ct_misc_utils.h"
#include "ct_style.h"
#include <QButtonGroup>
#include <QCompleter>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QScreen>
#include <algorithm>
#include <functional>

namespace {

constexpr int ICON_SIZE{16};
constexpr int ICON_GAP{6};
constexpr int BAR_MARGIN{3};

} // namespace

// ---- CtValuesMenu

CtValuesMenu::CtValuesMenu(QWidget* pButton, const bool isAbove)
 : QMenu{pButton}
 , _isAbove{isAbove}
{
}

void CtValuesMenu::showEvent(QShowEvent* pEvent)
{
    const QRect ofScreen = screen()->availableGeometry();
    const QPoint ofButton = parentWidget()->mapToGlobal(QPoint{0, 0});
    const int left = ofButton.x() + (parentWidget()->width() - width()) / 2;
    const int top = ofButton.y() - height();
    move(std::max(ofScreen.left(), std::min(left, ofScreen.right() + 1 - width())), _isAbove and top >= ofScreen.top() ? top : y());
    QMenu::showEvent(pEvent);
}

// ---- CtToggleButton

CtToggleButton::CtToggleButton(const CtString& name, const std::string& icon, const bool inChoiceBar/*= false*/)
 : _icon{icon}
 , _inChoiceBar{inChoiceBar}
{
    setText(name);
    setCheckable(true);
    setAutoRaise(true);
    setIconSize(QSize{ICON_SIZE, ICON_SIZE});
    setFocusPolicy(Qt::TabFocus);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    _make_icon();
}

void CtToggleButton::_make_icon()
{
    if (_icon.empty()) return;
    const CtStyleColours& colours = CtStyleColours::get(palette());
    setIcon(CtIcons::line_icon(_icon, "", colours.text, colours.accent, palette().color(QPalette::Disabled, QPalette::WindowText)));
}

void CtToggleButton::changeEvent(QEvent* pEvent)
{
    if (QEvent::PaletteChange == pEvent->type()) _make_icon();
    QToolButton::changeEvent(pEvent);
}

QSize CtToggleButton::sizeHint() const
{
    QFont bold = font();
    bold.setBold(true); // so that it does not grow when it is on
    const int icon = _icon.empty() ? 0 : ICON_SIZE + (text().isEmpty() ? 0 : ICON_GAP);
    const int margin = _inChoiceBar ? 13 : _icon.empty() ? 6 : text().isEmpty() ? 8 : 10;
    return QSize{QFontMetrics{bold}.horizontalAdvance(text()) + icon + 2 * margin, fontMetrics().height() + (_icon.empty() and not _inChoiceBar ? 6 : 10)};
}

void CtToggleButton::paintEvent(QPaintEvent*)
{
    const CtStyleColours& colours = CtStyleColours::get(palette());
    QPainter painter{this};
    painter.setRenderHint(QPainter::Antialiasing);
    const bool isOver = isEnabled() and underMouse();
    const QRectF box = QRectF{rect()}.adjusted(0.5, 0.5, -0.5, -0.5);
    if (isChecked() or isOver or isDown()) {
        painter.setPen(isChecked() and _inChoiceBar ? QPen{colours.fieldLine} : QPen{Qt::NoPen});
        painter.setBrush(isChecked() ? (_inChoiceBar ? colours.field : colours.selection) : _inChoiceBar ? colours.line : colours.hover);
        painter.drawRoundedRect(box, 6., 6.);
    }
    if (hasFocus() and window()->testAttribute(Qt::WA_KeyboardFocusChange)) {
        painter.setPen(colours.accent);
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(box, 6., 6.);
    }
    QFont textFont = font();
    textFont.setBold(isChecked());
    painter.setFont(textFont);
    painter.setPen(not isEnabled() ? palette().color(QPalette::Disabled, QPalette::WindowText) : isChecked() ? colours.accent : colours.text);
    const int textWidth = QFontMetrics{textFont}.horizontalAdvance(text());
    const int iconWidth = _icon.empty() ? 0 : ICON_SIZE + (text().isEmpty() ? 0 : ICON_GAP);
    const bool isRtl = Qt::RightToLeft == layoutDirection();
    const int left = (width() - textWidth - iconWidth) / 2;
    if (iconWidth > 0) {
        const QRect iconRect{isRtl ? width() - left - ICON_SIZE : left, (height() - ICON_SIZE) / 2, ICON_SIZE, ICON_SIZE};
        icon().paint(&painter, iconRect, Qt::AlignCenter, isEnabled() ? QIcon::Normal : QIcon::Disabled, isChecked() ? QIcon::On : QIcon::Off);
    }
    painter.drawText(QRect{isRtl ? left : left + iconWidth, 0, textWidth + 1, height()}, static_cast<int>(Qt::AlignCenter) | Qt::TextDontClip | Qt::TextSingleLine, text());
}

// ---- CtTagsField

namespace {

constexpr int TAG_HEIGHT{25};
constexpr int TAGS_MARGIN{5};
constexpr int TAG_GAP{6};
constexpr int TAG_CLOSE_WIDTH{22};
constexpr int TAG_ENTRY_WIDTH{110};
constexpr int TAG_LIST_WIDTH{24};

// Enter adds what is written, and Backspace takes the last tag away when nothing is written
class TagEntry : public QLineEdit
{
public:
    std::function<void()> fAdd, fRemoveLast;
protected:
    void keyPressEvent(QKeyEvent* pEvent) override {
        const bool isEnter = Qt::Key_Return == pEvent->key() or Qt::Key_Enter == pEvent->key();
        if (isEnter and not text().trimmed().isEmpty()) {
            pEvent->accept(); // the window stays open
            fAdd();
        }
        else if (Qt::Key_Backspace == pEvent->key() and text().isEmpty()) fRemoveLast();
        else QLineEdit::keyPressEvent(pEvent);
    }
};

class TagBox : public QWidget
{
public:
    TagBox(const QString& tag, QWidget* pParent) : QWidget{pParent}, _tag{tag} {
        pClose = new QToolButton{this};
        pClose->setAutoRaise(true);
        pClose->setFocusPolicy(Qt::NoFocus);
        pClose->setCursor(Qt::ArrowCursor);
        pClose->setIconSize(QSize{11, 11});
        pClose->setToolTip(_("Remove"));
        pClose->setAccessibleName(QString{_("Remove")} + " " + tag);
        const CtStyleColours& colours = CtStyleColours::get(palette());
        pClose->setIcon(CtIcons::line_icon("strip_close", "", colours.accent, colours.accent, colours.quiet));
        setToolTip(tag);
        setCursor(Qt::ArrowCursor);
    }
    int full_width() const { return fontMetrics().horizontalAdvance(_tag) + 10 + TAG_CLOSE_WIDTH; }
    QToolButton* pClose;
protected:
    void paintEvent(QPaintEvent*) override {
        const CtStyleColours& colours = CtStyleColours::get(palette());
        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(colours.selection);
        painter.drawRoundedRect(rect(), 6., 6.);
        painter.setPen(colours.accent);
        const QRect text = QStyle::visualRect(layoutDirection(), rect(), rect().adjusted(9, 0, -TAG_CLOSE_WIDTH, 0));
        painter.drawText(text, static_cast<int>(Qt::AlignVCenter) | Qt::TextSingleLine, fontMetrics().elidedText(_tag, Qt::ElideRight, text.width()));
    }
    void resizeEvent(QResizeEvent*) override {
        pClose->setGeometry(QStyle::visualRect(layoutDirection(), rect(), QRect{width() - TAG_CLOSE_WIDTH, 2, TAG_CLOSE_WIDTH - 2, height() - 4}));
    }
private:
    const QString _tag;
};

} // namespace

CtTagsField::CtTagsField(const CtString& tags, const std::set<CtString>& known)
 : _original{tags}
 , _known{known}
{
    auto pEntry = new TagEntry;
    _pEntry = pEntry;
    pEntry->setParent(this);
    pEntry->setFrame(false);
    pEntry->setPlaceholderText(_("Add a tag"));
    pEntry->setAccessibleName(_("Tags"));
    pEntry->installEventFilter(this);
    pEntry->fAdd = [this]() { add_tag(_pEntry->text()); };
    pEntry->fRemoveLast = [this]() { remove_tag(static_cast<int>(_tags.size()) - 1); };
    // a tag has no spaces, so that a space ends it. What is pasted may have more than one
    connect(pEntry, &QLineEdit::textEdited, this, [this](const QString& text) {
        const qsizetype space = text.lastIndexOf(' ');
        if (space < 0) return;
        add_tag(text.left(space));
        _pEntry->setText(text.mid(space + 1));
    });
    _pList = new QToolButton{this};
    _pList->setArrowType(Qt::DownArrow);
    _pList->setAutoRaise(true);
    _pList->setFocusPolicy(Qt::NoFocus);
    _pList->setCursor(Qt::ArrowCursor);
    _pList->setToolTip(_("Choose Existing Tag"));
    connect(_pList, &QToolButton::clicked, this, [this]() { _show_known(); });
    setCursor(Qt::IBeamCursor);
    QSizePolicy policy{QSizePolicy::Expanding, QSizePolicy::Fixed};
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    setFocusProxy(pEntry);
    for (const QString& tag : tags.split(' ', Qt::SkipEmptyParts)) _tags.push_back(tag);
    _tags_changed();
}

CtString CtTagsField::get_tags() const
{
    QStringList tags{_tags.begin(), _tags.end()};
    for (const QString& tag : _pEntry->text().split(' ', Qt::SkipEmptyParts)) if (not tags.contains(tag)) tags.push_back(tag);
    // The spaces between them do not change on their own
    return tags == _original.split(' ', Qt::SkipEmptyParts) ? _original : CtString{tags.join(' ')};
}

void CtTagsField::add_tag(const QString& text)
{
    for (const QString& tag : text.split(QRegularExpression{"\\s+"}, Qt::SkipEmptyParts)) {
        if (not vec::exists(_tags, tag)) _tags.push_back(tag);
    }
    _pEntry->clear();
    _tags_changed();
}

void CtTagsField::remove_tag(const int index)
{
    if (index < 0 or index >= static_cast<int>(_tags.size())) return;
    _tags.erase(_tags.begin() + index);
    _tags_changed();
}

void CtTagsField::_tags_changed()
{
    for (QWidget* pBox : _boxes) {
        pBox->hide();
        pBox->deleteLater(); // it may be the one that was clicked
    }
    _boxes.clear();
    for (const QString& tag : _tags) {
        auto pBox = new TagBox{tag, this};
        connect(pBox->pClose, &QToolButton::clicked, this, [this, index = static_cast<int>(_boxes.size())]() {
            remove_tag(index);
            _pEntry->setFocus();
        });
        pBox->show();
        _boxes.push_back(pBox);
    }
    QStringList others;
    for (const CtString& tag : _known) if (not vec::exists(_tags, QString{tag})) others.push_back(tag);
    auto pCompleter = new QCompleter{others, this};
    pCompleter->setCaseSensitivity(Qt::CaseInsensitive);
    pCompleter->setFilterMode(Qt::MatchContains);
    // after the field has got the text
    connect(pCompleter, qOverload<const QString&>(&QCompleter::activated), this, [this](const QString& tag) { add_tag(tag); }, Qt::QueuedConnection);
    if (QCompleter* const pOld = _pEntry->completer()) pOld->deleteLater();
    _pEntry->setCompleter(pCompleter);
    _pList->setEnabled(not others.isEmpty());
    (void)_place(width(), true/*move*/);
    updateGeometry();
}

void CtTagsField::_show_known()
{
    _pEntry->setFocus();
    _pEntry->clear();
    QCompleter* const pCompleter = _pEntry->completer();
    pCompleter->setCompletionPrefix("");
    pCompleter->complete();
}

int CtTagsField::_place(const int width, const bool move) const
{
    const int right = width - TAGS_MARGIN - TAG_LIST_WIDTH;
    int x{TAGS_MARGIN}, y{TAGS_MARGIN};
    const auto f_put = [&](QWidget* pWidget, const int wanted, const int least) {
        if (x > TAGS_MARGIN and x + least > right) {
            x = TAGS_MARGIN;
            y += TAG_HEIGHT + TAG_GAP;
        }
        const int used = std::max(1, std::min(wanted, right - x));
        if (move) pWidget->setGeometry(QStyle::visualRect(layoutDirection(), rect(), QRect{x, y, used, TAG_HEIGHT}));
        x += used + TAG_GAP;
    };
    for (QWidget* pBox : _boxes) {
        const int wanted = static_cast<TagBox*>(pBox)->full_width();
        f_put(pBox, wanted, wanted);
    }
    f_put(_pEntry, right, TAG_ENTRY_WIDTH);
    if (move) _pList->setGeometry(QStyle::visualRect(layoutDirection(), rect(), QRect{width - TAG_LIST_WIDTH - 3, TAGS_MARGIN, TAG_LIST_WIDTH, TAG_HEIGHT}));
    return y + TAG_HEIGHT + TAGS_MARGIN;
}

void CtTagsField::resizeEvent(QResizeEvent*)
{
    (void)_place(width(), true/*move*/);
}

void CtTagsField::mousePressEvent(QMouseEvent*)
{
    _pEntry->setFocus();
}

bool CtTagsField::eventFilter(QObject* pObject, QEvent* pEvent)
{
    if (QEvent::FocusIn == pEvent->type() or QEvent::FocusOut == pEvent->type()) update();
    return QWidget::eventFilter(pObject, pEvent);
}

void CtTagsField::paintEvent(QPaintEvent*)
{
    const CtStyleColours& colours = CtStyleColours::get(palette());
    QPainter painter{this};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(_pEntry->hasFocus() ? colours.accent : colours.fieldLine);
    painter.setBrush(colours.field);
    painter.drawRoundedRect(QRectF{rect()}.adjusted(0.5, 0.5, -0.5, -0.5), 5.5, 5.5);
}

// ---- CtChoiceBar

CtChoiceBar::CtChoiceBar(const std::vector<CtString>& names, const int chosen, const Qt::Orientation orientation/*= Qt::Horizontal*/)
 : _pGroup{new QButtonGroup{this}}
{
    const bool isVertical = Qt::Vertical == orientation;
    const int margin = isVertical ? 2 : BAR_MARGIN;
    auto pLayout = new QBoxLayout{isVertical ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight, this};
    pLayout->setContentsMargins(margin, margin, margin, margin);
    pLayout->setSpacing(isVertical ? 0 : 2);
    for (size_t i = 0u; i < names.size(); ++i) {
        auto pButton = new CtToggleButton{names[i], "", true/*inChoiceBar*/};
        if (isVertical) {
            pButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Ignored);
            pButton->setFixedWidth(pButton->sizeHint().width() - 14);
        }
        else pButton->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Fixed);
        _pGroup->addButton(pButton, static_cast<int>(i));
        pLayout->addWidget(pButton);
    }
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    set_chosen(chosen);
    // also with the arrow keys, that do not click
    connect(_pGroup, &QButtonGroup::idToggled, this, [this](const int id, const bool on) { if (on) _signalChosen.emit(id); });
}

int CtChoiceBar::get_chosen() const { return _pGroup->checkedId(); }

void CtChoiceBar::set_chosen(const int chosen)
{
    const QSignalBlocker blocker{_pGroup};
    if (QAbstractButton* const pButton = _pGroup->button(chosen)) pButton->setChecked(true);
}

CtToggleButton* CtChoiceBar::get_button(const int index) const { return static_cast<CtToggleButton*>(_pGroup->button(index)); }

void CtChoiceBar::paintEvent(QPaintEvent*)
{
    QPainter painter{this};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(CtStyleColours::get(palette()).hover);
    painter.drawRoundedRect(rect(), 8., 8.);
}
