/*-----------------------------------------------------------------------------
 * Copyright (c) 2012, UChicago Argonne, LLC
 * See LICENSE file.
 *---------------------------------------------------------------------------*/

#ifndef FILE_TREE_WIDGET_H
#define FILE_TREE_WIDGET_H

//---------------------------------------------------------------------------

#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QWidget>
#include <map>

//---------------------------------------------------------------------------

enum File_Loaded_Status { UNLOADED, LOADED, FAILED_LOADING };

// The four roots of the tree. The first three mirror the file lists
// MapsWorkspaceModel scans for; OTHER is everything else in the workspace
// directory and is browsed straight off the filesystem.
enum class FILE_GROUP { ANALYZED, RAW, VLM, OTHER };

const int FILE_GROUP_COUNT = 4;

//---------------------------------------------------------------------------

/**
 * @brief One row of the tree. Group roots, directories inside the "Other"
 * branch and files are all the same type; kind says which.
 */
class FileTreeItem : public QTreeWidgetItem
{
public:

    enum Kind { GROUP, DIR, FILE, PLACEHOLDER };

    FileTreeItem(Kind k) : QTreeWidgetItem(), kind(k) {}

    // Keeps the group roots in a fixed order and directories above files no
    // matter which column the user sorts by, and sorts files by the sort
    // column's real value rather than by its displayed string.
    bool operator<(const QTreeWidgetItem& other) const override;

    Kind kind;

    FILE_GROUP group = FILE_GROUP::OTHER;

    // What the owner passes back to MapsWorkspaceModel to open this file. For
    // the three scanned groups it is the key of the model's file list; inside
    // "Other" it is the path relative to the workspace directory.
    QString key;

    QFileInfo info;

    double size_val = 0;

    int roi_num = 0;

    File_Loaded_Status status = UNLOADED;

    // Group roots only: their fixed display order.
    int order = 0;

    // "Other" directories only: false until the children have been read.
    bool populated = false;
};

//---------------------------------------------------------------------------

/**
 * @brief The workspace file browser: one tree with an Analyzed / Raw / Light
 * Microscope / Other root, a single filter over all of them, and a load,
 * unload and per group action area that follows the selection.
 */
class FileTreeWidget : public QWidget
{
    Q_OBJECT

public:

    FileTreeWidget(QWidget* parent = nullptr);

    ~FileTreeWidget() {}

    // Replaces everything under one of the three scanned groups.
    void set_file_list(FILE_GROUP group, const std::map<QString, QFileInfo>& fileinfo_list);

    // UNLOADED for a row that is not there, so a caller can tell "never
    // opened" and "failed to open" apart from "loaded".
    File_Loaded_Status file_status(FILE_GROUP group, const QString& key) const;

    // ROI counts only make sense for the analyzed and raw branches, which is
    // where the two tabs this replaced applied them.
    void set_roi_num_list(const std::map<QString, int>& roi_num_map);

    void set_roi_num(QString name, int val);

    // Empties every group, including "Other".
    void unload_all();

    void appendFilterHelpAction(QAction* action) { _filterHelpMenu->addAction(action); }

    // Registered per group: only the current group's actions and buttons are
    // offered, which is what the three tabs this replaced did.
    void addCustomContext(FILE_GROUP group, QString label);

    void addCustomButtonRow(FILE_GROUP group, QString label);

    void addCustomButtonRow(FILE_GROUP group, QString label, QString label2);

    void setActionsAndButtonsEnabled(bool val);

    // Directories whose contents are already shown under another group, so
    // they are left out of "Other". Compared case insensitively.
    void set_other_ignored_dirs(const QStringList& names) { _other_ignored_dirs = names; }

    // Points the "Other" branch at the workspace directory and reads its top
    // level. Call it once the scanned groups are filled: entries they already
    // list are left out.
    void set_other_root(const QDir& dir);

    void clear_other();

    // The file behind an "Other" key, or a default QFileInfo if the key is not
    // one of ours.
    QFileInfo other_file_info(const QString& key) const;

signals:

    void loadList(QStringList, FILE_GROUP);

    void unloadList(QStringList, FILE_GROUP);

    void customContext(QString, QStringList, FILE_GROUP);

    void customButton(QString, QStringList, FILE_GROUP);

    void refreshGroup(FILE_GROUP);

    void selectNewRow(const QString&);

public slots:

    void loaded_file_status_changed(FILE_GROUP group, File_Loaded_Status status, const QString& name);

    void loaded_file_status_changed_all(FILE_GROUP group, File_Loaded_Status status);

    void filterTextChanged(const QString& filter_text);

    void onUpdateFilter();

    void filterBtnClicked();

    void onDoubleClickElement(QTreeWidgetItem* item, int column);

    void onItemExpanded(QTreeWidgetItem* item);

    void onItemCollapsed(QTreeWidgetItem* item);

    void onSectionResized(int index, int old_size, int new_size);

    void onCurrentItemChanged(QTreeWidgetItem* current, QTreeWidgetItem* previous);

    void ShowContextMenu(const QPoint& pos);

    void onLoadFile();

    void onUnloadFile();

    void load_all_visible();

    void unload_all_visible();

    void onRefreshGroup();

    void onCustomContext();

    void onCustomButton();

    void onRadioAllChanged(bool val);

    void onRadioSelectChanged(bool val);

protected:

    FileTreeItem* _group_item(FILE_GROUP group) const { return _group_items[static_cast<int>(group)]; }

    FileTreeItem* _find_file_item(FILE_GROUP group, const QString& key) const;

    FileTreeItem* _make_file_item(FILE_GROUP group, const QString& key, const QFileInfo& info, const QString& display);

    static void _apply_status(FileTreeItem* item, File_Loaded_Status status);

    static double _size_divisor();

    void _set_size(FileTreeItem* item, double raw_bytes);

    // Visible files under one group, in tree order.
    void _gen_visible_list(FILE_GROUP group, QStringList* sl) const;

    void _collect_visible(const FileTreeItem* item, QStringList* sl) const;

    // The selected files that belong to the current group. Selection cannot
    // cross groups in practice, but a rubber band drag over a collapsed root
    // can pick up rows from two of them, and a load batch is one model type.
    void _gen_selected_list(QStringList* sl) const;

    FILE_GROUP _group_of(const QTreeWidgetItem* item, bool* ok = nullptr) const;

    void _apply_filter();

    // The filter line as a regular expression; active is false when the line
    // is empty, in which case the expression is meaningless.
    QRegularExpression _filter_regex(bool& active) const;

    bool _filter_item(FileTreeItem* item, bool active, const QRegularExpression& re);

    void _update_group_labels();

    // Widens the name column to fit the deepest row currently on show. The
    // indentation grows as the "Other" branch is opened up, so a fixed width
    // column ends up eliding the file names it is there to display.
    void _autosize_name_column();

    int _count_visible_files(const FileTreeItem* item) const;

    void _update_current_group(FILE_GROUP group);

    void _clear_group(FILE_GROUP group);

    void _populate_other_top();

    void _populate_dir(FileTreeItem* dir_item);

    void _add_other_entry(FileTreeItem* parent, const QFileInfo& info, const QSet<QString>& claimed);

    // Keys already shown under the three scanned groups, separators normalized
    // to '/', so the same file is not listed again under "Other".
    QSet<QString> _claimed_keys() const;

    QTreeWidget* _tree;

    FileTreeItem* _group_items[FILE_GROUP_COUNT];

    QString _group_names[FILE_GROUP_COUNT];

    FILE_GROUP _current_group;

    // Once the name column has been dragged by hand, that width is kept and
    // _autosize_name_column() stops overriding it.
    bool _name_column_user_sized;

    // Guards sectionResized() so our own resizes are not mistaken for one.
    bool _autosizing_name_column;

    QDir _other_root;

    bool _other_root_valid;

    QStringList _other_ignored_dirs;

    std::map<QString, QFileInfo> _other_info;

    QVBoxLayout* _custom_btn_box;

    // Per group so only the current group's are shown or enabled.
    QList<QWidget*> _custom_button_rows[FILE_GROUP_COUNT];

    QList<QPushButton*> _custom_buttons[FILE_GROUP_COUNT];

    QList<QAction*> _custom_actions[FILE_GROUP_COUNT];

    QRadioButton* _radio_all_files;

    QRadioButton* _radio_selected_files;

    QMenu* _contextMenu;

    QMenu* _filterHelpMenu;

    QLineEdit* _filter_line;

    QPushButton* _load_all_btn;

    QPushButton* _unload_all_btn;

    QPushButton* _filter_suggest_btn;

    QAction* _action_load;

    QAction* _action_unload;

    QAction* _action_refresh;
};

//---------------------------------------------------------------------------

#endif /* FileTreeWidget_H_ */

//---------------------------------------------------------------------------
