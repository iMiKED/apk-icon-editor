#include "adaptivereplacementdialog.h"
#include "adaptiveicon.h"
#include "globals.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSet>
#include <QStackedWidget>
#include <QVBoxLayout>

AdaptiveReplacementDialog::AdaptiveReplacementDialog(Icon *icon, const QPixmap &replacement,
        int densityCount, const QList<Icon *> &legacy, QWidget *parent) : QDialog(parent)
{
    const bool standalone = icon->isXmlDrawableIcon();
    const bool maskOnly = !standalone && replacement.isNull();
    setWindowTitle(maskOnly ? Icon::layerName(IconLayer::Monochrome)
                            : standalone ? tr("XML Icon Replacement") : tr("Adaptive Icon Replacement"));
    setMinimumWidth(380);
    QVBoxLayout *layout = new QVBoxLayout(this);
    QString title = icon->getEntryRoleTitle();
    if (standalone && !icon->getLauncherComponent().isEmpty()) title += "\n" + icon->getLauncherComponent();
    QLabel *entry = new QLabel(title + "\n" + icon->getResourceRef(), this);
    entry->setTextFormat(Qt::PlainText);
    entry->setWordWrap(true);
    layout->addWidget(entry);

    QHBoxLayout *previews = new QHBoxLayout;
    QLabel *newPreview = nullptr;
    QLabel *newCaption = nullptr;
    const QList<QPixmap> images = maskOnly ? QList<QPixmap>() : QList<QPixmap>{icon->getPixmap(), replacement};
    const QStringList captions = { tr("Current icon"), standalone ? tr("New icon") : tr("New foreground") };
    for (qsizetype i = 0; i < images.size(); ++i) {
        QVBoxLayout *column = new QVBoxLayout;
        QLabel *preview = new QLabel(this);
        preview->setFixedSize(128, 128);
        preview->setAlignment(Qt::AlignCenter);
        preview->setPixmap(images.at(i).scaled(112, 112, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        QLabel *caption = new QLabel(captions.at(i), this);
        if (i == 1) {
            newPreview = preview;
            newCaption = caption;
            preview->setObjectName("replacementPreview");
        }
        caption->setAlignment(Qt::AlignCenter);
        caption->setWordWrap(true);
        column->addWidget(preview, 0, Qt::AlignHCenter);
        column->addWidget(caption);
        previews->addLayout(column);
    }
    layout->addLayout(previews);
    QFormLayout *details = new QFormLayout;
    if (!standalone && !maskOnly) addAdaptiveControls(details, icon, replacement, newPreview, newCaption);
    details->addRow(tr("Densities:"), new QLabel(tr("%1 variants").arg(densityCount), this));
    layout->addLayout(details);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    auto *apply = buttons->button(QDialogButtonBox::Ok);
    if (standalone) {
        auto *notice = new QLabel(tr("This launcher entry will use a PNG for each density instead of the XML drawable. The original XML and other entries will stay unchanged."), this);
        notice->setWordWrap(true);
        layout->addWidget(notice);
    } else {
        addMonochromeControls(layout, icon, replacement, apply);
        if (!maskOnly) addLegacyControls(layout, legacy);
    }
    if (!maskOnly) apply->setText(tr("Replace"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void AdaptiveReplacementDialog::addAdaptiveControls(QFormLayout *details, const Icon *icon,
        const QPixmap &replacement, QLabel *preview, QLabel *caption)
{
    auto *foreground = new QRadioButton(tr("Foreground only"), this);
    fullIcon = new QRadioButton(tr("Entire icon"), this);
    fullIcon->setObjectName("replaceEntireIcon");
    foreground->setChecked(true);
    auto *modes = new QHBoxLayout;
    modes->addWidget(foreground);
    modes->addWidget(fullIcon);
    modes->addStretch();
    details->addRow(modes);

    background = icon->getReplacementBackground();
    if (!background.isValid()) background.color = Qt::white;
    auto *options = new QStackedWidget(this);
    options->addWidget(new QLabel(icon->hasReplacementBackground() ? tr("Keep current") : tr("Keep original"), options));
    auto *controls = new QWidget(options);
    auto *row = new QHBoxLayout(controls);
    row->setContentsMargins(0, 0, 0, 0);
    auto *color = new QPushButton(controls);
    color->setObjectName("backgroundColor");
    color->setAutoDefault(false);
    color->setToolTip(tr("Choose background color"));
    auto *image = new QPushButton(tr("Image..."), controls);
    image->setObjectName("backgroundImage");
    image->setAutoDefault(false);
    auto *clear = new QPushButton(controls);
    clear->setObjectName("clearBackgroundImage");
    clear->setAutoDefault(false);
    const QPixmap cross(":/gfx/actions/close.png");
    QPixmap muted(cross.size());
    muted.fill(Qt::transparent);
    QPainter painter(&muted);
    painter.setOpacity(0.55);
    painter.drawPixmap(0, 0, cross);
    painter.end();
    QIcon clearIcon(cross);
    clearIcon.addPixmap(muted, QIcon::Disabled);
    clear->setIcon(clearIcon);
    clear->setToolTip(tr("Remove background image"));
    clear->setAccessibleName(clear->toolTip());
    row->addWidget(color);
    row->addWidget(image);
    row->addWidget(clear);
    row->addStretch();
    options->addWidget(controls);
    details->addRow(tr("Background:"), options);

    const auto refresh = [=]() {
        const bool full = fullIcon->isChecked();
        options->setCurrentIndex(full ? 1 : 0);
        QPixmap swatch(18, 18);
        swatch.fill(background.color);
        QPainter border(&swatch);
        border.setPen(palette().color(QPalette::Mid));
        border.drawRect(swatch.rect().adjusted(0, 0, -1, -1));
        border.end();
        color->setIcon(QIcon(swatch));
        color->setText(background.color.name().toUpper());
        image->setIcon(background.image.isNull() ? QIcon() : QIcon(background.image.scaled(20, 20, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        clear->setEnabled(!background.image.isNull());
        const int height = qMax(color->sizeHint().height(), image->sizeHint().height());
        color->setFixedHeight(height);
        image->setFixedHeight(height);
        clear->setFixedSize(height, height);
        caption->setText(full ? tr("New icon") : tr("New foreground"));
        preview->setPixmap(full ? AdaptiveIcon::composeReplacement(replacement, background, QSize(112, 112)).preview
                                : replacement.scaled(112, 112, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    };
    connect(fullIcon, &QRadioButton::toggled, this, refresh);
    connect(color, &QPushButton::clicked, this, [this, refresh]() {
        const auto selected = QColorDialog::getColor(background.color, this, tr("Choose background color"));
        if (selected.isValid()) {
            background.color = selected;
            refresh();
        }
    });
    connect(image, &QPushButton::clicked, this, [this, refresh]() {
        const QString path = QFileDialog::getOpenFileName(this, tr("Choose background image"), {}, Image::Formats::openDialogFilter());
        if (path.isEmpty()) return;
        const QPixmap selected(path);
        if (selected.isNull()) {
            QMessageBox::warning(this, windowTitle(), tr("Could not load the background image."));
            return;
        }
        background.image = selected;
        refresh();
    });
    connect(clear, &QPushButton::clicked, this, [this, refresh]() {
        background.image = {};
        refresh();
    });
    refresh();
}

AdaptiveBackground AdaptiveReplacementDialog::replacementBackground() const
{
    return fullIcon && fullIcon->isChecked() ? background : AdaptiveBackground();
}

void AdaptiveReplacementDialog::addMonochromeControls(QVBoxLayout *layout, const Icon *icon,
                                                      const QPixmap &replacement, QPushButton *apply)
{
    auto *group = new QGroupBox(Icon::layerName(IconLayer::Monochrome), this);
    auto *grid = new QGridLayout(group);
    auto *modes = new QButtonGroup(group);
    const auto option = [&](MonochromeEdit::Mode mode, const QString &text, const QString &name) {
        auto *button = new QRadioButton(text, group);
        button->setObjectName(name);
        modes->addButton(button, mode);
        grid->addWidget(button, mode, 0, 1, mode == MonochromeEdit::Image ? 1 : 2);
        return button;
    };
    const bool maskOnly = replacement.isNull();
    option(MonochromeEdit::Keep, tr("Leave unchanged"), "keepMonochrome")->setChecked(true);
    option(MonochromeEdit::Foreground, tr("Use foreground alpha"), "alphaMonochrome");
    auto *custom = option(MonochromeEdit::Image, tr("Custom image"), "customMonochrome");
    if (icon->hasMonochromeLayer()) option(MonochromeEdit::Remove, tr("Remove layer"), "removeMonochrome");
    auto *browse = new QPushButton(tr("Image..."), group);
    browse->setObjectName("loadMonochrome");
    browse->setAutoDefault(false);
    grid->addWidget(browse, MonochromeEdit::Image, 1, Qt::AlignLeft);
    grid->setColumnStretch(1, 1);
    auto *preview = new QLabel(group);
    preview->setObjectName("monochromePreview");
    preview->setFixedSize(84, 84);
    preview->setAlignment(Qt::AlignCenter);
    preview->setWordWrap(true);
    grid->addWidget(preview, 0, 2, 4, 1, Qt::AlignCenter);
    auto *notice = new QLabel(group);
    notice->setObjectName("monochromeNotice");
    notice->setWordWrap(true);
    grid->addWidget(notice, 4, 0, 1, 3);
    layout->addWidget(group);

    const auto refresh = [=]() {
        monochrome.mode = static_cast<MonochromeEdit::Mode>(modes->checkedId());
        QString error;
        QImage mask;
        if (monochrome.mode == MonochromeEdit::Keep) {
            mask = icon->themedMask();
        } else if (monochrome.mode != MonochromeEdit::Remove) {
            const auto layer = icon->prepareMonochrome(monochrome, replacement,
                    replacementBackground().isValid() || icon->hasReplacementBackground());
            if (layer.status == MonochromeLayer::Empty)
                error = tr("The mask is empty. Choose an image with visible artwork.");
            else if (layer.status == MonochromeLayer::Solid)
                error = tr("The mask is solid. Choose an image with a transparent background.");
            else mask = layer.mask;
        }
        apply->setEnabled(error.isEmpty() && (!maskOnly || monochrome.mode != MonochromeEdit::Keep));
        notice->setText(error);
        notice->setVisible(!error.isEmpty());
        if (mask.isNull()) {
            preview->setText(error.isEmpty() ? tr("No layer") : QString());
        } else {
            const auto colors = palette();
            const auto image = Icon::colorizeMask(mask, {colors.text().color(), colors.alternateBase().color()});
            preview->setPixmap(image.scaled(preview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        }
    };
    const auto chooseImage = [=]() {
        const auto path = QFileDialog::getOpenFileName(this, tr("Choose monochrome image"), {}, Image::Formats::openDialogFilter());
        if (path.isEmpty()) return;
        QImage image(path);
        if (image.isNull()) {
            QMessageBox::warning(this, windowTitle(), tr("Could not load the monochrome image."));
            return;
        }
        monochrome.image = image;
        browse->setToolTip(QDir::toNativeSeparators(path));
        custom->setChecked(true);
        refresh();
    };
    connect(browse, &QPushButton::clicked, this, chooseImage);
    connect(modes, &QButtonGroup::idClicked, this, [=](int id) {
        if (id == MonochromeEdit::Image && monochrome.image.isNull()) {
            const auto previous = monochrome.mode;
            chooseImage();
            if (monochrome.image.isNull()) modes->button(previous)->setChecked(true);
        }
        refresh();
    });
    if (fullIcon) connect(fullIcon, &QRadioButton::toggled, this, refresh);
    refresh();
}

void AdaptiveReplacementDialog::addLegacyControls(QVBoxLayout *layout, const QList<Icon *> &legacy)
{
    QSet<QString> paths;
    bool writable = true;
    for (Icon *alternative : legacy) {
        paths.insert(alternative->getFilename());
        writable = writable && !alternative->isReadOnly();
    }
    legacyCheck = new QCheckBox(tr("Also update legacy bitmap alternatives"), this);
    legacyCheck->setObjectName("updateLegacyCheck");
    legacyCheck->setChecked(false);
    legacyCheck->setEnabled(!paths.isEmpty() && writable);
    layout->addWidget(legacyCheck);
    QLabel *status = new QLabel(this);
    status->setWordWrap(true);
    layout->addWidget(status);
    const int count = paths.size();
    const auto updateStatus = [this, status, count, writable](bool checked) {
        status->setText(count == 0 ? tr("No legacy alternatives")
                : !writable ? tr("Legacy alternatives include read-only split resources")
                : checked ? tr("Legacy: %1 files will be updated").arg(count)
                          : tr("Legacy: %1 files unchanged").arg(count));
    };
    connect(legacyCheck, &QCheckBox::toggled, this, updateStatus);
    updateStatus(false);
}

bool AdaptiveReplacementDialog::updateLegacy() const
{
    return legacyCheck && legacyCheck->isEnabled() && legacyCheck->isChecked();
}
