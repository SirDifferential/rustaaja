#include "app/browser.h"
#include "app/printview.h"
#ifdef RUSTAAJA_LOCAL_PROOFREADING
#include "app/review.h"
#endif
#include "app/window.h"
#include "project/art.h"
#include "project/styles.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
namespace rustaaja {
namespace {
QLabel *message(QString text = {}) {
    auto l = new QLabel(text);
    l->setWordWrap(true);
    l->setTextFormat(Qt::PlainText);
    return l;
}
bool confirmStyle(QWidget *parent, const StylePlan &plan) {
    QDialog d(parent);
    d.setWindowTitle("Review style changes");
    d.resize(530, 380);
    QVBoxLayout layout(&d);
    QStringList lines = plan.warnings;
    QMap<QString, int> counts;
    for (const auto &ref : plan.references)
        ++counts[ref.path];
    for (const auto &path : plan.changes.keys())
        lines << path +
                     (counts.contains(path) ? QString(" · %1 uses").arg(counts[path]) : QString{});
    for (const auto &path : plan.history)
        if (!plan.changes.contains(path))
            lines << "Clear undo history only · " + path;
    layout.addWidget(message("Save the listed changes, including unsaved edits? Undo history is "
                             "cleared for the listed files. Style changes cannot be undone."));
    auto details = new QPlainTextEdit;
    details->setReadOnly(true);
    details->setPlainText(lines.join("\n"));
    layout.addWidget(details);
    QDialogButtonBox buttons(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons.button(QDialogButtonBox::Cancel)->setDefault(true);
    QObject::connect(&buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    QObject::connect(&buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    layout.addWidget(&buttons);
    return d.exec() == QDialog::Accepted;
}
} // namespace
void Window::authorTools() {
    auto editor = browser->preview->source;
    QString error;
    editor->colors = editorColors(browser->projectFiles(), error);
    if (!error.isEmpty())
        notice(error);
    if (!editor->colors.empty())
        browser->reload();
    projectMenu->setEnabled(true);
    projectMenu->addAction("Manage styles…", this, &Window::manageStyles);
    auto preview = projectMenu->addAction("Approximate print preview…", this, [this] {
        if (!printView)
            printView = new PrintView(*browser, this);
        printView->present();
    });
    browser->preview->addPrintPreview(preview);
#ifdef RUSTAAJA_LOCAL_PROOFREADING
    projectMenu->addAction("Proofreading…", this, [this] {
        auto review = findChild<ReviewDialog *>();
        if (!review)
            review = new ReviewDialog(*browser, this);
        review->present(overrideCli.isEmpty() ? settings.cli : overrideCli);
    });
#endif
    connect(editor, &RawEdit::imageRequested, this, &Window::insertImage);
}
void Window::manageStyles() {
    if (browser->locked)
        return;
    const auto &files = browser->projectFiles();
    auto &docs = browser->documents;
    QString error;
    auto registry = styles(files, docs, error);
    const auto originalRegistry = files.read("markup.toml", 8388608);
    const QString palettePath = ".rustaaja-gui/colors.toml";
    const auto originalPalette = files.read(palettePath, 8388608);
    if (!error.isEmpty())
        return notice(error);
    QDialog d(this);
    d.setWindowTitle("Manage styles");
    d.resize(490, 390);
    QFormLayout form(&d);
    QComboBox choice, kind, space;
    choice.addItem("New style");
    choice.addItems(registry.keys());
    kind.addItems({"Inline", "Block"});
    space.addItems({"Collapse", "Preserve lines"});
    QLineEdit name, color;
    const auto theme = settings.theme();
    const bool light = settings.scheme == Scheme::Light;
    QPushButton pick("Choose…"), reset("Default");
    pick.setObjectName("chooseColor");
    pick.setIconSize(QSize(32, 18));
    reset.setToolTip("Use the theme colour and default opacity");
    QSlider slider(Qt::Horizontal);
    QSpinBox opacity;
    opacity.setObjectName("highlightOpacity");
    opacity.setSuffix("%");
    slider.setRange(0, 100);
    opacity.setRange(0, 100);
    connect(&slider, &QSlider::valueChanged, &opacity, &QSpinBox::setValue);
    connect(&opacity, &QSpinBox::valueChanged, &slider, &QSlider::setValue);
    auto colorRow = new QHBoxLayout;
    colorRow->addWidget(&pick);
    colorRow->addWidget(&color);
    colorRow->addWidget(&reset);
    auto opacityRow = new QHBoxLayout;
    opacityRow->addWidget(&slider);
    opacityRow->addWidget(&opacity);
    QLabel sample("Sample text");
    sample.setAlignment(Qt::AlignCenter);
    sample.setMargin(6);
    bool automatic = true;
    auto defaultColor = [&] { return EditorHighlight{}.base(name.text(), light); };
    auto updateSample = [&] {
        QColor selected(color.text());
        if (!selected.isValid())
            selected = defaultColor();
        QPixmap swatch(pick.iconSize());
        swatch.fill(selected);
        pick.setIcon(QIcon(swatch));
        auto background =
            EditorHighlight{selected, opacity.value()}.background(name.text(), theme.page);
        auto ink = theme.ink;
        if ((qGray(background.rgb()) < 128) == light)
            ink = light ? QColor("#faf7ef") : QColor("#252c30");
        sample.setStyleSheet(
            QString("background:%1; color:%2;").arg(background.name(), ink.name()));
    };
    connect(&color, &QLineEdit::textChanged, &d, updateSample);
    connect(&opacity, &QSpinBox::valueChanged, &d, updateSample);
    connect(&color, &QLineEdit::textEdited, &d, [&] { automatic = false; });
    connect(&name, &QLineEdit::textChanged, &d, [&] {
        if (automatic)
            color.setText(defaultColor().name());
    });
    connect(&reset, &QPushButton::clicked, &d, [&] {
        automatic = true;
        color.setText(defaultColor().name());
        opacity.setValue(EditorHighlight::defaultOpacity);
    });
    connect(&pick, &QPushButton::clicked, &d, [&] {
        QColor initial(color.text());
        auto selected =
            QColorDialog::getColor(initial.isValid() ? initial : defaultColor(), &d,
                                   "Editor highlight", QColorDialog::DontUseNativeDialog);
        if (selected.isValid()) {
            automatic = false;
            color.setText(selected.name());
        }
    });
    QCheckBox indent("Indent in editor");
    indent.setObjectName("editorIndent");
    indent.setToolTip(
        "Indent the first visual line. Block styles take precedence over inline styles.");
    QCheckBox definitions("Add empty definitions to missing export profiles");
    QDialogButtonBox buttons(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    QPushButton remove("Delete style");
    name.setObjectName("tagName");
    color.setObjectName("editorColor");
    choice.setObjectName("existingStyle");
    auto info = message();
    QListWidget refs;
    refs.hide();
    form.addRow("Style", &choice);
    form.addRow("Tag name", &name);
    form.addRow("Kind", &kind);
    form.addRow("Whitespace", &space);
    form.addRow(&indent);
    form.addRow("Editor highlight", colorRow);
    form.addRow("Opacity", opacityRow);
    form.addRow("Preview", &sample);
    form.addRow(&definitions);
    form.addRow(info);
    form.addRow(&refs);
    buttons.addButton(&remove, QDialogButtonBox::DestructiveRole);
    form.addRow(&buttons);
    connect(&kind, &QComboBox::currentIndexChanged, &d, [&](int i) {
        space.setEnabled(i);
        indent.setChecked(!i);
        if (!i)
            space.setCurrentIndex(0);
    });
    auto load = [&] {
        auto current = registry.value(choice.currentText());
        name.setText(current.name);
        kind.setCurrentIndex(current.block);
        space.setEnabled(current.block);
        space.setCurrentIndex(current.lines);
        automatic = !current.color.isValid();
        color.setText(automatic ? defaultColor().name() : current.color.name());
        opacity.setValue(current.opacity);
        indent.setChecked(current.indent);
        remove.setEnabled(choice.currentIndex() != 0);
        definitions.setChecked(choice.currentIndex() == 0);
        refs.hide();
        info->setText("Rename a tag by changing its name. Colours affect this editor only.");
    };
    load();
    connect(&choice, &QComboBox::currentIndexChanged, &d, load);
    connect(&buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    auto submit = [&](bool deleting) {
        if (browser->locked)
            return;
        auto old = choice.currentIndex() ? choice.currentText() : QString{};
        Style style;
        if (!deleting) {
            style = {name.text(),          bool(kind.currentIndex()), bool(space.currentIndex()),
                     QColor(color.text()), opacity.value(),           indent.isChecked()};
            if (style.name.isEmpty())
                return info->setText("Enter a tag name.");
            if (!color.text().isEmpty() &&
                (!style.color.isValid() || style.color.name() != color.text().toLower()))
                return info->setText("Choose a colour or enter a value like #224466.");
            if (automatic && style.color == defaultColor())
                style.color = {};
        }
        if (originalRegistry != files.read("markup.toml", 8388608) ||
            originalPalette != files.read(palettePath, 8388608))
            return info->setText("Styles changed on disk. Reopen this dialog.");
        StylePlan plan;
        plan.prepare(files, docs, old, style, definitions.isChecked());
        refs.clear();
        refs.hide();
        if (!plan.error.isEmpty()) {
            info->setText(plan.error);
            for (const auto &ref : plan.references) {
                auto item =
                    new QListWidgetItem(ref.path + " · line " + QString::number(ref.line), &refs);
                item->setData(Qt::UserRole, ref.path);
                item->setData(Qt::UserRole + 1, ref.offset);
            }
            refs.setVisible(refs.count() > 0);
            return;
        }
        if (plan.changes.empty())
            return info->setText("No changes.");
        const bool editorOnly = plan.changes.size() == 1 && plan.changes.contains(palettePath) &&
                                plan.history.isEmpty();
        if ((!editorOnly && !confirmStyle(&d, plan)) || browser->locked)
            return;
        auto editor = browser->preview->source;
        editor->remember();
        auto failure = plan.commit(files, docs);
        if (!failure.isEmpty())
            return info->setText(failure);
        editor->colors = editorColors(files, error);
        editor->bind(nullptr, {}, true);
        browser->reload();
        watch();
        emit editor->edited();
        if (client->busy()) {
            recheck = true;
            client->invalidate();
        } else
            run(false);
        d.accept();
    };
    connect(&buttons, &QDialogButtonBox::accepted, &d, [&] { submit(false); });
    connect(&remove, &QPushButton::clicked, &d, [&] { submit(true); });
    auto reveal = [&](QListWidgetItem *item) {
        auto path = item->data(Qt::UserRole).toString();
        if (!browser->reveal(path))
            return;
        auto e = browser->preview->source;
        if (e->isFormatted())
            e->revealMode(false);
        if (auto b = docs.find(path)) {
            auto at = item->data(Qt::UserRole + 1).toInt();
            auto c = e->textCursor();
            c.setPosition(b->position(qMin<int>(at, b->bytes.size())));
            c.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor,
                           choice.currentText().size());
            e->setTextCursor(c);
            e->ensureCursorVisible();
        }
        d.reject();
    };
    connect(&refs, &QListWidget::itemClicked, &d, reveal);
    connect(&refs, &QListWidget::itemActivated, &d, reveal);
    d.exec();
}
void Window::insertImage() {
    auto editor = browser->preview->source;
    if (!editor->isFormatted() || editor->isReadOnly())
        return;
    auto path = editor->filename();
    auto revision = browser->documents.find(path)->revision;
    const auto &files = browser->projectFiles();
    QDialog d(this);
    d.setWindowTitle("Insert image");
    QFormLayout form(&d);
    QComboBox asset, layout, crop;
    auto disk = files.scan();
    for (auto i = disk.entries.cbegin(); i != disk.entries.cend(); ++i)
        if (i.key().startsWith("assets/images/") && i->type == Entry::File)
            asset.addItem(i.key());
    asset.setObjectName("imageAsset");
    asset.setPlaceholderText("Choose an image from assets/images");
    asset.setCurrentIndex(-1);
    asset.setMinimumContentsLength(32);
    asset.setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    QPushButton copy("Import PNG or JPEG…");
    QLineEdit alt, caption;
    alt.setPlaceholderText("Leave blank for a decorative image");
    layout.addItems({"In flow", "Full page (fill and crop)", "Full page (fit within margins)"});
    crop.addItems({"center", "top", "bottom", "left", "right"});
    layout.setObjectName("imageLayout");
    QSpinBox width;
    width.setRange(1, 100);
    width.setValue(100);
    width.setSuffix("%");
    form.addRow("Image", &asset);
    form.addRow("", &copy);
    form.addRow("Alt text", &alt);
    form.addRow("Layout", &layout);
    form.addRow("Width", &width);
    form.addRow("Caption", &caption);
    form.addRow("Print crop", &crop);
    auto info = message(
        "Imported files are copied unchanged into assets/images. Undo removes only the directive.");
    form.addRow(info);
    QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto insert = buttons.button(QDialogButtonBox::Ok);
    insert->setText("Insert");
    form.addRow(&buttons);
    connect(&layout, &QComboBox::currentIndexChanged, &d, [&](int mode) {
        width.setEnabled(mode != Illustration::FullPage);
        caption.setEnabled(mode == Illustration::Inline);
        crop.setEnabled(mode == Illustration::FullPage);
    });
    layout.setCurrentIndex(Illustration::FullPage);
    insert->setEnabled(false);
    connect(&asset, &QComboBox::currentIndexChanged, &d,
            [insert](int index) { insert->setEnabled(index >= 0); });
    connect(&copy, &QPushButton::clicked, &d, [&] {
        auto file = QFileDialog::getOpenFileName(
            &d, "Import image", {},
            "Images (*.jpg *.jpeg *.png *.JPG *.JPEG *.PNG);;All files (*)");
        if (file.isEmpty())
            return;
        asset.addItem("Import · " + QFileInfo(file).fileName(), file);
        asset.setCurrentIndex(asset.count() - 1);
    });
    connect(&buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    connect(&buttons, &QDialogButtonBox::accepted, &d, [&] {
        auto b = browser->documents.find(path);
        if (!b || editor->filename() != path || revision != b->revision || editor->isReadOnly() ||
            !editor->isFormatted())
            return info->setText("Scene changed. Reopen this dialog.");
        auto file = asset.currentData().toString();
        Illustration image{file.isEmpty() ? asset.currentText()
                                          : "assets/images/" + QFileInfo(file).fileName(),
                           alt.text(),
                           caption.text(),
                           crop.currentText(),
                           Illustration::Layout(layout.currentIndex()),
                           width.value()};
        auto problem = image.prepare(files, file);
        if (!problem.isEmpty())
            return info->setText(problem);
        bool inserted = editor->insertDirective(image.directive());
        if (!file.isEmpty()) {
            browser->reload();
            watch();
        }
        if (!inserted)
            notice("Choose a paragraph boundary. " +
                   (file.isEmpty() ? QString{} : "Imported file retained · " + image.path));
        d.accept();
    });
    d.exec();
}
} // namespace rustaaja
