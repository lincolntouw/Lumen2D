#include "core/widgets/PropertiesPanel.h"

#include "core/Icons.h"

#include "core/Project.h"
#include "core/Theme.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QColorDialog>
#include <QComboBox>
#include <QCompleter>
#include <QDir>
#include <QDirIterator>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QLineEdit>
#include <QMimeData>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QScrollBar>
#include <QSet>
#include <QSpinBox>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace lumen {

namespace {

constexpr int RowRole = Qt::UserRole + 1;

QIcon colorSwatch(const QColor& color)
{
    QPixmap pm(14, 14);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setPen(theme::colors().border);
    p.setBrush(color);
    p.drawRect(0, 0, 13, 13);
    return QIcon(pm);
}

QString extensionList(const QStringList& exts)
{
    QStringList dotted;
    for (const QString& e : exts)
        dotted << "." + e;
    return dotted.isEmpty() ? QStringLiteral("file") : dotted.join(" / ") + " file";
}

// The pick button drawn at the right end of a file-path row.
QRect pickButtonRect(const QRect& cell)
{
    return QRect(cell.right() - 20, cell.center().y() - 9, 18, 18);
}

// Picks the right inline editor for the value column.
class PropertyDelegate : public QStyledItemDelegate
{
public:
    explicit PropertyDelegate(PropertiesPanel* panel) : QStyledItemDelegate(panel), m_panel(panel) {}

    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& idx) const override
    {
        const PropertyRow* row = rowAt(idx);
        if (idx.column() != 1 || !row || row->kind != PropertyRow::Path || !m_panel->pickingEnabled()) {
            QStyledItemDelegate::paint(p, option, idx);
            return;
        }
        QStyleOptionViewItem opt(option);
        opt.rect.setRight(opt.rect.right() - 22);   // leave room for the button
        QStyledItemDelegate::paint(p, opt, idx);

        const QRect button = pickButtonRect(option.rect);
        const bool picking = m_panel->pickingRow() == rowIndexAt(idx);
        const theme::Colors& c = theme::colors();
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if (picking) {
            p->setPen(Qt::NoPen);
            p->setBrush(c.accent);
            p->drawRoundedRect(button, 3, 3);
        } else if (option.state & QStyle::State_MouseOver) {
            p->setPen(Qt::NoPen);
            p->setBrush(c.hover);
            p->drawRoundedRect(button, 3, 3);
        }
        icons::get("crosshair", picking ? QColor(Qt::white) : QColor())
            .paint(p, button.adjusted(2, 2, -2, -2));
        p->restore();
    }

    bool editorEvent(QEvent* event, QAbstractItemModel* model, const QStyleOptionViewItem& option,
                     const QModelIndex& idx) override
    {
        const PropertyRow* row = rowAt(idx);
        if (idx.column() == 1 && row && row->kind == PropertyRow::Path && m_panel->pickingEnabled()) {
            const QEvent::Type t = event->type();
            if (t == QEvent::MouseButtonPress || t == QEvent::MouseButtonRelease || t == QEvent::MouseButtonDblClick) {
                auto* me = static_cast<QMouseEvent*>(event);
                if (pickButtonRect(option.rect).contains(me->position().toPoint())) {
                    if (t == QEvent::MouseButtonRelease && me->button() == Qt::LeftButton)
                        m_panel->togglePick(rowIndexAt(idx));
                    return true;   // don't start editing / selecting
                }
            }
        }
        return QStyledItemDelegate::editorEvent(event, model, option, idx);
    }

    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override
    {
        const PropertyRow* row = rowAt(idx);
        if (idx.column() != 1 || !row)
            return nullptr;
        switch (row->kind) {
        case PropertyRow::Text:
            return QStyledItemDelegate::createEditor(parent, opt, idx);
        case PropertyRow::Path: {
            auto* edit = new QLineEdit(parent);
            auto* completer = new QCompleter(m_panel->projectFiles(row->extensions), edit);
            completer->setCaseSensitivity(Qt::CaseInsensitive);
            completer->setFilterMode(Qt::MatchContains);
            completer->popup()->setObjectName("CompleterPopup");
            edit->setCompleter(completer);
            edit->setPlaceholderText(m_panel->pickingEnabled() ? "Type a path, or pick a file in the Explorer"
                                                               : "A file in the project");
            return edit;
        }
        case PropertyRow::Integer: {
            auto* spin = new QSpinBox(parent);
            spin->setRange(row->min, row->max);
            return spin;
        }
        case PropertyRow::Number: {
            auto* spin = new QDoubleSpinBox(parent);
            spin->setRange(-1e7, 1e7);
            spin->setDecimals(2);
            return spin;
        }
        case PropertyRow::Choice: {
            auto* combo = new QComboBox(parent);
            combo->addItems(row->choices);
            combo->setEditable(row->freeText);
            combo->setMaxVisibleItems(20);
            if (row->freeText) {
                combo->setInsertPolicy(QComboBox::NoInsert);
                combo->completer()->setCompletionMode(QCompleter::PopupCompletion);
                combo->completer()->setFilterMode(Qt::MatchContains);
                combo->completer()->setCaseSensitivity(Qt::CaseInsensitive);
            }
            // Picking an item applies it straight away.
            connect(combo, &QComboBox::activated, combo, [this, combo] {
                auto* self = const_cast<PropertyDelegate*>(this);
                emit self->commitData(combo);
                emit self->closeEditor(combo);
            });
            if (!row->freeText)
                QTimer::singleShot(0, combo, [combo] { combo->showPopup(); });
            return combo;
        }
        default:
            return nullptr;   // Bool = checkbox, Color = dialog on double-click
        }
    }

    void setEditorData(QWidget* editor, const QModelIndex& idx) const override
    {
        if (auto* spin = qobject_cast<QSpinBox*>(editor))
            spin->setValue(idx.data().toInt());
        else if (auto* dspin = qobject_cast<QDoubleSpinBox*>(editor))
            dspin->setValue(idx.data().toDouble());
        else if (auto* combo = qobject_cast<QComboBox*>(editor)) {
            const int i = combo->findText(idx.data().toString(), Qt::MatchFixedString);
            if (i >= 0) combo->setCurrentIndex(i);
            else combo->setCurrentText(idx.data().toString());
        }
        else
            QStyledItemDelegate::setEditorData(editor, idx);
    }

    void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& idx) const override
    {
        if (auto* spin = qobject_cast<QSpinBox*>(editor))
            model->setData(idx, QString::number(spin->value()));
        else if (auto* dspin = qobject_cast<QDoubleSpinBox*>(editor))
            model->setData(idx, QString::number(dspin->value(), 'g', 10));
        else if (auto* combo = qobject_cast<QComboBox*>(editor))
            model->setData(idx, combo->currentText());
        else
            QStyledItemDelegate::setModelData(editor, model, idx);
    }

private:
    const PropertyRow* rowAt(const QModelIndex& idx) const
    {
        auto* tree = qobject_cast<QTreeWidget*>(const_cast<QObject*>(idx.model()->parent()));
        return tree ? m_panel->rowFor(tree->itemFromIndex(idx)) : nullptr;
    }
    int rowIndexAt(const QModelIndex& idx) const
    {
        auto* tree = qobject_cast<QTreeWidget*>(const_cast<QObject*>(idx.model()->parent()));
        return tree ? m_panel->rowIndex(tree->itemFromIndex(idx)) : -1;
    }

    PropertiesPanel* m_panel;
};

} // namespace

PropertiesPanel::PropertiesPanel(QWidget* parent)
    : QWidget(parent)
    , m_header(new QLabel)
    , m_tree(new QTreeWidget)
{
    m_header->setObjectName("PropertiesHeader");   // styled in core/Theme.cpp
    m_header->setTextFormat(Qt::RichText);
    m_header->setWordWrap(true);
    connect(m_header, &QLabel::linkActivated, this, [this](const QString& link) {
        if (link == "cancel-pick")
            endPick(true);
    });

    m_tree->setColumnCount(2);
    m_tree->setHeaderLabels({"Property", "Value"});
    m_tree->setIndentation(10);
    m_tree->setAlternatingRowColors(true);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed
                            | QAbstractItemView::SelectedClicked);
    m_tree->setItemDelegate(new PropertyDelegate(this));
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Interactive);
    m_tree->header()->resizeSection(0, 120);
    m_tree->header()->setStretchLastSection(true);
    m_tree->setMouseTracking(true);              // hover highlight on pick buttons
    m_tree->viewport()->setAcceptDrops(true);    // drop files from the Explorer on path rows
    m_tree->viewport()->installEventFilter(this);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_header);
    layout->addWidget(m_tree);

    connect(m_tree, &QTreeWidget::itemChanged, this, &PropertiesPanel::onItemChanged);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, &PropertiesPanel::onItemDoubleClicked);

    showPath({});
}

const PropertyRow* PropertiesPanel::rowFor(const QTreeWidgetItem* item) const
{
    if (!item)
        return nullptr;
    const QVariant v = item->data(1, RowRole);
    if (!v.isValid())
        return nullptr;
    const int i = v.toInt();
    return (i >= 0 && i < m_rows.size() && m_rows[i].kind != PropertyRow::ReadOnly) ? &m_rows[i] : nullptr;
}

int PropertiesPanel::rowIndex(const QTreeWidgetItem* item) const
{
    const PropertyRow* row = rowFor(item);
    return row ? int(row - m_rows.constData()) : -1;
}

void PropertiesPanel::showPath(const QString& path)
{
    m_custom = nullptr;
    m_path = path;
    if (path.isEmpty()) {
        populate({});
        m_header->setText("Nothing selected");
        return;
    }
    m_header->setText(QStringLiteral("<b>%1</b>").arg(QFileInfo(path).fileName().toHtmlEscaped()));
    populate(m_pathProvider ? m_pathProvider(path, m_project) : QList<PropertyGroup>{});
}

void PropertiesPanel::showCustom(const QString& title, GroupProvider provider)
{
    m_custom = std::move(provider);
    m_customTitle = title;
    m_header->setText(QStringLiteral("<b>%1</b>").arg(title.toHtmlEscaped()));
    populate(m_custom());
}

void PropertiesPanel::refresh()
{
    if (m_custom)
        showCustom(m_customTitle, m_custom);
    else
        showPath(m_path);
}

void PropertiesPanel::updateValues()
{
    if (!m_custom || m_pickIndex >= 0)
        return;
    const QList<PropertyGroup> groups = m_custom();

    // Same rows (names and kinds) in the same groups? Otherwise rebuild.
    QList<QTreeWidgetItem*> items;
    QList<const PropertyRow*> fresh;
    bool same = m_tree->topLevelItemCount() == groups.size();
    for (int g = 0; same && g < groups.size(); ++g) {
        QTreeWidgetItem* groupItem = m_tree->topLevelItem(g);
        same = groupItem->text(0) == groups[g].title && groupItem->childCount() == groups[g].rows.size();
        for (int r = 0; same && r < groups[g].rows.size(); ++r) {
            QTreeWidgetItem* item = groupItem->child(r);
            const PropertyRow& row = groups[g].rows[r];
            const int index = item->data(1, RowRole).toInt();
            same = item->text(0) == row.name && index >= 0 && index < m_rows.size() && m_rows[index].kind == row.kind;
            items << item;
            fresh << &row;
        }
    }
    if (!same) {
        populate(groups);
        return;
    }

    // A value being typed in: its editor has the focus, inside the tree.
    const QWidget* focus = QApplication::focusWidget();
    const QTreeWidgetItem* editing = focus && m_tree->viewport()->isAncestorOf(focus) ? m_tree->currentItem() : nullptr;
    m_populating = true;
    for (int i = 0; i < items.size(); ++i) {
        QTreeWidgetItem* item = items[i];
        const PropertyRow& row = *fresh[i];
        PropertyRow& kept = m_rows[item->data(1, RowRole).toInt()];
        kept.set = row.set;   // setters may capture fresh state
        kept.choices = row.choices;
        if (item == editing || kept.value == row.value)
            continue;
        kept.value = row.value;
        if (row.kind == PropertyRow::Bool) {
            item->setCheckState(1, row.value == "true" ? Qt::Checked : Qt::Unchecked);
        } else {
            item->setText(1, row.value);
            if (row.kind == PropertyRow::Color)
                item->setIcon(1, colorSwatch(QColor(row.value)));
        }
    }
    m_populating = false;
}

void PropertiesPanel::populate(const QList<PropertyGroup>& groups)
{
    // Keep collapsed groups collapsed (and the scroll position) across rebuilds.
    QSet<QString> collapsed;
    for (int g = 0; g < m_tree->topLevelItemCount(); ++g)
        if (!m_tree->topLevelItem(g)->isExpanded())
            collapsed.insert(m_tree->topLevelItem(g)->text(0));
    const int scroll = m_tree->verticalScrollBar()->value();

    if (m_pickIndex >= 0)
        endPick(false);   // the rows are being replaced
    m_populating = true;
    m_tree->clear();
    m_rows.clear();

    const theme::Colors& colors = theme::colors();
    QFont groupFont = m_tree->font();
    groupFont.setBold(true);
    for (const PropertyGroup& group : groups) {
        auto* groupItem = new QTreeWidgetItem(m_tree, {group.title});
        groupItem->setFirstColumnSpanned(true);
        groupItem->setFont(0, groupFont);
        groupItem->setBackground(0, colors.header);
        groupItem->setFlags(Qt::ItemIsEnabled);

        for (const PropertyRow& row : group.rows) {
            const int index = int(m_rows.size());
            m_rows.append(row);
            auto* item = new QTreeWidgetItem(groupItem, {row.name, row.value});
            item->setData(1, RowRole, index);

            Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
            switch (row.kind) {
            case PropertyRow::ReadOnly:
                item->setForeground(1, colors.dimText);
                break;
            case PropertyRow::Text:
            case PropertyRow::Integer:
            case PropertyRow::Number:
                flags |= Qt::ItemIsEditable;
                item->setToolTip(1, "Double-click to edit");
                break;
            case PropertyRow::Choice:
                flags |= Qt::ItemIsEditable;
                item->setToolTip(1, row.freeText ? "Double-click to pick from the list or type a value"
                                                 : "Double-click to pick: " + row.choices.join(", "));
                break;
            case PropertyRow::Path:
                flags |= Qt::ItemIsEditable;
                item->setToolTip(1, QString("A %1 in the project.\nDouble-click to type it, click the target button "
                                            "and then a file in the Explorer, or drag a file here.")
                                        .arg(extensionList(row.extensions)));
                break;
            case PropertyRow::Color:
                item->setIcon(1, colorSwatch(QColor(row.value)));
                item->setToolTip(1, "Double-click to pick a colour");
                break;
            case PropertyRow::Bool:
                flags |= Qt::ItemIsUserCheckable;
                item->setText(1, QString());
                item->setCheckState(1, row.value == "true" ? Qt::Checked : Qt::Unchecked);
                break;
            }
            item->setFlags(flags);
        }
        groupItem->setExpanded(!collapsed.contains(group.title));
    }
    m_tree->verticalScrollBar()->setValue(scroll);
    m_populating = false;
}

void PropertiesPanel::onItemChanged(QTreeWidgetItem* item, int column)
{
    if (m_populating || column != 1)
        return;
    const PropertyRow* row = rowFor(item);
    if (!row)
        return;
    const QString value = row->kind == PropertyRow::Bool
        ? (item->checkState(1) == Qt::Checked ? "true" : "false")
        : item->text(1);
    if (value != row->value)
        commit(*row, value);
}

void PropertiesPanel::onItemDoubleClicked(QTreeWidgetItem* item, int)
{
    const PropertyRow* row = rowFor(item);
    if (!row || row->kind != PropertyRow::Color)
        return;
    const QColor picked = QColorDialog::getColor(QColor(row->value), this, "Pick a colour",
                                                 QColorDialog::ShowAlphaChannel);
    if (!picked.isValid())
        return;
    const QString value = picked.alpha() == 255 ? picked.name() : picked.name(QColor::HexArgb);
    if (value != row->value)
        commit(*row, value);
}

void PropertiesPanel::commit(const PropertyRow& row, const QString& value)
{
    PropertyEditResult result;
    const PropertySetter setter = row.set;   // copy: `row` dies when we refresh
    const QString oldPath = m_path;
    if (!setter(value, result) && !result.error.isEmpty())
        QMessageBox::warning(this, "Properties", result.error);

    if (!result.newPath.isEmpty())
        emit fileRenamed(oldPath, result.newPath);
    if (result.projectChanged)
        emit projectSettingsChanged();

    // Rebuild after the current signal handler returns (we're inside itemChanged).
    if (m_custom) {
        QTimer::singleShot(0, this, [this] { refresh(); });
        return;
    }
    const QString path = result.newPath.isEmpty() ? oldPath : result.newPath;
    QTimer::singleShot(0, this, [this, path] { showPath(path); });
}

// ------------------------------------------------------------ file paths

QStringList PropertiesPanel::projectFiles(const QStringList& extensions) const
{
    QStringList out;
    if (!m_project || m_project->rootDir.isEmpty())
        return out;
    const QDir root(m_project->rootDir);
    QDirIterator it(root.absolutePath(), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString rel = root.relativeFilePath(it.next());
        if (rel.startsWith("builds/") || rel.startsWith('.') || rel.contains("/."))
            continue;   // same items the Explorer hides
        if (extensions.isEmpty() || extensions.contains(QFileInfo(rel).suffix().toLower()))
            out << rel;
    }
    out.sort(Qt::CaseInsensitive);
    return out;
}

QString PropertiesPanel::acceptablePath(const PropertyRow& row, const QString& path, QString* why) const
{
    const QFileInfo info(path);
    if (!info.isFile()) {
        if (why) *why = QString("Pick a %1, not a folder.").arg(extensionList(row.extensions));
        return {};
    }
    if (!row.extensions.isEmpty() && !row.extensions.contains(info.suffix().toLower())) {
        if (why) *why = QString("%1 isn't a %2.").arg(info.fileName(), extensionList(row.extensions));
        return {};
    }
    if (!m_project || m_project->rootDir.isEmpty())
        return QDir::fromNativeSeparators(info.absoluteFilePath());
    const QString rel = QDir(m_project->rootDir).relativeFilePath(info.absoluteFilePath());
    if (rel.startsWith("..")) {
        if (why) *why = "Pick a file inside the project folder.";
        return {};
    }
    return rel;
}

void PropertiesPanel::togglePick(int rowIndex)
{
    if (m_pickIndex == rowIndex || rowIndex < 0 || rowIndex >= m_rows.size()) {
        endPick(true);
        return;
    }
    m_pickIndex = rowIndex;
    qApp->installEventFilter(this);   // Esc cancels, wherever the focus is
    m_header->setText(QString("<b>Picking %1</b>: click a %2 in the Explorer, or drag one here. "
                              "<a href='cancel-pick'>Cancel</a> (Esc)")
                          .arg(m_rows[rowIndex].name.toHtmlEscaped(), extensionList(m_rows[rowIndex].extensions)));
    m_tree->viewport()->update();
}

void PropertiesPanel::endPick(bool refreshView)
{
    if (m_pickIndex < 0)
        return;
    m_pickIndex = -1;
    qApp->removeEventFilter(this);
    if (refreshView)
        refresh();   // restores the header
}

void PropertiesPanel::explorerSelectionChanged(const QString& path)
{
    if (m_pickIndex < 0) {
        showPath(path);
        return;
    }
    if (path.isEmpty())
        return;
    const PropertyRow row = m_rows[m_pickIndex];
    QString why;
    const QString rel = acceptablePath(row, path, &why);
    if (rel.isEmpty()) {
        m_header->setText(QString("<b>Picking %1</b>: <span style='color:%2'>%3</span> "
                                  "<a href='cancel-pick'>Cancel</a> (Esc)")
                              .arg(row.name.toHtmlEscaped(), theme::colors().logWarning.name(), why.toHtmlEscaped()));
        return;
    }
    endPick(false);
    if (rel != row.value)
        commit(row, rel);
    else
        refresh();
}

bool PropertiesPanel::eventFilter(QObject* obj, QEvent* event)
{
    if (m_pickIndex >= 0 && event->type() == QEvent::KeyPress
        && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
        endPick(true);
        return true;
    }

    // Files dragged from the Explorer onto a path row.
    if (obj == m_tree->viewport()
        && (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove || event->type() == QEvent::Drop)) {
        auto* drop = static_cast<QDropEvent*>(event);
        const PropertyRow* row = rowFor(m_tree->itemAt(drop->position().toPoint()));
        QString rel;
        if (row && row->kind == PropertyRow::Path && drop->mimeData()->hasUrls()
            && drop->mimeData()->urls().size() == 1)
            rel = acceptablePath(*row, drop->mimeData()->urls().first().toLocalFile());
        if (rel.isEmpty()) {
            if (event->type() == QEvent::DragEnter)
                drop->acceptProposedAction();   // keep receiving moves; rows decide
            else
                drop->ignore();
            return true;
        }
        drop->setDropAction(Qt::CopyAction);   // never move the file
        drop->accept();
        if (event->type() == QEvent::Drop) {
            const PropertyRow copy = *row;
            endPick(false);
            if (rel != copy.value)
                commit(copy, rel);
        }
        return true;
    }
    return QWidget::eventFilter(obj, event);
}

} // namespace lumen