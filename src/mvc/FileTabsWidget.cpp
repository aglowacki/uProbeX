/*-----------------------------------------------------------------------------
 * Copyright (c) 2012, UChicago Argonne, LLC
 * See LICENSE file.
 *---------------------------------------------------------------------------*/

#include <mvc/FileTabsWidget.h>

#include <QVBoxLayout>

//---------------------------------------------------------------------------

FileTabsWidget::FileTabsWidget(QWidget* parent) : FileBrowserWidget(parent)
{
    _tab_widget = new QTabWidget();

    _h5_tab_widget = new FileTabWidget();
    _mda_tab_widget = new FileTabWidget();
    _vlm_tab_widget = new FileTabWidget();

    _connect_tab(_h5_tab_widget, FILE_GROUP::ANALYZED);
    _connect_tab(_mda_tab_widget, FILE_GROUP::RAW);
    _connect_tab(_vlm_tab_widget, FILE_GROUP::VLM);

    _tab_widget->insertTab(0, _h5_tab_widget, "Analyzed Data");
    _tab_widget->insertTab(1, _mda_tab_widget, "Raw Data");
    _tab_widget->insertTab(2, _vlm_tab_widget, "Light Microscope");

    QLayout* vlayout = new QVBoxLayout();
    vlayout->addWidget(_tab_widget);
    vlayout->setSpacing(0);
    vlayout->setContentsMargins(0, 0, 0, 0);
    setLayout(vlayout);
}

//---------------------------------------------------------------------------

void FileTabsWidget::_connect_tab(FileTabWidget* tab, FILE_GROUP group)
{
    connect(tab, &FileTabWidget::loadList, this, [this, group](const QStringList& sl) { emit loadList(sl, group); });
    connect(tab, &FileTabWidget::unloadList, this, [this, group](const QStringList& sl) { emit unloadList(sl, group); });
    connect(tab, &FileTabWidget::customContext, this, [this, group](const QString& label, const QStringList& sl) { emit customContext(label, sl, group); });
    connect(tab, &FileTabWidget::customButton, this, [this, group](const QString& label, const QStringList& sl) { emit customButton(label, sl, group); });
    connect(tab, &FileTabWidget::onRefresh, this, [this, group]() { emit refreshGroup(group); });
    connect(tab, &FileTabWidget::selectNewRow, this, &FileTabsWidget::selectNewRow);
}

//---------------------------------------------------------------------------

FileTabWidget* FileTabsWidget::_tab_for(FILE_GROUP group) const
{
    switch (group)
    {
    case FILE_GROUP::ANALYZED:
        return _h5_tab_widget;
    case FILE_GROUP::RAW:
        return _mda_tab_widget;
    case FILE_GROUP::VLM:
        return _vlm_tab_widget;
    case FILE_GROUP::OTHER:
    default:
        break;
    }
    return nullptr;
}

//---------------------------------------------------------------------------

void FileTabsWidget::set_file_list(FILE_GROUP group, const std::map<QString, QFileInfo>& fileinfo_list)
{
    FileTabWidget* tab = _tab_for(group);
    if (tab != nullptr)
    {
        tab->set_file_list(fileinfo_list);
    }
}

//---------------------------------------------------------------------------

File_Loaded_Status FileTabsWidget::file_status(FILE_GROUP group, const QString& key) const
{
    FileTabWidget* tab = _tab_for(group);
    if (tab == nullptr)
    {
        return UNLOADED;
    }
    return tab->file_status(key);
}

//---------------------------------------------------------------------------

void FileTabsWidget::loaded_file_status_changed(FILE_GROUP group, File_Loaded_Status status, const QString& key)
{
    FileTabWidget* tab = _tab_for(group);
    if (tab != nullptr)
    {
        tab->loaded_file_status_changed(status, key);
    }
}

//---------------------------------------------------------------------------

void FileTabsWidget::loaded_file_status_changed_all(FILE_GROUP group, File_Loaded_Status status)
{
    FileTabWidget* tab = _tab_for(group);
    if (tab != nullptr)
    {
        tab->loaded_file_status_changed_all(status);
    }
}

//---------------------------------------------------------------------------

void FileTabsWidget::set_roi_num_list(const std::map<QString, int>& roi_num_map)
{
    // Analyzed and raw only, which is where the ROI counts were ever applied.
    _h5_tab_widget->set_roi_num_list(roi_num_map);
    _mda_tab_widget->set_roi_num_list(roi_num_map);
}

//---------------------------------------------------------------------------

void FileTabsWidget::set_roi_num(QString name, int val)
{
    _h5_tab_widget->set_roi_num(name, val);
    _mda_tab_widget->set_roi_num(name, val);
}

//---------------------------------------------------------------------------

void FileTabsWidget::unload_all()
{
    _h5_tab_widget->unload_all();
    _mda_tab_widget->unload_all();
    _vlm_tab_widget->unload_all();
}

//---------------------------------------------------------------------------

void FileTabsWidget::appendFilterHelpAction(FILE_GROUP group, QAction* action)
{
    FileTabWidget* tab = _tab_for(group);
    if (tab != nullptr)
    {
        tab->appendFilterHelpAction(action);
    }
}

//---------------------------------------------------------------------------

void FileTabsWidget::setFilterText(FILE_GROUP group, const QString& text)
{
    FileTabWidget* tab = _tab_for(group);
    if (tab != nullptr)
    {
        tab->filterTextChanged(text);
    }
}

//---------------------------------------------------------------------------

void FileTabsWidget::addCustomContext(FILE_GROUP group, QString label)
{
    FileTabWidget* tab = _tab_for(group);
    if (tab != nullptr)
    {
        tab->addCustomContext(label);
    }
}

//---------------------------------------------------------------------------

void FileTabsWidget::addCustomButtonRow(FILE_GROUP group, QString label)
{
    FileTabWidget* tab = _tab_for(group);
    if (tab != nullptr)
    {
        tab->addCustomButtonRow(label);
    }
}

//---------------------------------------------------------------------------

void FileTabsWidget::addCustomButtonRow(FILE_GROUP group, QString label, QString label2)
{
    FileTabWidget* tab = _tab_for(group);
    if (tab != nullptr)
    {
        tab->addCustomButtonRow(label, label2);
    }
}

//---------------------------------------------------------------------------

void FileTabsWidget::setActionsAndButtonsEnabled(bool val)
{
    _h5_tab_widget->setActionsAndButtonsEnabled(val);
    _mda_tab_widget->setActionsAndButtonsEnabled(val);
    _vlm_tab_widget->setActionsAndButtonsEnabled(val);
}

//---------------------------------------------------------------------------
