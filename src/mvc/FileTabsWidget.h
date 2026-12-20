/*-----------------------------------------------------------------------------
 * Copyright (c) 2012, UChicago Argonne, LLC
 * See LICENSE file.
 *---------------------------------------------------------------------------*/

#ifndef FILE_TABS_WIDGET_H
#define FILE_TABS_WIDGET_H

//---------------------------------------------------------------------------

#include <QTabWidget>
#include <mvc/FileBrowserWidget.h>
#include <mvc/FileTabWidget.h>

//---------------------------------------------------------------------------

/**
 * @brief The classic workspace file browser: an Analyzed Data / Raw Data /
 * Light Microscope tab each with its own file list, filter and buttons.
 *
 * This is a thin adapter. The three FileTabWidget instances and their
 * behaviour are unchanged; all it adds is the FILE_GROUP addressing that
 * MapsWorkspaceFilesWidget speaks, so the tree and the tabs are swappable.
 * There is no FILE_GROUP::OTHER here - anything aimed at it is dropped.
 */
class FileTabsWidget : public FileBrowserWidget
{

   Q_OBJECT

public:

   FileTabsWidget(QWidget* parent = nullptr);

   ~FileTabsWidget() override {}

   void set_file_list(FILE_GROUP group, const std::map<QString, QFileInfo>& fileinfo_list) override;

   File_Loaded_Status file_status(FILE_GROUP group, const QString& key) const override;

   void loaded_file_status_changed(FILE_GROUP group, File_Loaded_Status status, const QString& key) override;

   void loaded_file_status_changed_all(FILE_GROUP group, File_Loaded_Status status) override;

   void set_roi_num_list(const std::map<QString, int>& roi_num_map) override;

   void set_roi_num(QString name, int val) override;

   void unload_all() override;

   void appendFilterHelpAction(FILE_GROUP group, QAction* action) override;

   void setFilterText(FILE_GROUP group, const QString& text) override;

   void addCustomContext(FILE_GROUP group, QString label) override;

   void addCustomButtonRow(FILE_GROUP group, QString label) override;

   void addCustomButtonRow(FILE_GROUP group, QString label, QString label2) override;

   void setActionsAndButtonsEnabled(bool val) override;

protected:

   // nullptr for FILE_GROUP::OTHER, which these tabs do not have.
   FileTabWidget* _tab_for(FILE_GROUP group) const;

   void _connect_tab(FileTabWidget* tab, FILE_GROUP group);

   QTabWidget* _tab_widget;

   FileTabWidget* _h5_tab_widget;

   FileTabWidget* _mda_tab_widget;

   FileTabWidget* _vlm_tab_widget;
};

//---------------------------------------------------------------------------

#endif /* FileTabsWidget_H_ */

//---------------------------------------------------------------------------
