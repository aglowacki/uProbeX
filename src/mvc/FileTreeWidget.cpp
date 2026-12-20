/*-----------------------------------------------------------------------------
 * Copyright (c) 2012, UChicago Argonne, LLC
 * See LICENSE file.
 *---------------------------------------------------------------------------*/

#include <mvc/FileTreeWidget.h>

#include <QApplication>
#include <QHeaderView>
#include <QStyle>
#include <QVBoxLayout>
#include <preferences/Preferences.h>

//---------------------------------------------------------------------------

static const char* STR_ICON_UNLOADED = ":/images/circle_gray.png";
static const char* STR_ICON_LOADED = ":/images/circle_green.png";
static const char* STR_ICON_FAILED = ":/images/circle_red.png";

//---------------------------------------------------------------------------

bool FileTreeItem::operator<(const QTreeWidgetItem& other) const
{
    const FileTreeItem* rhs = dynamic_cast<const FileTreeItem*>(&other);
    if (rhs == nullptr)
    {
        return QTreeWidgetItem::operator<(other);
    }

    // Qt sorts descending by calling this with the operands swapped, so the
    // orderings that must not flip have to undo that themselves.
    const bool descending = (treeWidget() != nullptr
                             && treeWidget()->header()->sortIndicatorOrder() == Qt::DescendingOrder);

    if (kind == GROUP || rhs->kind == GROUP)
    {
        return descending ? (order > rhs->order) : (order < rhs->order);
    }

    if (kind != rhs->kind)
    {
        const bool dir_first = (kind == DIR);
        return descending ? !dir_first : dir_first;
    }

    const int column = (treeWidget() != nullptr) ? treeWidget()->sortColumn() : 0;
    switch (column)
    {
    case 1:
        return size_val < rhs->size_val;
    case 2:
        return roi_num < rhs->roi_num;
    default:
        break;
    }
    return text(0).compare(rhs->text(0), Qt::CaseInsensitive) < 0;
}

//---------------------------------------------------------------------------

FileTreeWidget::FileTreeWidget(QWidget* parent) : FileBrowserWidget(parent)
{
    _current_group = FILE_GROUP::ANALYZED;
    _name_column_user_sized = false;
    _autosizing_name_column = false;
    _other_root_valid = false;
    _other_ignored_dirs << "img.dat" << "mda" << "vlm";

    _group_names[static_cast<int>(FILE_GROUP::ANALYZED)] = "Analyzed Data";
    _group_names[static_cast<int>(FILE_GROUP::RAW)] = "Raw Data";
    _group_names[static_cast<int>(FILE_GROUP::VLM)] = "Light Microscope";
    _group_names[static_cast<int>(FILE_GROUP::OTHER)] = "Other";

    _filterHelpMenu = new QMenu("Help", this);

    _contextMenu = new QMenu(("Context menu"), this);
    _action_load = _contextMenu->addAction("Load");
    connect(_action_load, &QAction::triggered, this, &FileTreeWidget::onLoadFile);
    _action_unload = _contextMenu->addAction("UnLoad");
    connect(_action_unload, &QAction::triggered, this, &FileTreeWidget::onUnloadFile);
    _action_refresh = _contextMenu->addAction("Refresh");
    connect(_action_refresh, &QAction::triggered, this, &FileTreeWidget::onRefreshGroup);

    QString size_header = "Size ";
    switch (Preferences::inst()->getValue(STR_PRF_FILE_SIZE).toInt())
    {
    case 1:
        size_header += "(Kb)";
        break;
    case 2:
        size_header += "(Mb)";
        break;
    case 3:
        size_header += "(Gb)";
        break;
    default:
        break;
    }

    _tree = new QTreeWidget();
    _tree->setColumnCount(3);
    _tree->setHeaderLabels(QStringList() << "Name" << size_header << "# ROI's");
    _tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    _tree->setContextMenuPolicy(Qt::CustomContextMenu);
    _tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    _tree->setSelectionBehavior(QAbstractItemView::SelectRows);
    _tree->setUniformRowHeights(true);
    _tree->setExpandsOnDoubleClick(false);
    // Interactive, not Stretch: Stretch pins the name column to whatever is
    // left over and refuses to be dragged, so a long name in a nested "Other"
    // directory had nowhere to go. _autosize_name_column() keeps it wide
    // enough instead, and the horizontal scroll bar takes care of the rest.
    _tree->header()->setSectionResizeMode(0, QHeaderView::Interactive);
    _tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    _tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    _tree->header()->setMinimumSectionSize(40);
    _tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    _tree->setSortingEnabled(true);
    _tree->sortByColumn(0, Qt::AscendingOrder);

    const QIcon group_icon = QApplication::style()->standardIcon(QStyle::SP_DirOpenIcon);
    for (int i = 0; i < FILE_GROUP_COUNT; i++)
    {
        FileTreeItem* item = new FileTreeItem(FileTreeItem::GROUP);
        item->group = static_cast<FILE_GROUP>(i);
        item->order = i;
        item->setText(0, _group_names[i]);
        item->setIcon(0, group_icon);
        QFont f = item->font(0);
        f.setBold(true);
        item->setFont(0, f);
        _group_items[i] = item;
        _tree->addTopLevelItem(item);
        item->setExpanded(true);
    }

    connect(_tree, &QTreeWidget::itemDoubleClicked, this, &FileTreeWidget::onDoubleClickElement);
    connect(_tree, &QTreeWidget::itemExpanded, this, &FileTreeWidget::onItemExpanded);
    connect(_tree, &QTreeWidget::itemCollapsed, this, &FileTreeWidget::onItemCollapsed);
    connect(_tree->header(), &QHeaderView::sectionResized, this, &FileTreeWidget::onSectionResized);
    connect(_tree, &QTreeWidget::currentItemChanged, this, &FileTreeWidget::onCurrentItemChanged);
    connect(_tree, &QTreeWidget::customContextMenuRequested, this, &FileTreeWidget::ShowContextMenu);

    _filter_line = new QLineEdit();
    connect(_filter_line, &QLineEdit::returnPressed, this, &FileTreeWidget::onUpdateFilter);

    _filter_suggest_btn = new QPushButton();
    _filter_suggest_btn->setIcon(QIcon(":/images/question.png"));
    _filter_suggest_btn->setIconSize(QSize(15, 15));
    connect(_filter_suggest_btn, &QPushButton::released, this, &FileTreeWidget::filterBtnClicked);

    QHBoxLayout* hlayout1 = new QHBoxLayout();
    hlayout1->addWidget(new QLabel("Filter"));
    hlayout1->addWidget(_filter_line);
    hlayout1->addWidget(_filter_suggest_btn);

    const bool rad_opt = Preferences::inst()->getValue(STR_PREF_RADIO_LOAD_SELECTED_OPTION).toBool();

    // "All visible" is scoped to the selected group: a load batch is one model
    // type, and loading every analyzed, raw and microscope file in the
    // workspace at once is not what the three tabs this replaced ever did.
    _radio_all_files = new QRadioButton("All Visible In Group");
    _radio_all_files->setToolTip("Act on every file visible under the selected group");
    _radio_all_files->setChecked(!rad_opt);
    _radio_all_files->setAutoExclusive(true);
    connect(_radio_all_files, &QAbstractButton::toggled, this, &FileTreeWidget::onRadioAllChanged);
    _radio_selected_files = new QRadioButton("Selected Files");
    _radio_selected_files->setChecked(rad_opt);
    _radio_selected_files->setAutoExclusive(true);
    connect(_radio_selected_files, &QAbstractButton::toggled, this, &FileTreeWidget::onRadioSelectChanged);
    QHBoxLayout* hbox_radios = new QHBoxLayout();
    hbox_radios->addWidget(_radio_all_files);
    hbox_radios->addWidget(_radio_selected_files);

    _load_all_btn = new QPushButton("Load");
    connect(_load_all_btn, &QPushButton::released, this, &FileTreeWidget::load_all_visible);
    _unload_all_btn = new QPushButton("Unload");
    connect(_unload_all_btn, &QPushButton::released, this, &FileTreeWidget::unload_all_visible);

    QHBoxLayout* hlayout2 = new QHBoxLayout();
    hlayout2->addWidget(_load_all_btn);
    hlayout2->addWidget(_unload_all_btn);

    _custom_btn_box = new QVBoxLayout();

    QVBoxLayout* vlayout = new QVBoxLayout();
    vlayout->addItem(hlayout1);
    vlayout->addItem(hbox_radios);
    vlayout->addItem(hlayout2);
    vlayout->addItem(_custom_btn_box);
    vlayout->addWidget(_tree);
    vlayout->setSpacing(0);
    vlayout->setContentsMargins(0, 0, 0, 0);
    setLayout(vlayout);

    _update_group_labels();
    _update_current_group(FILE_GROUP::ANALYZED);
}

//---------------------------------------------------------------------------

double FileTreeWidget::_size_divisor()
{
    switch (Preferences::inst()->getValue(STR_PRF_FILE_SIZE).toInt())
    {
    case 1:
        return 1024.0;
    case 2:
        return 1024.0 * 1024.0;
    case 3:
        return 1024.0 * 1024.0 * 1024.0;
    default:
        break;
    }
    return 1.0;
}

//---------------------------------------------------------------------------

void FileTreeWidget::_set_size(FileTreeItem* item, double raw_bytes)
{
    item->size_val = raw_bytes / _size_divisor();
    item->setText(1, QString::number(item->size_val, 'f', 2));
}

//---------------------------------------------------------------------------

void FileTreeWidget::_apply_status(FileTreeItem* item, File_Loaded_Status status)
{
    item->status = status;
    switch (status)
    {
    case LOADED:
        item->setIcon(0, QIcon(STR_ICON_LOADED));
        break;
    case FAILED_LOADING:
        item->setIcon(0, QIcon(STR_ICON_FAILED));
        break;
    case UNLOADED:
    default:
        item->setIcon(0, QIcon(STR_ICON_UNLOADED));
        break;
    }
}

//---------------------------------------------------------------------------

FileTreeItem* FileTreeWidget::_make_file_item(FILE_GROUP group, const QString& key, const QFileInfo& info, const QString& display)
{
    FileTreeItem* item = new FileTreeItem(FileTreeItem::FILE);
    item->group = group;
    item->key = key;
    item->info = info;
    item->setText(0, display);
    item->setToolTip(0, info.absoluteFilePath());
    _set_size(item, static_cast<double>(info.size()));
    _apply_status(item, UNLOADED);
    return item;
}

//---------------------------------------------------------------------------

void FileTreeWidget::_clear_group(FILE_GROUP group)
{
    FileTreeItem* root = _group_item(group);
    QList<QTreeWidgetItem*> kids = root->takeChildren();
    qDeleteAll(kids);
}

//---------------------------------------------------------------------------

void FileTreeWidget::set_file_list(FILE_GROUP group, const std::map<QString, QFileInfo>& fileinfo_list)
{
    if (group == FILE_GROUP::OTHER)
    {
        return;
    }

    // Bulk insert with sorting off: every append re-sorts the branch otherwise,
    // and a workspace can hold thousands of files.
    const bool was_sorting = _tree->isSortingEnabled();
    _tree->setSortingEnabled(false);

    _clear_group(group);
    FileTreeItem* root = _group_item(group);
    for (const auto& itr : fileinfo_list)
    {
        root->addChild(_make_file_item(group, itr.first, itr.second, itr.first));
    }

    _tree->setSortingEnabled(was_sorting);
    _apply_filter();
}

//---------------------------------------------------------------------------

File_Loaded_Status FileTreeWidget::file_status(FILE_GROUP group, const QString& key) const
{
    const FileTreeItem* item = _find_file_item(group, key);
    if (item == nullptr)
    {
        return UNLOADED;
    }
    return item->status;
}

//---------------------------------------------------------------------------

FileTreeItem* FileTreeWidget::_find_file_item(FILE_GROUP group, const QString& key) const
{
    QList<FileTreeItem*> stack;
    stack.append(_group_item(group));
    while (false == stack.isEmpty())
    {
        FileTreeItem* cur = stack.takeLast();
        for (int i = 0; i < cur->childCount(); i++)
        {
            FileTreeItem* child = static_cast<FileTreeItem*>(cur->child(i));
            if (child->kind == FileTreeItem::FILE && child->key == key)
            {
                return child;
            }
            if (child->kind == FileTreeItem::DIR)
            {
                stack.append(child);
            }
        }
    }
    return nullptr;
}

//---------------------------------------------------------------------------

// The analyzed and raw branches are flat lists of scanned files, and they are
// the only two the ROI counts ever applied to - the light microscope tab's
// call was commented out, and a stray file under "Other" has no ROI's.
static const FILE_GROUP ROI_GROUPS[2] = { FILE_GROUP::ANALYZED, FILE_GROUP::RAW };

void FileTreeWidget::set_roi_num_list(const std::map<QString, int>& roi_num_map)
{
    for (const FILE_GROUP g : ROI_GROUPS)
    {
        FileTreeItem* root = _group_item(g);
        for (int i = 0; i < root->childCount(); i++)
        {
            FileTreeItem* item = static_cast<FileTreeItem*>(root->child(i));
            if (item->kind != FileTreeItem::FILE)
            {
                continue;
            }
            item->roi_num = 0;
            const QStringList sl = item->text(0).split('.');
            if (sl.size() > 0 && roi_num_map.count(sl[0]) > 0)
            {
                item->roi_num = roi_num_map.at(sl[0]);
            }
            item->setText(2, QString::number(item->roi_num));
        }
    }
}

//---------------------------------------------------------------------------

void FileTreeWidget::set_roi_num(QString name, int val)
{
    const QStringList s0 = name.split('.');
    if (s0.size() == 0)
    {
        return;
    }

    for (const FILE_GROUP g : ROI_GROUPS)
    {
        FileTreeItem* root = _group_item(g);
        for (int i = 0; i < root->childCount(); i++)
        {
            FileTreeItem* item = static_cast<FileTreeItem*>(root->child(i));
            if (item->kind != FileTreeItem::FILE)
            {
                continue;
            }
            const QStringList sl = item->text(0).split('.');
            if (sl.size() > 0 && sl[0] == s0[0])
            {
                item->roi_num = val;
                item->setText(2, QString::number(val));
            }
        }
    }
}

//---------------------------------------------------------------------------

void FileTreeWidget::unload_all()
{
    const bool was_sorting = _tree->isSortingEnabled();
    _tree->setSortingEnabled(false);
    for (int g = 0; g < FILE_GROUP_COUNT; g++)
    {
        _clear_group(static_cast<FILE_GROUP>(g));
    }
    _other_info.clear();
    _other_root_valid = false;
    _tree->setSortingEnabled(was_sorting);
    _update_group_labels();
    _autosize_name_column();
}

//---------------------------------------------------------------------------

void FileTreeWidget::loaded_file_status_changed(FILE_GROUP group, File_Loaded_Status status, const QString& name)
{
    FileTreeItem* item = _find_file_item(group, name);
    if (item != nullptr)
    {
        _apply_status(item, status);
    }
}

//---------------------------------------------------------------------------

void FileTreeWidget::loaded_file_status_changed_all(FILE_GROUP group, File_Loaded_Status status)
{
    QList<FileTreeItem*> stack;
    stack.append(_group_item(group));
    while (false == stack.isEmpty())
    {
        FileTreeItem* cur = stack.takeLast();
        for (int i = 0; i < cur->childCount(); i++)
        {
            FileTreeItem* child = static_cast<FileTreeItem*>(cur->child(i));
            if (child->kind == FileTreeItem::FILE)
            {
                _apply_status(child, status);
            }
            else if (child->kind == FileTreeItem::DIR)
            {
                stack.append(child);
            }
        }
    }
}

//---------------------------------------------------------------------------
// "Other" branch
//---------------------------------------------------------------------------

QSet<QString> FileTreeWidget::_claimed_keys() const
{
    QSet<QString> claimed;
    const FILE_GROUP scanned[3] = { FILE_GROUP::ANALYZED, FILE_GROUP::RAW, FILE_GROUP::VLM };
    for (const FILE_GROUP g : scanned)
    {
        FileTreeItem* root = _group_item(g);
        for (int i = 0; i < root->childCount(); i++)
        {
            FileTreeItem* item = static_cast<FileTreeItem*>(root->child(i));
            // The sub directory scan keys with the platform separator; the
            // "Other" keys are always built with '/'.
            QString key = item->key;
            key.replace('\\', '/');
            claimed.insert(key);
        }
    }
    return claimed;
}

//---------------------------------------------------------------------------

void FileTreeWidget::set_other_root(const QDir& dir)
{
    _other_root = dir;
    _other_root_valid = dir.exists();
    _populate_other_top();
}

//---------------------------------------------------------------------------

void FileTreeWidget::clear_other()
{
    _clear_group(FILE_GROUP::OTHER);
    _other_info.clear();
    // Drop the directory too, not just the rows. The workspace this branch was
    // read from is going away, and a Refresh before the next set_other_root()
    // would otherwise re-read the old one.
    _other_root_valid = false;
    _update_group_labels();
    _autosize_name_column();
}

//---------------------------------------------------------------------------

QFileInfo FileTreeWidget::other_file_info(const QString& key) const
{
    const auto itr = _other_info.find(key);
    if (itr != _other_info.end())
    {
        return itr->second;
    }
    return QFileInfo();
}

//---------------------------------------------------------------------------

void FileTreeWidget::_add_other_entry(FileTreeItem* parent, const QFileInfo& info, const QSet<QString>& claimed)
{
    QString key = _other_root.relativeFilePath(info.absoluteFilePath());
    key.replace('\\', '/');

    if (info.isDir())
    {
        FileTreeItem* item = new FileTreeItem(FileTreeItem::DIR);
        item->group = FILE_GROUP::OTHER;
        item->key = key;
        item->info = info;
        item->setText(0, info.fileName());
        item->setToolTip(0, info.absoluteFilePath());
        item->setIcon(0, QApplication::style()->standardIcon(QStyle::SP_DirIcon));
        parent->addChild(item);
        // Read on expand: a workspace can sit on a share with deep output
        // trees, and walking all of it up front is what makes that hurt.
        FileTreeItem* placeholder = new FileTreeItem(FileTreeItem::PLACEHOLDER);
        placeholder->group = FILE_GROUP::OTHER;
        placeholder->setText(0, "...");
        placeholder->setFlags(Qt::NoItemFlags);
        item->addChild(placeholder);
        return;
    }

    if (claimed.contains(key))
    {
        return;
    }

    FileTreeItem* item = _make_file_item(FILE_GROUP::OTHER, key, info, info.fileName());
    parent->addChild(item);
    _other_info[key] = info;
}

//---------------------------------------------------------------------------

void FileTreeWidget::_populate_other_top()
{
    _clear_group(FILE_GROUP::OTHER);
    _other_info.clear();

    if (false == _other_root_valid)
    {
        _update_group_labels();
        return;
    }

    const QSet<QString> claimed = _claimed_keys();
    FileTreeItem* root = _group_item(FILE_GROUP::OTHER);

    const bool was_sorting = _tree->isSortingEnabled();
    _tree->setSortingEnabled(false);

    QDir dir(_other_root);
    const QFileInfoList list = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo& info : list)
    {
        if (info.isDir())
        {
            bool ignored = false;
            for (const QString& name : _other_ignored_dirs)
            {
                if (0 == info.fileName().compare(name, Qt::CaseInsensitive))
                {
                    ignored = true;
                    break;
                }
            }
            if (ignored)
            {
                continue;
            }
        }
        _add_other_entry(root, info, claimed);
    }

    _tree->setSortingEnabled(was_sorting);
    _apply_filter();
}

//---------------------------------------------------------------------------

void FileTreeWidget::_populate_dir(FileTreeItem* dir_item)
{
    if (dir_item->populated)
    {
        return;
    }
    dir_item->populated = true;

    QList<QTreeWidgetItem*> kids = dir_item->takeChildren();
    qDeleteAll(kids);

    const QSet<QString> claimed = _claimed_keys();

    // Sorting stays on: with the tree sorted, each addChild() places itself
    // among that directory's own children, which is far cheaper than toggling
    // sorting off and back on and re-sorting every branch in the tree.
    QDir dir(dir_item->info.absoluteFilePath());
    const QFileInfoList list = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo& info : list)
    {
        _add_other_entry(dir_item, info, claimed);
    }

    bool active = false;
    const QRegularExpression re = _filter_regex(active);
    if (active)
    {
        // This directory counted as visible only because nobody had read it
        // yet. Now that it has children, whether it - and everything above it
        // - still belongs on screen has to be settled from the top.
        _apply_filter();
        return;
    }

    // No filter, so only the rows that just appeared can change. This runs
    // from the itemExpanded handler, which a big workspace makes a hot path.
    _filter_item(dir_item, false, re);
    _update_group_labels();
    _autosize_name_column();
}

//---------------------------------------------------------------------------

void FileTreeWidget::onItemExpanded(QTreeWidgetItem* item)
{
    FileTreeItem* fitem = dynamic_cast<FileTreeItem*>(item);
    if (fitem != nullptr && fitem->kind == FileTreeItem::DIR)
    {
        _populate_dir(fitem);
    }
    // Rows that were not measured before are on show now, and they sit one
    // indent deeper than their parent.
    _autosize_name_column();
}

//---------------------------------------------------------------------------

void FileTreeWidget::onItemCollapsed(QTreeWidgetItem* item)
{
    Q_UNUSED(item);
    _autosize_name_column();
}

//---------------------------------------------------------------------------

void FileTreeWidget::onSectionResized(int index, int old_size, int new_size)
{
    Q_UNUSED(old_size);
    Q_UNUSED(new_size);

    if (index == 0 && false == _autosizing_name_column)
    {
        // Dragged by hand. Stop re-sizing it out from under them on every
        // expand; double clicking the header divider still fits it again.
        _name_column_user_sized = true;
    }
}

//---------------------------------------------------------------------------

void FileTreeWidget::_autosize_name_column()
{
    if (_name_column_user_sized)
    {
        return;
    }

    _autosizing_name_column = true;
    // Measures the expanded rows, indentation included, so the name stays
    // readable however deep into "Other" the user has gone.
    _tree->resizeColumnToContents(0);
    _autosizing_name_column = false;
}

//---------------------------------------------------------------------------
// Filtering
//---------------------------------------------------------------------------

void FileTreeWidget::onUpdateFilter()
{
    _apply_filter();
}

//---------------------------------------------------------------------------

void FileTreeWidget::filterTextChanged(const QString& filter_text)
{
    _filter_line->setText(filter_text);
    _apply_filter();
}

//---------------------------------------------------------------------------

QRegularExpression FileTreeWidget::_filter_regex(bool& active) const
{
    const QString filter_text = _filter_line->text();
    active = (filter_text.length() > 0);
    if (false == active)
    {
        return QRegularExpression();
    }

    QString filter_t = filter_text;
    // if not strict then prepend and append '*'
    if (false == Preferences::inst()->getValue(STR_PRF_STRICT_REGEX).toBool())
    {
        filter_t.prepend('*');
        filter_t.append('*');
    }
    return QRegularExpression(QRegularExpression::wildcardToRegularExpression(filter_t));
}

//---------------------------------------------------------------------------

void FileTreeWidget::_apply_filter()
{
    bool active = false;
    const QRegularExpression re = _filter_regex(active);

    for (int g = 0; g < FILE_GROUP_COUNT; g++)
    {
        _filter_item(_group_items[g], active, re);
    }

    _update_group_labels();
    _autosize_name_column();
}

//---------------------------------------------------------------------------

bool FileTreeWidget::_filter_item(FileTreeItem* item, bool active, const QRegularExpression& re)
{
    bool any_visible = false;
    for (int i = 0; i < item->childCount(); i++)
    {
        FileTreeItem* child = static_cast<FileTreeItem*>(item->child(i));
        switch (child->kind)
        {
        case FileTreeItem::PLACEHOLDER:
            // Nothing to match a filter against, and it is only a spinner for
            // the disclosure triangle, so it goes away while one is active.
            child->setHidden(active);
            break;
        case FileTreeItem::DIR:
        {
            const bool sub_visible = _filter_item(child, active, re);
            // A directory nobody has expanded yet has not been read, so there
            // is nothing to match against; leave it open to be explored.
            const bool visible = (false == active) || sub_visible || (false == child->populated);
            child->setHidden(false == visible);
            any_visible = any_visible || visible;
            break;
        }
        case FileTreeItem::FILE:
        {
            const bool visible = (false == active) || re.match(child->text(0)).hasMatch();
            child->setHidden(false == visible);
            any_visible = any_visible || visible;
            break;
        }
        default:
            break;
        }
    }
    return any_visible;
}

//---------------------------------------------------------------------------

int FileTreeWidget::_count_visible_files(const FileTreeItem* item) const
{
    int count = 0;
    for (int i = 0; i < item->childCount(); i++)
    {
        const FileTreeItem* child = static_cast<const FileTreeItem*>(item->child(i));
        if (child->isHidden())
        {
            continue;
        }
        if (child->kind == FileTreeItem::FILE)
        {
            count++;
        }
        else if (child->kind == FileTreeItem::DIR)
        {
            count += _count_visible_files(child);
        }
    }
    return count;
}

//---------------------------------------------------------------------------

void FileTreeWidget::_update_group_labels()
{
    for (int g = 0; g < FILE_GROUP_COUNT; g++)
    {
        const int count = _count_visible_files(_group_items[g]);
        _group_items[g]->setText(0, QString("%1 (%2)").arg(_group_names[g]).arg(count));
    }
}

//---------------------------------------------------------------------------

void FileTreeWidget::filterBtnClicked()
{
    QAction* result = _filterHelpMenu->exec(QCursor::pos());
    if (result != nullptr)
    {
        result->trigger();
    }
}

//---------------------------------------------------------------------------
// Selection and the per group action area
//---------------------------------------------------------------------------

FILE_GROUP FileTreeWidget::_group_of(const QTreeWidgetItem* item, bool* ok) const
{
    if (ok != nullptr)
    {
        *ok = false;
    }
    const FileTreeItem* fitem = dynamic_cast<const FileTreeItem*>(item);
    if (fitem == nullptr)
    {
        return FILE_GROUP::ANALYZED;
    }
    if (ok != nullptr)
    {
        *ok = true;
    }
    return fitem->group;
}

//---------------------------------------------------------------------------

void FileTreeWidget::_update_current_group(FILE_GROUP group)
{
    _current_group = group;

    for (int g = 0; g < FILE_GROUP_COUNT; g++)
    {
        const bool mine = (g == static_cast<int>(group));
        for (QWidget* row : _custom_button_rows[g])
        {
            row->setVisible(mine);
        }
        for (QAction* act : _custom_actions[g])
        {
            act->setVisible(mine);
        }
    }
}

//---------------------------------------------------------------------------

void FileTreeWidget::onCurrentItemChanged(QTreeWidgetItem* current, QTreeWidgetItem* previous)
{
    Q_UNUSED(previous);

    bool ok = false;
    const FILE_GROUP group = _group_of(current, &ok);
    if (ok && group != _current_group)
    {
        _update_current_group(group);
    }

    const FileTreeItem* fitem = dynamic_cast<const FileTreeItem*>(current);
    if (fitem != nullptr && fitem->kind == FileTreeItem::FILE)
    {
        emit selectNewRow(fitem->key);
    }
}

//---------------------------------------------------------------------------

void FileTreeWidget::ShowContextMenu(const QPoint& pos)
{
    _contextMenu->exec(_tree->viewport()->mapToGlobal(pos));
}

//---------------------------------------------------------------------------

void FileTreeWidget::onDoubleClickElement(QTreeWidgetItem* item, int column)
{
    Q_UNUSED(column);

    FileTreeItem* fitem = dynamic_cast<FileTreeItem*>(item);
    if (fitem == nullptr)
    {
        return;
    }

    if (fitem->kind == FileTreeItem::DIR || fitem->kind == FileTreeItem::GROUP)
    {
        fitem->setExpanded(false == fitem->isExpanded());
        return;
    }

    if (fitem->kind == FileTreeItem::FILE && _load_all_btn->isEnabled())
    {
        emit loadList(QStringList() << fitem->key, fitem->group);
    }
}

//---------------------------------------------------------------------------

void FileTreeWidget::_collect_visible(const FileTreeItem* item, QStringList* sl) const
{
    for (int i = 0; i < item->childCount(); i++)
    {
        const FileTreeItem* child = static_cast<const FileTreeItem*>(item->child(i));
        if (child->isHidden())
        {
            continue;
        }
        if (child->kind == FileTreeItem::FILE)
        {
            sl->append(child->key);
        }
        else if (child->kind == FileTreeItem::DIR)
        {
            _collect_visible(child, sl);
        }
    }
}

//---------------------------------------------------------------------------

void FileTreeWidget::_gen_visible_list(FILE_GROUP group, QStringList* sl) const
{
    _collect_visible(_group_item(group), sl);
}

//---------------------------------------------------------------------------

void FileTreeWidget::_gen_selected_list(QStringList* sl) const
{
    const QList<QTreeWidgetItem*> selected = _tree->selectedItems();
    for (QTreeWidgetItem* item : selected)
    {
        const FileTreeItem* fitem = dynamic_cast<const FileTreeItem*>(item);
        if (fitem != nullptr
            && fitem->kind == FileTreeItem::FILE
            && fitem->group == _current_group
            && false == fitem->isHidden())
        {
            sl->append(fitem->key);
        }
    }
}

//---------------------------------------------------------------------------

void FileTreeWidget::onLoadFile()
{
    QStringList sl;
    _gen_selected_list(&sl);
    emit loadList(sl, _current_group);
}

//---------------------------------------------------------------------------

void FileTreeWidget::onUnloadFile()
{
    QStringList sl;
    _gen_selected_list(&sl);
    emit unloadList(sl, _current_group);
}

//---------------------------------------------------------------------------

void FileTreeWidget::load_all_visible()
{
    QStringList sl;
    if (_radio_all_files->isChecked())
    {
        _gen_visible_list(_current_group, &sl);
    }
    else
    {
        _gen_selected_list(&sl);
    }
    emit loadList(sl, _current_group);
}

//---------------------------------------------------------------------------

void FileTreeWidget::unload_all_visible()
{
    QStringList sl;
    if (_radio_all_files->isChecked())
    {
        _gen_visible_list(_current_group, &sl);
    }
    else
    {
        _gen_selected_list(&sl);
    }
    emit unloadList(sl, _current_group);
}

//---------------------------------------------------------------------------

void FileTreeWidget::onRefreshGroup()
{
    if (_current_group == FILE_GROUP::OTHER)
    {
        _populate_other_top();
        return;
    }
    emit refreshGroup(_current_group);
}

//---------------------------------------------------------------------------

void FileTreeWidget::onRadioAllChanged(bool val)
{
    Preferences::inst()->setValue(STR_PREF_RADIO_LOAD_SELECTED_OPTION, !val);
}

//---------------------------------------------------------------------------

void FileTreeWidget::onRadioSelectChanged(bool val)
{
    Preferences::inst()->setValue(STR_PREF_RADIO_LOAD_SELECTED_OPTION, val);
}

//---------------------------------------------------------------------------

void FileTreeWidget::addCustomContext(FILE_GROUP group, QString label)
{
    QAction* action = _contextMenu->addAction(label);
    action->setVisible(group == _current_group);
    _custom_actions[static_cast<int>(group)].append(action);
    connect(action, &QAction::triggered, this, &FileTreeWidget::onCustomContext);
}

//---------------------------------------------------------------------------

void FileTreeWidget::addCustomButtonRow(FILE_GROUP group, QString label)
{
    const int g = static_cast<int>(group);
    QWidget* row = new QWidget(this);
    QHBoxLayout* hbox = new QHBoxLayout(row);
    hbox->setContentsMargins(0, 0, 0, 0);
    QPushButton* btn = new QPushButton(label, row);
    hbox->addWidget(btn);
    row->setVisible(group == _current_group);
    _custom_btn_box->addWidget(row);
    _custom_button_rows[g].append(row);
    _custom_buttons[g].append(btn);
    connect(btn, &QPushButton::pressed, this, &FileTreeWidget::onCustomButton);
}

//---------------------------------------------------------------------------

void FileTreeWidget::addCustomButtonRow(FILE_GROUP group, QString label, QString label2)
{
    const int g = static_cast<int>(group);
    QWidget* row = new QWidget(this);
    QHBoxLayout* hbox = new QHBoxLayout(row);
    hbox->setContentsMargins(0, 0, 0, 0);
    QPushButton* btn = new QPushButton(label, row);
    QPushButton* btn2 = new QPushButton(label2, row);
    hbox->addWidget(btn);
    hbox->addWidget(btn2);
    row->setVisible(group == _current_group);
    _custom_btn_box->addWidget(row);
    _custom_button_rows[g].append(row);
    _custom_buttons[g].append(btn);
    _custom_buttons[g].append(btn2);
    connect(btn, &QPushButton::pressed, this, &FileTreeWidget::onCustomButton);
    connect(btn2, &QPushButton::pressed, this, &FileTreeWidget::onCustomButton);
}

//---------------------------------------------------------------------------

void FileTreeWidget::onCustomContext()
{
    QAction* act = qobject_cast<QAction*>(sender());
    if (act == nullptr)
    {
        return;
    }

    QStringList sl;
    _gen_selected_list(&sl);
    emit customContext(act->text(), sl, _current_group);
}

//---------------------------------------------------------------------------

void FileTreeWidget::onCustomButton()
{
    QPushButton* btn = qobject_cast<QPushButton*>(sender());
    if (btn == nullptr)
    {
        return;
    }

    QStringList sl;
    if (_radio_all_files->isChecked())
    {
        _gen_visible_list(_current_group, &sl);
    }
    else
    {
        _gen_selected_list(&sl);
    }
    emit customButton(btn->text(), sl, _current_group);
}

//---------------------------------------------------------------------------

void FileTreeWidget::setActionsAndButtonsEnabled(bool val)
{
    _load_all_btn->setEnabled(val);
    _unload_all_btn->setEnabled(val);
    _tree->setEnabled(val);
    _action_load->setEnabled(val);
    _action_unload->setEnabled(val);
    _action_refresh->setEnabled(val);
    for (int g = 0; g < FILE_GROUP_COUNT; g++)
    {
        for (QAction* act : _custom_actions[g])
        {
            act->setEnabled(val);
        }
        for (QPushButton* btn : _custom_buttons[g])
        {
            btn->setEnabled(val);
        }
    }
}

//---------------------------------------------------------------------------
