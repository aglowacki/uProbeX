/*-----------------------------------------------------------------------------
 * Copyright (c) 2012, UChicago Argonne, LLC
 * See LICENSE file.
 *---------------------------------------------------------------------------*/

#ifndef FILE_BROWSER_WIDGET_H
#define FILE_BROWSER_WIDGET_H

//---------------------------------------------------------------------------

#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QStringList>
#include <QWidget>
#include <map>
#include <mvc/FileBrowserTypes.h>

//---------------------------------------------------------------------------

/**
 * @brief What MapsWorkspaceFilesWidget needs of a workspace file browser,
 * so that the single tree (FileTreeWidget) and the classic three tabs
 * (FileTabsWidget) are interchangeable behind one preference.
 *
 * Everything is addressed by FILE_GROUP. The tabs have no OTHER group and
 * ignore anything aimed at it, which is what makes the classic view the
 * behaviour it always was rather than a tree wearing tabs.
 */
class FileBrowserWidget : public QWidget
{

   Q_OBJECT

public:

   FileBrowserWidget(QWidget* parent = nullptr);

   ~FileBrowserWidget() override;

   // Replaces everything under one of the three scanned groups.
   virtual void set_file_list(FILE_GROUP group, const std::map<QString, QFileInfo>& fileinfo_list) = 0;

   // UNLOADED for a row that is not there, so a caller can tell "never
   // opened" and "failed to open" apart from "loaded".
   virtual File_Loaded_Status file_status(FILE_GROUP group, const QString& key) const = 0;

   virtual void loaded_file_status_changed(FILE_GROUP group, File_Loaded_Status status, const QString& key) = 0;

   virtual void loaded_file_status_changed_all(FILE_GROUP group, File_Loaded_Status status) = 0;

   virtual void set_roi_num_list(const std::map<QString, int>& roi_num_map) = 0;

   virtual void set_roi_num(QString name, int val) = 0;

   virtual void unload_all() = 0;

   virtual void appendFilterHelpAction(FILE_GROUP group, QAction* action) = 0;

   virtual void setFilterText(FILE_GROUP group, const QString& text) = 0;

   virtual void addCustomContext(FILE_GROUP group, QString label) = 0;

   virtual void addCustomButtonRow(FILE_GROUP group, QString label) = 0;

   virtual void addCustomButtonRow(FILE_GROUP group, QString label, QString label2) = 0;

   virtual void setActionsAndButtonsEnabled(bool val) = 0;

   // The "Other" branch is the tree's alone; the tabs leave these as they are.
   virtual void set_other_ignored_dirs(const QStringList& names) { Q_UNUSED(names); }

   virtual void set_other_root(const QDir& dir) { Q_UNUSED(dir); }

   virtual void clear_other() {}

   virtual QFileInfo other_file_info(const QString& key) const { Q_UNUSED(key); return QFileInfo(); }

   // True when this browser can show files outside the scanned directories,
   // i.e. when FILE_GROUP::OTHER means anything.
   virtual bool has_other_group() const { return false; }

signals:

   void loadList(QStringList, FILE_GROUP);

   void unloadList(QStringList, FILE_GROUP);

   void customContext(QString, QStringList, FILE_GROUP);

   void customButton(QString, QStringList, FILE_GROUP);

   void refreshGroup(FILE_GROUP);

   void selectNewRow(const QString&);
};

//---------------------------------------------------------------------------

#endif /* FileBrowserWidget_H_ */

//---------------------------------------------------------------------------
