/*
 * ct_dialogs_anch_widg.cc
 *
 * Copyright 2026
 * martinakos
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


#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_icons.h"
#include "ct_image.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_ocr.h"
#include "ct_open.h"
#include "ct_table_ops.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFontDatabase>
#include <QFontComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>
#include <QPainterPath>

namespace {

// Shows a colour, and lets the user choose another one
class ColorButton : public QToolButton
{
public:
    ColorButton(CtMainWin& ctMainWin, const std::string& color) : _ctMainWin{ctMainWin}
    {
        setIconSize(QSize{30, 18});
        set_color(color);
        connect(this, &QToolButton::clicked, this, [this]() {
            CtString color{_color.empty() ? "#ffffff" : _color};
            if (CtDialogs::CtPickDlgState::SELECTED == CtDialogs::colour_pick_dialog(&_ctMainWin, _("Pick a Color"), color, false/*allow_remove_colour*/)) {
                set_color(color);
            }
        });
    }
    // Empty is no colour
    void set_color(const std::string& color)
    {
        _color = color;
        QPixmap pixmap{iconSize()};
        pixmap.fill(color.empty() ? palette().color(QPalette::Base) : to_qcolor(color));
        QPainter painter{&pixmap};
        painter.setPen(Qt::gray);
        painter.drawRect(pixmap.rect().adjusted(0, 0, -1, -1));
        if (color.empty()) painter.drawLine(pixmap.rect().bottomLeft(), pixmap.rect().topRight());
        painter.end();
        setIcon(pixmap);
    }
    const std::string& get_color() const { return _color; }

private:
    CtMainWin& _ctMainWin;
    std::string _color;
};

QSpinBox* spin_box(const int min, const int max, const int value, const int step = 1)
{
    auto pSpin = new QSpinBox;
    pSpin->setRange(min, max);
    pSpin->setSingleStep(step);
    pSpin->setValue(value);
    return pSpin;
}

// A picture where a part can be marked with the mouse
class CropImage : public QWidget
{
public:
    explicit CropImage(QWidget* pParent) : QWidget{pParent} { setCursor(Qt::CrossCursor); }

    void set_picture(const QPixmap& pixmap)
    {
        const QSize old = _pixmap.size();
        _pixmap = pixmap;
        const QSize size = _pixmap.size();
        if (_crop.isNull() or old.isEmpty()) _crop = QRectF{};
        else _crop = QRectF{_crop.x() * size.width() / old.width(), _crop.y() * size.height() / old.height(),
                            _crop.width() * size.width() / old.width(), _crop.height() * size.height() / old.height()};
        setFixedSize(size);
        update();
    }
    void clear_crop()
    {
        _crop = QRectF{};
        update();
    }
    // The marked part, for a picture of this size. Not valid when all of it is wanted
    QRect get_crop(const QSize& size) const
    {
        const QRectF crop = _crop.normalized() & QRectF{_pixmap.rect()};
        if (crop.width() < 1 or crop.height() < 1) return QRect{};
        const double sx = static_cast<double>(size.width()) / _pixmap.width();
        const double sy = static_cast<double>(size.height()) / _pixmap.height();
        const QRect ret{QPoint{qRound(crop.left() * sx), qRound(crop.top() * sy)}, QSize{qRound(crop.width() * sx), qRound(crop.height() * sy)}};
        return ret == QRect{QPoint{0, 0}, size} ? QRect{} : ret & QRect{QPoint{0, 0}, size};
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter{this};
        painter.drawPixmap(0, 0, _pixmap);
        if (_crop.isNull()) return;
        QPainterPath path;
        path.addRect(rect());
        path.addRect(_crop.normalized());
        painter.fillPath(path, QColor{0, 0, 0, 100});
    }
    void mousePressEvent(QMouseEvent* pEvent) override
    {
        _crop = Qt::LeftButton == pEvent->button() ? QRectF{pEvent->position(), QSizeF{0, 0}} : QRectF{};
        update();
    }
    void mouseMoveEvent(QMouseEvent* pEvent) override
    {
        if (not (pEvent->buttons() & Qt::LeftButton)) return;
        _crop.setBottomRight(pEvent->position());
        update();
    }
    void mouseReleaseEvent(QMouseEvent*) override
    {
        const QRectF crop = _crop.normalized();
        if (crop.width() < 2 or crop.height() < 2) clear_crop(); // a click
    }

private:
    QPixmap _pixmap;
    QRectF _crop;
};

// The dialog for the pictures. It works on the picture with all its pixels
class ImageDialog : public QDialog
{
public:
    ImageDialog(CtMainWin& ctMainWin,
                const CtPixbufPtr& picture,
                const QSize displaySize,
                CtImagePng* pImagePng,
                const std::function<void(const CtDialogs::CtImageDialogResult&)>& onAccept)
     : QDialog{&ctMainWin}
     , _pCtConfig{ctMainWin.get_ct_config()}
     , _picture{picture}
     , _size{displaySize}
     , _ratio{static_cast<double>(displaySize.width()) / displaySize.height()}
     , _pImagePng{pImagePng}
     , _onAccept{onAccept}
    {
        setWindowTitle(_("Image Properties"));
        setAttribute(Qt::WA_DeleteOnClose);
        resize(640, 560);
        auto pLayout = new QVBoxLayout{this};

        auto pTop = new QHBoxLayout;
        pLayout->addLayout(pTop, 1);
        const auto f_button = [this](const char* icon, const CtString& tooltip, const std::function<void()>& f_click) {
            auto pButton = new QToolButton;
            pButton->setIcon(CtIcons::icon(icon));
            pButton->setIconSize(QSize{24, 24});
            pButton->setToolTip(tooltip);
            connect(pButton, &QToolButton::clicked, this, f_click);
            return pButton;
        };
        const auto f_rotate = [this](const bool clockwise) {
            _picture = _picture->rotate_simple(clockwise);
            _size.transpose();
            _ratio = 1. / _ratio;
            _pixelsChanged = true;
            _pCropImage->clear_crop();
            _show_picture();
        };
        const auto f_flip = [this](const bool horizontal) {
            _picture = _picture->flip(horizontal);
            _pixelsChanged = true;
            _pCropImage->clear_crop();
            _show_picture();
        };
        auto pScroll = new QScrollArea;
        pScroll->setAlignment(Qt::AlignCenter);
        _pCropImage = new CropImage{pScroll};
        pScroll->setWidget(_pCropImage);
        QToolButton* const pLeft = f_button("ct_rotate-left", _("Rotate Left"), [f_rotate]() { f_rotate(false); });
        QToolButton* const pRight = f_button("ct_rotate-right", _("Rotate Right"), [f_rotate]() { f_rotate(true); });
        for (QToolButton* pButton : {pLeft, pRight}) pButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
        pScroll->setFrameShape(QFrame::NoFrame);
        pTop->addWidget(pLeft);
        pTop->addWidget(pScroll, 1);
        pTop->addWidget(pRight);

        const CtString cropHelp = _("In order to crop the image, select the area with the mouse before clicking OK");
        auto pFlips = new QHBoxLayout;
        pLayout->addLayout(pFlips);
        for (QToolButton* pButton : {f_button("ct_flip-horizontal", _("Flip Horizontally"), [f_flip]() { f_flip(true); }),
                                     f_button("ct_edit_cut", cropHelp, [this, cropHelp]() { CtDialogs::info_dialog(cropHelp, *this); }),
                                     f_button("ct_flip-vertical", _("Flip Vertically"), [f_flip]() { f_flip(false); })}) {
            pButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            pFlips->addWidget(pButton, 1);
        }

        auto pSizes = new QHBoxLayout;
        pLayout->addLayout(pSizes);
        _pSpinW = new QDoubleSpinBox;
        _pSpinH = new QDoubleSpinBox;
        _pUnit = new QComboBox;
        _pUnit->addItems({_("Pixels"), _("Percentage")});
        _pUnit->setCurrentIndex(_pCtConfig->imageSizeUnitPixels ? 0 : 1);
        _pLock = new QCheckBox{_("Lock aspect ratio")};
        _pLock->setChecked(true);
        pSizes->addWidget(new QLabel{_("Width")});
        pSizes->addWidget(_pSpinW);
        pSizes->addWidget(new QLabel{_("Height")});
        pSizes->addWidget(_pSpinH);
        pSizes->addWidget(_pUnit);
        pSizes->addWidget(_pLock);
        pSizes->addStretch();
        connect(_pSpinW, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](const double value) { _size_edited(value, true/*isWidth*/); });
        connect(_pSpinH, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](const double value) { _size_edited(value, false/*isWidth*/); });
        connect(_pUnit, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](const int idx) {
            _pCtConfig->imageSizeUnitPixels = 0 == idx;
            _show_size();
        });
        connect(_pLock, &QCheckBox::toggled, this, [this](const bool locked) {
            if (locked) _ratio = static_cast<double>(_size.width()) / _size.height();
        });

        if (pImagePng) {
            _add_ocr(ctMainWin, pLayout);
            CtDialogs::append_widget_timestamps(pLayout, pImagePng->getTsCreation(), pImagePng->getTsLastSave(), _pCtConfig->timestampFormat);
        }
        auto pButtons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel};
        pLayout->addWidget(pButtons);
        connect(pButtons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(pButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(this, &QDialog::finished, this, [this]() { if (_pImagePng) _pImagePng->clear_ocr_highlight(); });
        connect(this, &QDialog::accepted, this, [this]() { _accept(); });
        _show_picture();
    }

private:
    bool _in_pixels() const { return 0 == _pUnit->currentIndex(); }

    void _show_size()
    {
        const QSignalBlocker blockerW{_pSpinW}, blockerH{_pSpinH};
        for (QDoubleSpinBox* pSpin : {_pSpinW, _pSpinH}) {
            pSpin->setRange(1, _in_pixels() ? 10000 : 1000);
            pSpin->setDecimals(_in_pixels() ? 0 : 1);
        }
        _pSpinW->setValue(_in_pixels() ? _size.width() : 100. * _size.width() / _picture->get_width());
        _pSpinH->setValue(_in_pixels() ? _size.height() : 100. * _size.height() / _picture->get_height());
    }

    void _size_edited(const double value, const bool isWidth)
    {
        const bool lock = _pLock->isChecked();
        if (_in_pixels()) {
            if (isWidth) _size = QSize{qRound(value), lock ? qRound(value / _ratio) : _size.height()};
            else _size = QSize{lock ? qRound(value * _ratio) : _size.width(), qRound(value)};
        }
        else {
            if (isWidth or lock) _size.setWidth(qRound(_picture->get_width() * value / 100.));
            if (not isWidth or lock) _size.setHeight(qRound(_picture->get_height() * value / 100.));
        }
        _size = _size.expandedTo(QSize{1, 1});
        _show_picture();
    }

    void _show_picture()
    {
        _show_size();
        QSize shown = _size;
        if (shown.width() > 900 or shown.height() > 600) shown.scale(900, 600, Qt::KeepAspectRatio);
        shown = shown.expandedTo(QSize{1, 1});
        _pCropImage->set_picture(QPixmap::fromImage(_picture->image().scaled(shown, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)));
    }

    void _accept()
    {
        if (not _onAccept) return;
        CtDialogs::CtImageDialogResult result{_picture, _size, _pixelsChanged};
        const QRect crop = _pCropImage->get_crop(QSize{_picture->get_width(), _picture->get_height()});
        if (crop.isValid()) {
            result.displaySize = QSize{std::max(1, qRound(1. * _size.width() * crop.width() / _picture->get_width())),
                                       std::max(1, qRound(1. * _size.height() * crop.height() / _picture->get_height()))};
            result.picture = CtPixbuf::create(_picture->image().copy(crop));
            result.pixelsChanged = true;
        }
        _onAccept(result);
    }

    void _add_ocr(CtMainWin& ctMainWin, QVBoxLayout* pLayout);

    CtConfig* const _pCtConfig;
    CtPixbufPtr _picture;
    QSize _size;
    double _ratio;
    bool _pixelsChanged{false};
    const QPointer<CtImagePng> _pImagePng;
    const std::function<void(const CtDialogs::CtImageDialogResult&)> _onAccept;
    CropImage* _pCropImage{nullptr};
    QDoubleSpinBox* _pSpinW{nullptr};
    QDoubleSpinBox* _pSpinH{nullptr};
    QComboBox* _pUnit{nullptr};
    QCheckBox* _pLock{nullptr};
};

void ImageDialog::_add_ocr(CtMainWin& ctMainWin, QVBoxLayout* pLayout)
{
    auto pRow = new QHBoxLayout;
    pLayout->addLayout(pRow);
    auto pStatus = new QLabel;
    pRow->addWidget(pStatus);
    auto pShow = new QPushButton{_("Show OCR Text")};
    pShow->setCheckable(true);
    pRow->addWidget(pShow);
    const auto f_update = [this, pStatus, pShow](const bool scanning) {
        const bool hasText = _pImagePng and not _pImagePng->get_ocr_text().empty();
        const bool scanned = _pImagePng and not _pImagePng->get_ocr_boxes().empty();
        pStatus->setText(CtString{_("OCR")} + ": " + (scanning ? _("Scanning...") : hasText ? _("Scanned") : scanned ? _("No text found") : _("Not scanned")));
        pShow->setEnabled(hasText and not scanning);
    };
    f_update(false/*scanning*/);
    connect(pShow, &QPushButton::toggled, this, [this](const bool on) {
        if (not _pImagePng) return;
        if (on) _pImagePng->highlight_ocr_match(0, static_cast<int>(_pImagePng->get_ocr_text().size()));
        else _pImagePng->clear_ocr_highlight();
    });
    if (CtOcrScan* const pOcrScan = ctMainWin.get_ocr_scan()) {
        auto pRescan = new QPushButton{_("Rescan OCR")};
        pRescan->setAutoDefault(false);
        pRow->addWidget(pRescan);
        const int64_t nodeId = ctMainWin.curr_tree_iter().get_node_id();
        const std::string content = _pImagePng->to_widget_desc(0).getContent();
        auto pTimer = new QTimer{this};
        pTimer->setInterval(200);
        connect(pRescan, &QPushButton::clicked, this, [pOcrScan, nodeId, content, pShow, pRescan, pTimer, f_update]() {
            pShow->setChecked(false);
            pOcrScan->read_picture(nodeId, content);
            pRescan->setEnabled(false);
            f_update(true/*scanning*/);
            pTimer->start();
        });
        connect(pTimer, &QTimer::timeout, this, [pOcrScan, nodeId, content, pRescan, pTimer, f_update]() {
            if (pOcrScan->is_pending(nodeId, content)) return;
            pTimer->stop();
            pRescan->setEnabled(true);
            f_update(false/*scanning*/);
        });
    }
    pRow->addStretch();
}

} // namespace

CtString CtDialogs::latex_handle_dialog(CtMainWin& ctMainWin, const CtString& latex_text, const int64_t tsCreation, const int64_t tsLastSave)
{
    CtConfig* const pCtConfig = ctMainWin.get_ct_config();
    QDialog dialog{&ctMainWin};
    dialog.setWindowTitle(_("Latex Text"));
    dialog.resize(480, 300);
    auto pLayout = new QVBoxLayout{&dialog};
    const CtString error_msg = CtImageLatex::getRenderingErrorMessage(&latex_text);
    if (not error_msg.empty()) {
        auto pLabel = new QLabel{error_msg};
        pLabel->setWordWrap(true);
        pLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        pLayout->addWidget(pLabel);
    }
    auto pRow = new QHBoxLayout;
    pLayout->addLayout(pRow, 1);
    auto pEdit = new QPlainTextEdit;
    pEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    pEdit->setPlainText(latex_text);
    pEdit->setTabStopDistance(4 * pEdit->fontMetrics().horizontalAdvance(' '));
    pRow->addWidget(pEdit, 1);
    auto pColumn = new QVBoxLayout;
    pRow->addLayout(pColumn);
    const auto f_link = [&](const CtString& label, const CtString& tooltip, const char* url) {
        auto pButton = new QPushButton{CtIcons::icon("ct_link_website"), label};
        pButton->setToolTip(tooltip);
        pButton->setAutoDefault(false);
        QObject::connect(pButton, &QPushButton::clicked, &dialog, [url]() { (void)CtOpen::web(url); });
        pColumn->addWidget(pButton);
    };
    f_link(_("Tutorial"), _("LaTeX Math and Equations Tutorial"), "https://latex-tutorial.com/tutorials/amsmath/");
    f_link(_("Reference"), _("LaTeX Math Symbols Reference"), "https://latex-tutorial.com/symbols/math-symbols/");
    pColumn->addStretch();
    pColumn->addWidget(new QLabel{_("Image Size dpi")});
    auto pSize = spin_box(1, 10000, pCtConfig->latexSizeDpi, 10);
    QObject::connect(pSize, qOverload<int>(&QSpinBox::valueChanged), &dialog, [pCtConfig](const int value) { pCtConfig->latexSizeDpi = value; });
    pColumn->addWidget(pSize);
    append_widget_timestamps(pLayout, tsCreation, tsLastSave, pCtConfig->timestampFormat);
    pEdit->setFocus();
    return run_ok_cancel(dialog, pLayout) ? CtString{pEdit->toPlainText()} : CtString{};
}

void CtDialogs::image_handle_dialog(CtMainWin& ctMainWin,
                                    const CtPixbufPtr& picture,
                                    const QSize displaySize,
                                    CtImagePng* pImagePng,
                                    const std::function<void(const CtImageDialogResult&)>& onAccept)
{
    if (not picture) return;
    if (get_no_gui()) {
        if (onAccept) onAccept(CtImageDialogResult{picture, displaySize, false/*pixelsChanged*/});
        return;
    }
    auto pDialog = new ImageDialog{ctMainWin, picture, displaySize, pImagePng, onAccept};
    pDialog->show();
}

bool CtDialogs::drawing_text_dialog(CtMainWin& ctMainWin, CtDrawingText& data)
{
    QDialog dialog{&ctMainWin};
    dialog.setWindowTitle(data.text.empty() ? _("Insert Text") : _("Edit Text"));
    auto pLayout = new QVBoxLayout{&dialog};
    auto pForm = new QFormLayout;
    pLayout->addLayout(pForm);
    auto pText = new QLineEdit{data.text};
    pForm->addRow(_("Text"), pText);
    auto pFont = new QFontComboBox;
    pFont->setCurrentText(CtString{data.fontFamily});
    pForm->addRow(_("Font"), pFont);
    auto pSize = spin_box(4, 200, qRound(data.fontSize));
    pForm->addRow(_("Size"), pSize);
    if (not run_ok_cancel(dialog, pLayout)) return false;
    data.text = CtString{pText->text()};
    data.fontFamily = CtString{pFont->currentText()}.raw();
    data.fontSize = pSize->value();
    return true;
}

bool CtDialogs::canvas_properties_dialog(CtMainWin& ctMainWin, CtCanvasPropsDialogData& data)
{
    QDialog dialog{&ctMainWin};
    dialog.setWindowTitle(_("Canvas Properties"));
    auto pLayout = new QVBoxLayout{&dialog};
    const auto f_row = [](QVBoxLayout* pTo, const std::initializer_list<QWidget*> widgets) {
        auto pRow = new QHBoxLayout;
        for (QWidget* pWidget : widgets) pRow->addWidget(pWidget);
        pRow->addStretch();
        pTo->addLayout(pRow);
    };
    auto pNameBox = group_box(_("Name"));
    auto pName = new QLineEdit{CtString{data.name}};
    pName->selectAll();
    (new QVBoxLayout{pNameBox})->addWidget(pName);
    pLayout->addWidget(pNameBox);

    auto pBackground = group_box(_("Background"));
    auto pBgLayout = new QVBoxLayout{pBackground};
    auto pColor = new ColorButton{ctMainWin, data.bgColor};
    f_row(pBgLayout, {new QLabel{_("Color")}, pColor});
    auto pOpacity = spin_box(0, 100, qRound(data.bgOpacity * 100), 5);
    f_row(pBgLayout, {new QLabel{_("Opacity")}, pOpacity, new QLabel{"%"}});
    pLayout->addWidget(pBackground);

    auto pAppearance = group_box(_("Appearance"));
    auto pAppearanceLayout = new QVBoxLayout{pAppearance};
    auto pCorner = spin_box(0, 50, qRound(data.cornerRadius));
    f_row(pAppearanceLayout, {new QLabel{_("Corner Radius")}, pCorner});
    auto pBorder = new QCheckBox{_("Show Canvas Border When Inactive")};
    pBorder->setChecked(data.showBorderWhenInactive);
    pAppearanceLayout->addWidget(pBorder);
    pLayout->addWidget(pAppearance);
    append_widget_timestamps(pLayout, data.tsCreation, data.tsLastSave, ctMainWin.get_ct_config()->timestampFormat);
    if (not run_ok_cancel(dialog, pLayout)) return false;

    data.name = CtString{pName->text()};
    data.bgColor = pColor->get_color();
    data.bgOpacity = pOpacity->value() / 100.;
    data.cornerRadius = pCorner->value();
    data.showBorderWhenInactive = pBorder->isChecked();
    return true;
}

CtDialogs::CtTableInsert CtDialogs::table_insert_dialog(CtMainWin& ctMainWin)
{
    CtConfig* const pCtConfig = ctMainWin.get_ct_config();
    QDialog dialog{&ctMainWin};
    dialog.setWindowTitle(_("Insert Table"));
    auto pLayout = new QVBoxLayout{&dialog};
    auto pSizes = new QWidget;
    auto pSizesLayout = new QVBoxLayout{pSizes};
    pSizesLayout->setContentsMargins(0, 0, 0, 0);
    pLayout->addWidget(pSizes);
    auto pRows = spin_box(1, 10000, pCtConfig->tableRows);
    auto pColumns = spin_box(1, 10000, pCtConfig->tableColumns);
    auto pWidth = spin_box(1, 10000, pCtConfig->tableColWidthDefault);
    auto pHeight = spin_box(0, 2000, pCtConfig->tableRowHeightDefault);
    const auto f_group = [&](const CtString& title, const CtString& label1, QSpinBox* pSpin1, const CtString& label2, QSpinBox* pSpin2) {
        auto pBox = group_box(title);
        auto pRow = new QHBoxLayout{pBox};
        pRow->setContentsMargins(3, 6, 3, 6);
        pRow->addWidget(new QLabel{label1});
        pRow->addWidget(pSpin1, 1);
        pRow->addSpacing(4);
        pRow->addWidget(new QLabel{label2});
        pRow->addWidget(pSpin2, 1);
        pSizesLayout->addWidget(pBox);
    };
    f_group(_("Table Size"), _("Rows"), pRows, _("Columns"), pColumns);
    f_group(_("Column Properties"), _("Min Width"), pWidth, _("Min Height"), pHeight);
    auto pFromFile = new QCheckBox{_("Import from CSV File")};
    pLayout->addWidget(pFromFile);
    QObject::connect(pFromFile, &QCheckBox::toggled, pSizes, &QWidget::setDisabled);
    pRows->selectAll();
    if (not run_ok_cancel(dialog, pLayout)) return CtTableInsert::Cancel;

    pCtConfig->tableRows = pRows->value();
    pCtConfig->tableColumns = pColumns->value();
    pCtConfig->tableColWidthDefault = pWidth->value();
    pCtConfig->tableRowHeightDefault = pHeight->value();
    return pFromFile->isChecked() ? CtTableInsert::OkFromFile : CtTableInsert::Ok;
}

bool CtDialogs::table_properties_dialog(CtMainWin& ctMainWin, CtWidgetDesc& table, const size_t row, const size_t col)
{
    using Scope = CtTableOps::PropsChange::Scope;
    CtConfig* const pCtConfig = ctMainWin.get_ct_config();
    const CtTableStyle style = CtTableStyle::fromWidgetDesc(table);

    QDialog dialog{&ctMainWin};
    dialog.setWindowTitle(_("Edit Table Properties"));
    auto pLayout = new QVBoxLayout{&dialog};

    pLayout->setSpacing(6);
    // A group with the choice of the cells that change, and below the fields. They wait for a choice
    const auto f_group = [&](const CtString& title, const std::vector<std::pair<CtString, Scope>>& scopes, const std::vector<QWidget*>& fields) {
        auto pGroup = group_box(title, true/*framed*/);
        auto pGrid = new QGridLayout{pGroup};
        pGrid->setContentsMargins(6, 3, 6, 6);
        auto pScope = new QComboBox;
        pScope->addItem(_("None"), static_cast<int>(Scope::None));
        for (const auto& [name, scope] : scopes) pScope->addItem(name, static_cast<int>(scope));
        const int columns = std::max(2, static_cast<int>(fields.size()));
        pGrid->addWidget(new QLabel{_("Apply to:")}, 0, 0);
        pGrid->addWidget(pScope, 0, 1, 1, columns - 1);
        for (size_t i = 0u; i < fields.size(); ++i) {
            fields[i]->setEnabled(false);
            pGrid->addWidget(fields[i], 1, static_cast<int>(i), 1, 1u == fields.size() ? 2 : 1);
        }
        pGrid->setColumnStretch(columns, 1);
        QObject::connect(pScope, qOverload<int>(&QComboBox::currentIndexChanged), pGroup, [fields](const int idx) {
            for (QWidget* pField : fields) pField->setEnabled(idx > 0);
        });
        pLayout->addWidget(pGroup);
        return pScope;
    };
    const auto f_scope = [](const QComboBox* pScope) { return static_cast<Scope>(pScope->currentData().toInt()); };
    const std::vector<std::pair<CtString, Scope>> allScopes{
        {_("Cell"), Scope::Cell}, {_("Row"), Scope::Row}, {_("Column"), Scope::Column}, {_("Table"), Scope::Table}};

    const int colWidth = CtTableOps::col_width(table, col);
    auto pWidth = spin_box(1, 10000, colWidth > 0 ? colWidth : pCtConfig->tableColWidthDefault);
    auto pWidthScope = f_group(_("Column Width"), {{_("Column"), Scope::Column}, {_("Table"), Scope::Table}}, {new QLabel{_("Min Width")}, pWidth});

    auto pHeight = spin_box(0, 2000, get_row_min_height(style, row));
    auto pHeightScope = f_group(_("Row Height"), {{_("Row"), Scope::Row}, {_("Table"), Scope::Table}}, {new QLabel{_("Min Height")}, pHeight});

    auto pHAlign = new QComboBox;
    pHAlign->addItem(_("Left"), "left");
    pHAlign->addItem(_("Center"), "center");
    pHAlign->addItem(_("Right"), "right");
    pHAlign->setCurrentIndex(std::max(0, pHAlign->findData(QString::fromStdString(get_cell_halign(style, row, col)))));
    auto pVAlign = new QComboBox;
    pVAlign->addItem(_("Top"), "top");
    pVAlign->addItem(_("Middle"), "middle");
    pVAlign->addItem(_("Bottom"), "bottom");
    pVAlign->setCurrentIndex(std::max(0, pVAlign->findData(QString::fromStdString(get_cell_valign(style, row, col)))));
    auto pAlignScope = f_group(_("Text Alignment"), allScopes, {new QLabel{_("Horizontal:")}, pHAlign, new QLabel{_("Vertical:")}, pVAlign});

    auto pWrap = new QCheckBox{_("Wrap text")};
    pWrap->setChecked(get_cell_wrap(style, row, col, CtConfig::tableLineWrapping));
    auto pWrapScope = f_group(_("Text Reflow"), allScopes, {pWrap});

    const auto itWidth = style.cellBorderWidths.find({row, col});
    const auto itColor = style.cellBorderColors.find({row, col});
    auto pBorderWidth = spin_box(0, 10, style.cellBorderWidths.end() != itWidth ? itWidth->second : style.borderWidth);
    auto pBorderColor = new ColorButton{ctMainWin, style.cellBorderColors.end() != itColor ? itColor->second : style.borderColor};
    auto pBorderScope = f_group(_("Border"), allScopes, {new QLabel{_("Border Width")}, pBorderWidth, new QLabel{_("Border Color")}, pBorderColor});

    auto pBgColor = new ColorButton{ctMainWin, get_cell_bg_color(style, row, col)};
    auto pBgClear = new QPushButton{_("Clear")};
    pBgClear->setAutoDefault(false);
    QObject::connect(pBgClear, &QPushButton::clicked, pBgColor, [pBgColor]() { pBgColor->set_color(""); });
    auto pBgScope = f_group(_("Background"), allScopes, {new QLabel{_("Background Color")}, pBgColor, pBgClear});

    append_widget_timestamps(pLayout, CtStrUtil::stoll_or_default(table.getProperty("ts_creation"), 0),
                             CtStrUtil::stoll_or_default(table.getProperty("ts_lastsave"), 0), pCtConfig->timestampFormat);
    if (not run_ok_cancel(dialog, pLayout)) return false;

    CtTableOps::PropsChange change;
    change.colWidthScope = f_scope(pWidthScope);
    change.colWidth = pWidth->value();
    change.rowHeightScope = f_scope(pHeightScope);
    change.rowHeight = pHeight->value();
    change.alignScope = f_scope(pAlignScope);
    change.hAlign = pHAlign->currentData().toString().toStdString();
    change.vAlign = pVAlign->currentData().toString().toStdString();
    change.wrapScope = f_scope(pWrapScope);
    change.wrap = pWrap->isChecked();
    change.borderScope = f_scope(pBorderScope);
    change.borderWidth = pBorderWidth->value();
    change.borderColor = pBorderColor->get_color();
    change.bgScope = f_scope(pBgScope);
    change.bgColor = pBgColor->get_color();
    if (Scope::Table == change.colWidthScope) pCtConfig->tableColWidthDefault = change.colWidth;
    return CtTableOps::change_props(table, row, col, change);
}
