#include "app/settings.h"
#include "spelling/project.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFontComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTextEdit>
#include <QVBoxLayout>

namespace rustaaja {
namespace {
class ProofreadingPage final : public QWidget {
    ProjectDictionary &project;
    SpellingOptions draft;
    QComboBox *dictionaries = new QComboBox;
    QListWidget *list = new QListWidget;
    QLineEdit *search = new QLineEdit;
    QLineEdit *input = new QLineEdit;
    QLabel *warning = new QLabel;
    QPushButton *clear = new QPushButton("Clear temporary ignores");

    void showWords() {
        list->clear();
        for (auto i = draft.words.cbegin(); i != draft.words.cend(); ++i) {
            if (i.value().contains(search->text(), Qt::CaseInsensitive)) {
                auto item = new QListWidgetItem(i.value(), list);
                item->setData(Qt::UserRole, i.key());
            }
        }
    }

    void selectCustom(const QString &path) {
        const auto id = QFileInfo(path).completeBaseName();
        int index = dictionaries->findData(path);
        if (index < 0) {
            dictionaries->addItem(id + " (local)", path);
            index = dictionaries->count() - 1;
            dictionaries->setItemData(index, id, Qt::UserRole + 1);
            dictionaries->setItemData(index, path, Qt::ToolTipRole);
        }
        dictionaries->setCurrentIndex(index);
    }

  public:
    explicit ProofreadingPage(ProjectDictionary &source)
        : project(source), draft(source.options()) {
        auto layout = new QVBoxLayout(this);
        auto row = new QHBoxLayout;
        row->addWidget(new QLabel("Dictionary"));
        dictionaries->setObjectName("spellingDictionary");
        for (const auto &pair : DictionaryFiles::installed()) {
            if (dictionaries->findText(pair.name()) >= 0)
                continue;
            dictionaries->addItem(pair.name());
            dictionaries->setItemData(dictionaries->count() - 1, pair.name(), Qt::UserRole + 1);
            dictionaries->setItemData(dictionaries->count() - 1, pair.affix, Qt::ToolTipRole);
        }
        if (!draft.custom.isEmpty())
            selectCustom(draft.custom);
        else {
            auto index = dictionaries->findText(draft.id);
            if (index < 0) {
                dictionaries->addItem(draft.id + " (missing)");
                index = dictionaries->count() - 1;
                dictionaries->setItemData(index, draft.id, Qt::UserRole + 1);
            }
            dictionaries->setCurrentIndex(index);
        }
        row->addWidget(dictionaries, 1);
        auto browse = new QPushButton("Browse…");
        row->addWidget(browse);
        layout->addLayout(row);
        connect(browse, &QPushButton::clicked, this, [this] {
            auto path = QFileDialog::getOpenFileName(
                this, "Choose a Hunspell dictionary",
                dictionaries->currentData(Qt::ToolTipRole).toString(), "Hunspell (*.aff *.dic)");
            if (!path.isEmpty())
                selectCustom(path.chopped(4) + ".aff");
        });
        auto note =
            new QLabel("Choose a UTF-8 dictionary. Custom file paths stay on this computer.");
        note->setWordWrap(true);
        layout->addWidget(note);
        layout->addWidget(new QLabel("Words learned for this project"));
        search->setPlaceholderText("Search learned words");
        search->setObjectName("wordSearch");
        list->setObjectName("learnedWords");
        list->setSelectionMode(QAbstractItemView::ExtendedSelection);
        layout->addWidget(search);
        layout->addWidget(list, 1);
        connect(search, &QLineEdit::textChanged, this, &ProofreadingPage::showWords);
        showWords();
        auto buttons = new QHBoxLayout;
        input->setObjectName("newWord");
        input->setPlaceholderText("One word");
        buttons->addWidget(input, 1);
        const bool editable = !project.locked && project.wordsError.isEmpty();
        input->setEnabled(editable);
        for (auto kind : {Learn::Word, Learn::Name}) {
            auto add = new QPushButton(kind == Learn::Name ? "Learn name" : "Learn word");
            if (kind == Learn::Name)
                add->setToolTip("Enter a name or its English possessive to learn both forms.");
            buttons->addWidget(add);
            add->setEnabled(false);
            connect(input, &QLineEdit::textChanged, this, [add, editable](const QString &text) {
                add->setEnabled(editable && !text.trimmed().isEmpty());
            });
            connect(add, &QPushButton::clicked, this, [this, kind] {
                auto error = draft.add(input->text().trimmed(), kind);
                if (!error.isEmpty()) {
                    QMessageBox::warning(this, "Project dictionary", error);
                    return;
                }
                input->clear();
                search->clear();
                showWords();
            });
        }
        auto remove = new QPushButton("Remove selected");
        buttons->addWidget(remove);
        layout->addLayout(buttons);
        remove->setEnabled(false);
        connect(list, &QListWidget::itemSelectionChanged, this, [this, remove, editable] {
            remove->setEnabled(editable && !list->selectedItems().isEmpty());
        });
        connect(remove, &QPushButton::clicked, this, [this] {
            for (auto item : list->selectedItems())
                draft.words.remove(item->data(Qt::UserRole).toString());
            showWords();
        });
        clear->setEnabled(project.hasIgnores());
        connect(clear, &QPushButton::clicked, this, [this] {
            draft.clearIgnored = true;
            clear->setEnabled(false);
        });
        layout->addWidget(clear);
        dictionaries->setEnabled(!project.locked && project.configError.isEmpty());
        browse->setEnabled(dictionaries->isEnabled());
        QStringList messages;
        if (project.locked)
            messages << "This project is read-only.";
        for (const auto &message : {project.configError, project.wordsError, project.lookupError})
            if (!message.isEmpty())
                messages << message;
        auto pair = draft.resolve();
        if (project.lookupError.isEmpty() &&
            (!QFileInfo(pair.affix).isFile() || !QFileInfo(pair.words).isFile()))
            messages << "Dictionary missing. Choose another installed dictionary or browse for the "
                        "pair.";
        warning->setTextFormat(Qt::PlainText);
        warning->setWordWrap(true);
        warning->setText(messages.join("\n"));
        warning->setVisible(!messages.isEmpty());
        layout->addWidget(warning);
    }

    QString save() {
        draft.id = dictionaries->currentData(Qt::UserRole + 1).toString();
        draft.custom = dictionaries->currentData().toString();
        return project.save(draft);
    }
};
} // namespace
bool options(QWidget *parent, Settings &settings, ProjectDictionary *project) {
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
    auto proof = project ? new ProofreadingPage(*project) : nullptr;
    if (proof)
        tabs->addTab(proof, "&Proofreading");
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
        if (proof) {
            auto error = proof->save();
            if (!error.isEmpty()) {
                if (!settings.saveChanges(next))
                    error += "\nCould not restore local preferences.";
                tabs->setCurrentWidget(proof);
                QMessageBox::warning(&dialog, "Proofreading", error);
                return;
            }
        }
        settings = next;
        dialog.accept();
    });
    dialog.resize(510, 450);
    return dialog.exec() == QDialog::Accepted;
}
} // namespace rustaaja
