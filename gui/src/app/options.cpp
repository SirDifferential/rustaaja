#include "app/settings.h"
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFontComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTextEdit>
#include <QVBoxLayout>

namespace rustaaja {
bool options(QWidget *parent, Settings &settings) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Options");
    QVBoxLayout layout(&dialog);
    auto tabs = new QTabWidget;
    layout.addWidget(tabs);
    auto page = [&](QString label) {
        auto widget = new QWidget;
        auto form = new QFormLayout(widget);
        form->setContentsMargins(18, 18, 18, 18);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        tabs->addTab(widget, label);
        return form;
    };
    auto spin = [](QFormLayout *form, QString label, int initial, int min, int max,
                   QString suffix) {
        auto field = new QSpinBox;
        field->setRange(min, max);
        field->setValue(initial);
        field->setSuffix(suffix);
        form->addRow(label, field);
        return field;
    };
    auto general = page("&General");
    auto cli = new QLineEdit(settings.cli);
    cli->setPlaceholderText("Beside Rustaaja or on PATH");
    auto browse = new QPushButton("Browse…");
    auto row = new QHBoxLayout;
    row->addWidget(cli);
    row->addWidget(browse);
    general->addRow("Compiler", row);
    QObject::connect(browse, &QPushButton::clicked, &dialog, [&] {
        auto path = QFileDialog::getOpenFileName(&dialog, "Choose rustaaja-cli", cli->text());
        if (!path.isEmpty())
            cli->setText(path);
    });
    auto autosave = spin(general, "Autosave interval", settings.autosave, 1, 86400, " s");
    auto undo = spin(general, "Undo steps", settings.undo, 1, 1000000, "");
    auto budget = spin(general, "Undo memory", settings.budget, 1, 8192, " MiB");
    auto note = new QLabel("Autosave writes changed files only. Undo history is kept separately "
                           "for each file until the project closes.");
    note->setWordWrap(true);
    general->addRow(note);
    auto editor = page("&Editor");
    auto theme = new QComboBox;
    theme->setObjectName("theme");
    theme->addItems({"Green on black", "Amber on black", "Light", "Dark"});
    theme->setCurrentIndex(int(settings.scheme));
    editor->addRow("Theme", theme);
    auto family = new QFontComboBox;
    family->setCurrentFont(settings.font());
    editor->addRow("Typeface", family);
    auto size = spin(editor, "Font size", settings.size, 6, 72, " pt");
    auto gutter = spin(editor, "Side margins", settings.gutter, 0, 200, " px");
    auto wrap = new QCheckBox("Wrap lines");
    wrap->setChecked(settings.wrap);
    auto justify = new QCheckBox("Justify prose");
    justify->setChecked(settings.justify);
    editor->addRow(wrap, justify);
    auto sample = new QTextEdit;
    sample->setReadOnly(true);
    sample->setPlainText("The last ferry slipped away from the pier. By the time the lights faded, "
                         "the tide had turned.");
    sample->setMinimumHeight(130);
    editor->addRow(sample);
    auto read = [&] {
        Settings s = settings;
        s.autosave = autosave->value();
        s.undo = undo->value();
        s.budget = budget->value();
        s.cli = cli->text();
        if (family->currentFont().family() != settings.font().family())
            s.family = family->currentFont().family();
        s.size = size->value();
        if (s.size != settings.size)
            s.zoomSteps = 0;
        s.gutter = gutter->value();
        s.wrap = wrap->isChecked();
        s.justify = justify->isChecked();
        s.scheme = Scheme(theme->currentIndex());
        return s;
    };
    auto preview = [&] {
        auto s = read();
        auto t = s.theme();
        sample->setFont(s.font());
        sample->setStyleSheet(
            QString(
                "QTextEdit{padding:8px "
                "%1px;background:%2;color:%3;selection-background-color:%4;selection-color:%5;}")
                .arg(s.gutter)
                .arg(t.page.name(), t.ink.name(), t.selection.name(), t.selected.name()));
        sample->setLineWrapMode(s.wrap ? QTextEdit::WidgetWidth : QTextEdit::NoWrap);
        sample->setAlignment(s.justify ? Qt::AlignJustify : Qt::AlignLeft);
    };
    for (auto field : {size, gutter})
        QObject::connect(field, &QSpinBox::valueChanged, &dialog, preview);
    for (auto field : {wrap, justify})
        QObject::connect(field, &QCheckBox::toggled, &dialog, preview);
    QObject::connect(theme, &QComboBox::currentIndexChanged, &dialog, preview);
    QObject::connect(family, &QFontComboBox::currentFontChanged, &dialog, preview);
    preview();
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout.addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        Settings next = read();
        QFileInfo file(next.cli);
        if (!next.cli.isEmpty() && (!file.isAbsolute() || !file.isFile() || !file.isExecutable())) {
            QMessageBox::warning(&dialog, "Compiler",
                                 "Choose an executable by absolute path or clear the field for "
                                 "automatic discovery.");
            return;
        }
        if (!next.saveChanges(settings)) {
            QMessageBox::warning(&dialog, "Options", "Could not save local preferences.");
            return;
        }
        settings = next;
        dialog.accept();
    });
    dialog.resize(510, 450);
    return dialog.exec() == QDialog::Accepted;
}
} // namespace rustaaja
