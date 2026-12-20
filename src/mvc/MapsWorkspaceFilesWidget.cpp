/*-----------------------------------------------------------------------------
 * Copyright (c) 2012, UChicago Argonne, LLC
 * See LICENSE file.
 *---------------------------------------------------------------------------*/

#include <mvc/MapsWorkspaceFilesWidget.h>

#include <QApplication>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QMessageBox>
#include <QPointer>
#include <preferences/Preferences.h>
#include "core/GlobalThreadPool.h"
#include "core/str_defines.h"

//---------------------------------------------------------------------------

MapsWorkspaceFilesWidget::MapsWorkspaceFilesWidget(QWidget* parent) : QWidget(parent)
{

	_model = nullptr;
    _open_type = MODEL_TYPE::MAPS_H5;
    _open_group = FILE_GROUP::ANALYZED;
    _open_total = 0;
    _open_done = 0;
    _open_cursor_set = false;
    _open_poll_timer.setInterval(100);
    connect(&_open_poll_timer, &QTimer::timeout, this, &MapsWorkspaceFilesWidget::_pollOpenJob);
    _classify_poll_timer.setInterval(100);
    connect(&_classify_poll_timer, &QTimer::timeout, this, &MapsWorkspaceFilesWidget::_pollClassifyJob);
    createLayout();

}

//---------------------------------------------------------------------------

MapsWorkspaceFilesWidget::~MapsWorkspaceFilesWidget()
{
    _waitForOpenJob();
}

//---------------------------------------------------------------------------

FILE_GROUP MapsWorkspaceFilesWidget::_group_for_type(MODEL_TYPE mt)
{
    switch (mt)
    {
    case MODEL_TYPE::RAW:
        return FILE_GROUP::RAW;
    case MODEL_TYPE::VLM:
        return FILE_GROUP::VLM;
    case MODEL_TYPE::MAPS_H5:
    default:
        break;
    }
    return FILE_GROUP::ANALYZED;
}

//---------------------------------------------------------------------------

bool MapsWorkspaceFilesWidget::_tree_style_preferred()
{
    return (Preferences::inst()->getValue(STR_PRF_FILE_BROWSER_STYLE).toInt() == FILE_BROWSER_STYLE_TREE);
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::createLayout()
{

    //std::vector<std::string> bound_types {"Not Initialized", "Fixed", "Limited Low High", "Limited Low", "Limited High", "Fit"};
    _lbl_workspace = new QLabel();

    _per_pixel_fit_widget = std::make_unique<PerPixelFitWidget>();
    connect(_per_pixel_fit_widget.get(), &PerPixelFitWidget::processed_list_update, this, &MapsWorkspaceFilesWidget::onProcessed_list_update);

    connect(&_gen_scan_vlm_widget, &GenScanVlmWidget::new_scan_area, this, &MapsWorkspaceFilesWidget::newScanArea);

    _vlayout = new QVBoxLayout();
    _vlayout->setSpacing(0);
	_vlayout->setContentsMargins(0, 0, 0, 0);
    setLayout(_vlayout);

    _buildFileBrowser();
}

//---------------------------------------------------------------------------

// Everything the two browsers are told about the workspace goes through
// FileBrowserWidget, so this is the only place that knows which one is up.
void MapsWorkspaceFilesWidget::_buildFileBrowser()
{
    _showing_tree = _tree_style_preferred();

    if (_showing_tree)
    {
        _file_browser = new FileTreeWidget();
    }
    else
    {
        _file_browser = new FileTabsWidget();
    }

    // One help menu per filter: the tree has a single filter and ignores the
    // group, the tabs put each action on the tab it belongs to. Parented to
    // the browser, not to this, so a style switch takes them with it instead
    // of orphaning six actions on every change.
    QAction *h5avg_file = new QAction("All Avg files  | *.h5", _file_browser);
    connect(h5avg_file, &QAction::triggered, [this](bool val){ _file_browser->setFilterText(FILE_GROUP::ANALYZED, "*.h5"); });
    QAction *h5det_file = new QAction("All Detector 0 | *.h50", _file_browser);
    connect(h5det_file, &QAction::triggered, [this](bool val){ _file_browser->setFilterText(FILE_GROUP::ANALYZED, "*.h50"); });
    QAction* sws_file = new QAction("SWS | *.sws", _file_browser);
    connect(sws_file, &QAction::triggered, [this](bool val) { _file_browser->setFilterText(FILE_GROUP::VLM, "*.sws"); });
    QAction* tiff_file = new QAction("TIFF | *.tiff", _file_browser);
    connect(tiff_file, &QAction::triggered, [this](bool val) { _file_browser->setFilterText(FILE_GROUP::VLM, "*.tiff"); });
    QAction* tif_file = new QAction("TIF | *.tif", _file_browser);
    connect(tif_file, &QAction::triggered, [this](bool val) { _file_browser->setFilterText(FILE_GROUP::VLM, "*.tif"); });
    QAction* png_file = new QAction("PNG | *.png", _file_browser);
    connect(png_file, &QAction::triggered, [this](bool val) { _file_browser->setFilterText(FILE_GROUP::VLM, "*.png"); });
    _file_browser->appendFilterHelpAction(FILE_GROUP::ANALYZED, h5avg_file);
    _file_browser->appendFilterHelpAction(FILE_GROUP::ANALYZED, h5det_file);
    _file_browser->appendFilterHelpAction(FILE_GROUP::VLM, sws_file);
    _file_browser->appendFilterHelpAction(FILE_GROUP::VLM, tiff_file);
    _file_browser->appendFilterHelpAction(FILE_GROUP::VLM, tif_file);
    _file_browser->appendFilterHelpAction(FILE_GROUP::VLM, png_file);

    _file_browser->addCustomContext(FILE_GROUP::ANALYZED, STR_PROCESS_ANALYZED);
    _file_browser->addCustomContext(FILE_GROUP::ANALYZED, STR_BATCH_ROI);
    _file_browser->addCustomContext(FILE_GROUP::ANALYZED, STR_ELEMENT_STATS);
    _file_browser->addCustomButtonRow(FILE_GROUP::ANALYZED, STR_PROCESS_ANALYZED, STR_BATCH_ROI);
    // Analyzed data only: the statistics are computed from the element maps in
    // img.dat, so the raw and light microscope branches have nothing to offer here.
    _file_browser->addCustomButtonRow(FILE_GROUP::ANALYZED, STR_ELEMENT_STATS);
    // TODO: need to implement
    //_file_browser->addCustomContext(FILE_GROUP::ANALYZED, STR_H5_EXPORT);

    _file_browser->addCustomContext(FILE_GROUP::RAW, STR_PROCESS);
    _file_browser->addCustomContext(FILE_GROUP::RAW, STR_BATCH_ROI);
    _file_browser->addCustomButtonRow(FILE_GROUP::RAW, STR_PROCESS, STR_BATCH_ROI);

    _file_browser->addCustomContext(FILE_GROUP::VLM, STR_GEN_SCAN_AREA);
    _file_browser->addCustomButtonRow(FILE_GROUP::VLM, STR_GEN_SCAN_AREA);

    // The directories whose contents are already a branch of their own. What
    // is left of the workspace goes under "Other". The tabs ignore this.
    _file_browser->set_other_ignored_dirs(QStringList() << "img.dat" << "mda" << "vlm");

    connect(_file_browser, &FileBrowserWidget::loadList, this, &MapsWorkspaceFilesWidget::onTreeLoadList);
    connect(_file_browser, &FileBrowserWidget::unloadList, this, &MapsWorkspaceFilesWidget::onTreeUnloadList);
    connect(_file_browser, &FileBrowserWidget::customContext, this, &MapsWorkspaceFilesWidget::onCustomContext);
    connect(_file_browser, &FileBrowserWidget::customButton, this, &MapsWorkspaceFilesWidget::onCustomButton);
    connect(_file_browser, &FileBrowserWidget::selectNewRow, this, &MapsWorkspaceFilesWidget::onDatasetSelected);
    connect(_file_browser, &FileBrowserWidget::refreshGroup, this, &MapsWorkspaceFilesWidget::onRefreshGroup);

    _vlayout->addWidget(_file_browser);
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::reloadFileBrowserStyle()
{
    if (_showing_tree == _tree_style_preferred())
    {
        return;
    }

    // A batch in flight reports its load status into the browser that is about
    // to be destroyed, and _pollClassifyJob() would start one into it.
    waitForPendingOpenJobs();

    // Hidden and re-parented first: deleteLater() leaves it alive until the
    // event loop turns, and a stray child here would briefly become a window.
    _vlayout->removeWidget(_file_browser);
    _file_browser->hide();
    _file_browser->setParent(nullptr);
    _file_browser->deleteLater();
    _file_browser = nullptr;

    // Rows built from the "Other" branch are gone with it.
    _other_types.clear();

    _buildFileBrowser();

    // Nothing was unloaded, so fill the new browser from the model and put the
    // load markers back where they were.
    if (_model != nullptr)
    {
        updatedHDF();
        updatedMDA();
        updatedVLM();
        updateROIS();
        onWorkspaceLoaded();
    }
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::setModel(MapsWorkspaceModel *model)
{
    // An open job captured the old model pointer and is calling into it right now.
    // Swapping the model out from under it, and then the caller destroying it, is
    // what the wait is here to prevent.
    _waitForOpenJob();
    _pending_batches.clear();
    _finishOpenBatch();
    _open_queue.clear();
    _other_types.clear();

	if (_model != nullptr)
	{
        disconnect(_model, &MapsWorkspaceModel::doneLoadingMDA, this, &MapsWorkspaceFilesWidget::updatedMDA);
        disconnect(_model, &MapsWorkspaceModel::doneLoadingVLM, this, &MapsWorkspaceFilesWidget::updatedVLM);
        disconnect(_model, &MapsWorkspaceModel::doneLoadingImgDat, this, &MapsWorkspaceFilesWidget::updatedHDF);
        // doneLoadingROIS was connected below but never dropped here, so the old
        // model could still drive updateROIS() after the swap.
        disconnect(_model, &MapsWorkspaceModel::doneLoadingROIS, this, &MapsWorkspaceFilesWidget::updateROIS);
        disconnect(_model, &MapsWorkspaceModel::doneLoading, this, &MapsWorkspaceFilesWidget::onWorkspaceLoaded);
        disconnect(_model, &MapsWorkspaceModel::doneUnloading, this, &MapsWorkspaceFilesWidget::clearLists);
        //disconnect(_model, &MapsWorkspaceModel::newFitParamsFileLoaded, this, &MapsWorkspaceFilesWidget::loadedFitParams);
	}

    // Every branch, not just "Other": the rows belong to the workspace being
    // detached, and until the new model's scans report in they would otherwise
    // sit there selectable, naming files the new model cannot resolve.
    _file_browser->unload_all();

	_model = model;
	if (_model != nullptr)
	{
		QString path = _model->get_directory_name();
		if (path.length() > 0)
		{
			_lbl_workspace->setText(path);
		}

        connect(_model, &MapsWorkspaceModel::doneLoadingMDA, this, &MapsWorkspaceFilesWidget::updatedMDA);
        connect(_model, &MapsWorkspaceModel::doneLoadingVLM, this, &MapsWorkspaceFilesWidget::updatedVLM);
        connect(_model, &MapsWorkspaceModel::doneLoadingImgDat, this, &MapsWorkspaceFilesWidget::updatedHDF);
        connect(_model, &MapsWorkspaceModel::doneLoadingROIS, this, &MapsWorkspaceFilesWidget::updateROIS);
        // "Other" is whatever the scans did not claim, so it can only be worked
        // out once they have all reported in.
        connect(_model, &MapsWorkspaceModel::doneLoading, this, &MapsWorkspaceFilesWidget::onWorkspaceLoaded);
        connect(_model, &MapsWorkspaceModel::doneUnloading, this, &MapsWorkspaceFilesWidget::clearLists);
        //connect(_model, &MapsWorkspaceModel::newFitParamsFileLoaded, this, &MapsWorkspaceFilesWidget::loadedFitParams);
	}

}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::onWorkspaceLoaded()
{
    if (_model == nullptr)
    {
        return;
    }
    _file_browser->set_other_root(_model->get_directory());
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::onRefreshGroup(FILE_GROUP group)
{
    if (_model == nullptr)
    {
        return;
    }

    switch (group)
    {
    case FILE_GROUP::ANALYZED:
        _model->reload_analyzed();
        break;
    case FILE_GROUP::RAW:
        _model->reload_raw();
        break;
    case FILE_GROUP::VLM:
        _model->reload_vlm();
        break;
    case FILE_GROUP::OTHER:
        // FileTreeWidget rescans that branch itself; it never reaches here.
        return;
    }

    // The reload emits its doneLoading* signal before returning, so the branch
    // is already rebuilt. "Other" is defined as what the branches did not
    // claim, so it has to be worked out again or a file that just moved into a
    // scanned directory ends up listed twice, once in each.
    _file_browser->set_other_root(_model->get_directory());
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::updatedMDA()
{
    _file_browser->set_file_list(FILE_GROUP::RAW, _model->get_raw_file_list());
    std::vector<QString> loaded_names = _model->get_loaded_raw_names();
    for (const auto& itr : loaded_names)
    {
        _file_browser->loaded_file_status_changed(FILE_GROUP::RAW, File_Loaded_Status::LOADED, itr);
    }
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::updatedVLM()
{
    _file_browser->set_file_list(FILE_GROUP::VLM, _model->get_vlm_file_list());
    std::vector<QString> loaded_names = _model->get_loaded_vlm_names();
    for (const auto& itr : loaded_names)
    {
        _file_browser->loaded_file_status_changed(FILE_GROUP::VLM, File_Loaded_Status::LOADED, itr);
    }
}
//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::updatedHDF()
{
    _file_browser->set_file_list(FILE_GROUP::ANALYZED, _model->get_hdf5_file_list());
    std::vector<QString> loaded_names = _model->get_loaded_h5_names();
    for (const auto& itr : loaded_names)
    {
        _file_browser->loaded_file_status_changed(FILE_GROUP::ANALYZED, File_Loaded_Status::LOADED, itr);
    }
    _file_browser->set_roi_num_list(_model->get_roi_num_list());
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::updateROIS()
{
    // setModel(nullptr) detaches this widget before the model is destroyed.
    if (_model == nullptr)
    {
        return;
    }
    _file_browser->set_roi_num_list(_model->get_roi_num_list());
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::update_roi_num(QString name, int val)
{
    _file_browser->set_roi_num(name, val);
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::setFileTabActionsEnabled(bool val)
{
    _file_browser->setActionsAndButtonsEnabled(val);
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::onTreeLoadList(const QStringList& names_list, FILE_GROUP group)
{
    if (names_list.count() == 0)
    {
        return;
    }

    switch (group)
    {
    case FILE_GROUP::ANALYZED:
        onOpenModel(names_list, MODEL_TYPE::MAPS_H5, group);
        break;
    case FILE_GROUP::RAW:
        onOpenModel(names_list, MODEL_TYPE::RAW, group);
        break;
    case FILE_GROUP::VLM:
        onOpenModel(names_list, MODEL_TYPE::VLM, group);
        break;
    case FILE_GROUP::OTHER:
        _openOtherList(names_list);
        break;
    }
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::onTreeUnloadList(const QStringList& names_list, FILE_GROUP group)
{
    if (names_list.count() == 0)
    {
        return;
    }

    if (group != FILE_GROUP::OTHER)
    {
        switch (group)
        {
        case FILE_GROUP::ANALYZED:
            onCloseModel(names_list, MODEL_TYPE::MAPS_H5, group);
            break;
        case FILE_GROUP::RAW:
            onCloseModel(names_list, MODEL_TYPE::RAW, group);
            break;
        case FILE_GROUP::VLM:
            onCloseModel(names_list, MODEL_TYPE::VLM, group);
            break;
        default:
            break;
        }
        return;
    }

    // An "Other" selection can hold files of all three kinds; close each kind
    // against the map it was opened into.
    QStringList by_type[3];
    for (const QString& name : names_list)
    {
        const auto itr = _other_types.find(name);
        if (itr == _other_types.end())
        {
            // Never opened from here, so there is nothing to close.
            continue;
        }
        by_type[static_cast<int>(itr->second)].append(name);
    }

    const MODEL_TYPE types[3] = { MODEL_TYPE::MAPS_H5, MODEL_TYPE::RAW, MODEL_TYPE::VLM };
    for (const MODEL_TYPE mt : types)
    {
        QStringList& sl = by_type[static_cast<int>(mt)];
        if (sl.count() > 0)
        {
            onCloseModel(sl, mt, FILE_GROUP::OTHER);
        }
    }
}

//---------------------------------------------------------------------------

bool MapsWorkspaceFilesWidget::_classifyOtherFile(const QFileInfo& fileinfo, MODEL_TYPE& out_type)
{
    const QString ext = fileinfo.suffix().toLower();

    if (ext == "sws" || ext == "tif" || ext == "tiff" || ext == "png")
    {
        out_type = MODEL_TYPE::VLM;
        return true;
    }

    // mda, mca, and the per detector mca0..mcaN.
    if (ext == "mda" || ext.startsWith("mca"))
    {
        out_type = MODEL_TYPE::RAW;
        return true;
    }

    // An hdf5 container can be either an analyzed dataset or a raw scan, and
    // the suffix does not say which, so look inside rather than guess. This is
    // the same pair of checks the directory scans use. Both take the hdf5
    // mutex, which is why this belongs on a pool thread and not in a click
    // handler.
    if (ext == "hdf" || ext == "hdf5" || ext == "emd" || ext.startsWith("h5"))
    {
        if (check_imgdat_h5(fileinfo))
        {
            out_type = MODEL_TYPE::MAPS_H5;
            return true;
        }
        if (check_raw_h5(fileinfo))
        {
            out_type = MODEL_TYPE::RAW;
            return true;
        }
        return false;
    }

    return false;
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::_openOtherList(const QStringList& keys)
{
    if (_model == nullptr || keys.count() == 0)
    {
        return;
    }

    if (_classify_future.valid())
    {
        logW << "Still working out how to open the previous selection\n";
        return;
    }

    std::vector<std::pair<QString, QFileInfo>> work;
    work.reserve(keys.count());
    for (const QString& key : keys)
    {
        const QFileInfo finfo = _file_browser->other_file_info(key);
        if (finfo.isFile())
        {
            work.emplace_back(key, finfo);
        }
        else
        {
            logW << "Don't know how to open " << key.toStdString() << "\n";
            _file_browser->loaded_file_status_changed(FILE_GROUP::OTHER, File_Loaded_Status::FAILED_LOADING, key);
        }
    }

    if (work.empty())
    {
        return;
    }

    // Classifying a container means opening it, and "All Visible In Group" on
    // this branch can be hundreds of files - that is a frozen window if it
    // runs in the click handler. The job copies the list and touches neither
    // the widget nor the model, so it is safe to abandon.
    setFileTabActionsEnabled(false);
    _classify_future = Global_Thread_Pool::inst()->enqueue([work]()
        {
            std::vector<OtherClassification> out;
            out.reserve(work.size());
            for (const auto& itr : work)
            {
                OtherClassification result;
                result.key = itr.first;
                result.type = MODEL_TYPE::MAPS_H5;
                result.ok = _classifyOtherFile(itr.second, result.type);
                out.push_back(result);
            }
            return out;
        });
    _classify_poll_timer.start();
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::_pollClassifyJob()
{
    if (false == _classify_future.valid())
    {
        _classify_poll_timer.stop();
        return;
    }

    // Zero timeout: this is a timer slot on the GUI thread and must not block.
    if (_classify_future.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready)
    {
        return;
    }
    _classify_poll_timer.stop();

    std::vector<OtherClassification> results;
    try
    {
        // Anything escaping a timer slot unwinds into the event loop.
        results = _classify_future.get();
    }
    catch (...)
    {
        logE << "Failed working out how to open the selected files\n";
    }

    // onOpenModel() disables them again for whatever it starts.
    setFileTabActionsEnabled(true);

    if (_model == nullptr)
    {
        return;
    }

    QStringList by_type[3];
    for (const OtherClassification& result : results)
    {
        if (false == result.ok)
        {
            logW << "Don't know how to open " << result.key.toStdString() << "\n";
            _file_browser->loaded_file_status_changed(FILE_GROUP::OTHER, File_Loaded_Status::FAILED_LOADING, result.key);
            continue;
        }

        // The scans never saw this file, so the model cannot resolve the key
        // until it is told about it.
        _model->add_other_file(result.key, _file_browser->other_file_info(result.key));
        _other_types[result.key] = result.type;
        by_type[static_cast<int>(result.type)].append(result.key);
    }

    // One batch is one model type; onOpenModel() queues the rest.
    const MODEL_TYPE types[3] = { MODEL_TYPE::MAPS_H5, MODEL_TYPE::RAW, MODEL_TYPE::VLM };
    for (const MODEL_TYPE mt : types)
    {
        QStringList& sl = by_type[static_cast<int>(mt)];
        if (sl.count() > 0)
        {
            onOpenModel(sl, mt, FILE_GROUP::OTHER);
        }
    }
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::_abandonClassifyJob()
{
    _classify_poll_timer.stop();
    if (false == _classify_future.valid())
    {
        return;
    }

    try
    {
        static_cast<void>(_classify_future.get());
    }
    catch (...)
    {
        logE << "Failed working out how to open the selected files\n";
    }

    // _openOtherList() turned them off and nothing else will turn them back on
    // now that the result is being thrown away.
    setFileTabActionsEnabled(true);
}

//---------------------------------------------------------------------------

// This used to be a foreach over names_list that handed each analyzed file to the
// thread pool and then span on QCoreApplication::processEvents() until the future
// was ready. The pool job captured "this" and read _model through it, so a close
// delivered inside that pump destroyed the widget and the controller's
// MapsWorkspaceModel while the job was still running through both, and the rest of
// the loop then ran on freed memory.
//
// It is now a state machine driven by the real event loop: one file at a time,
// nothing pumps events, the pool job holds a model pointer captured by value
// instead of reaching back through the widget, and setModel()/the destructor wait
// for whatever is in flight.
void MapsWorkspaceFilesWidget::onOpenModel(const QStringList& names_list, MODEL_TYPE mt, FILE_GROUP group)
{
    // Before the queueing below: with no model nothing can be opened, and a
    // batch parked in _pending_batches would never be collected.
    if (names_list.count() == 0 || _model == nullptr)
    {
        return;
    }

    if (_open_total > 0)
    {
        // A batch is already draining. Appending to it only works when every
        // file still reports to the same map and the same branch; otherwise the
        // request waits its turn, which the "Other" branch relies on since one
        // selection there can cover all three model types.
        if (mt == _open_type && group == _open_group)
        {
            _open_queue.append(names_list);
            _open_total += names_list.count();
        }
        else
        {
            OpenBatch batch;
            batch.names = names_list;
            batch.type = mt;
            batch.group = group;
            _pending_batches.append(batch);
        }
        return;
    }

    setFileTabActionsEnabled(false);

    _open_queue = names_list;
    _open_type = mt;
    _open_group = group;
    _open_total = names_list.count();
    _open_done = 0;

    _startNextOpen();
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::_startPendingBatch()
{
    if (_pending_batches.isEmpty() || _open_total > 0)
    {
        return;
    }

    const OpenBatch batch = _pending_batches.takeFirst();
    onOpenModel(batch.names, batch.type, batch.group);
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::_startNextOpen()
{
    if (_model == nullptr)
    {
        // The workspace went away mid batch. Nothing queued behind it can be
        // opened either, so drop it rather than leave it parked forever.
        logW << "Workspace closed while loading; abandoning "
             << (_open_queue.count() + _pending_batches.count()) << " queued request(s)\n";
        _pending_batches.clear();
        _finishOpenBatch();
        return;
    }

    if (_open_queue.isEmpty())
    {
        _finishOpenBatch();
        if (false == _pending_batches.isEmpty())
        {
            QTimer::singleShot(0, this, &MapsWorkspaceFilesWidget::_startPendingBatch);
        }
        return;
    }

    _open_current = _open_queue.takeFirst();
    const QString name = _open_current;
    // Captured by value: the pool thread must not read _model, which setModel() can
    // change while the job runs.
    MapsWorkspaceModel* model = _model;

    if (_open_type == MODEL_TYPE::MAPS_H5)
    {
        _open_h5_future = Global_Thread_Pool::inst()->enqueue([model, name] { return model->get_MapsH5_Model(name); });
        _open_poll_timer.start();
        return;
    }

    if (_open_type == MODEL_TYPE::RAW)
    {
        if (false == _open_cursor_set)
        {
            QApplication::setOverrideCursor(Qt::WaitCursor);
            _open_cursor_set = true;
        }

        if (name.endsWith(".h5") || name.endsWith(".hdf5") || name.endsWith(".emd"))
        {
            _open_raw_future = Global_Thread_Pool::inst()->enqueue([model, name] { return model->get_RAW_Model(name); });
            _open_poll_timer.start();
            return;
        }

        if (name.endsWith(".mda") || name.contains(".mca"))
        {
            // loading through background thread on windows seems to lock up on fopen
            _completeOpenRaw(model->get_RAW_Model(name));
        }
        else
        {
            _completeOpenRaw(nullptr);
        }
        return;
    }

    // MODEL_TYPE::VLM. Also loaded on the GUI thread; the thread pool variant this
    // replaced was already commented out before any of this.
    // Snapshot the branch before the emit, the same way _completeOpenH5() and
    // _completeOpenRaw() do: a slot on loaded_model() can start another batch
    // and leave _open_group pointing somewhere else.
    const FILE_GROUP group = _open_group;
    File_Loaded_Status load_status = FAILED_LOADING;
    std::shared_ptr<VLM_Model> vlm_model = model->get_VLM_Model(name);
    if (vlm_model != nullptr)
    {
        load_status = LOADED;
        vlm_model->getImage();
    }

    // loaded_model() can reach a slot that closes the workspace and deletes this.
    QPointer<MapsWorkspaceFilesWidget> alive(this);
    emit loaded_model(name, MODEL_TYPE::VLM);
    if (alive.isNull())
    {
        return;
    }
    _file_browser->loaded_file_status_changed(group, load_status, name);
    _advanceOpenBatch();
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::_pollOpenJob()
{
    if (_open_h5_future.valid())
    {
        if (_open_h5_future.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready)
        {
            return;
        }
        _open_poll_timer.stop();
        std::shared_ptr<MapsH5Model> h5_model;
        try
        {
            // get() rethrows whatever the job threw. Letting that out of a timer slot
            // would unwind into the event loop and terminate.
            h5_model = _open_h5_future.get();
        }
        catch (...)
        {
            logE << "Failed loading " << _open_current.toStdString() << "\n";
        }
        _completeOpenH5(h5_model);
        return;
    }

    if (_open_raw_future.valid())
    {
        if (_open_raw_future.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready)
        {
            return;
        }
        _open_poll_timer.stop();
        std::shared_ptr<RAW_Model> raw_model;
        try
        {
            raw_model = _open_raw_future.get();
        }
        catch (...)
        {
            logE << "Failed loading " << _open_current.toStdString() << "\n";
        }
        _completeOpenRaw(raw_model);
        return;
    }

    // Nothing in flight; the timer should not be running.
    _open_poll_timer.stop();
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::_completeOpenH5(std::shared_ptr<MapsH5Model> h5_model)
{
    const QString name = _open_current;
    const FILE_GROUP group = _open_group;
    File_Loaded_Status load_status = FAILED_LOADING;
    QPointer<MapsWorkspaceFilesWidget> alive(this);

    if (h5_model != nullptr && _model != nullptr)
    {
        // have to call from main thread because ifstream.open locks up in threadpool
        //_model->load_v9_rois(name, h5_model);

        int idx = -1;
        for (int b = 0; b < MAX_DETECTORS; b++)
        {
            QString bs = QString::number(b);
            if (name.endsWith(bs))
            {
                idx = b;
                break;
            }
        }
        // Share ownership with MapsWorkspaceModel rather than aliasing its storage
        // with a no-op deleter. The alias did not take a reference, so re-running
        // load_fit_params() (Save Fit Parameters does) reassigned the dict entry,
        // freed the override, and left every loaded model reading and writing the
        // freed maps.
        std::shared_ptr<data_struct::Params_Override<double>> param_override_ptr = _model->getParamOverridePtr(idx);
        //if we can't find override for specific detector, try to use the avg one.
        if (param_override_ptr == nullptr)
        {
            param_override_ptr = _model->getParamOverridePtr(-1);
        }
        if (param_override_ptr == nullptr)
        {
            // generate param file; MapsH5Model becomes sole owner
            param_override_ptr = std::make_shared<data_struct::Params_Override<double>>();
        }
        h5_model->set_fit_parameters_override(param_override_ptr);
        load_status = LOADED;
        emit loaded_model(name, MODEL_TYPE::MAPS_H5);
        if (alive.isNull())
        {
            return;
        }
    }

    _file_browser->loaded_file_status_changed(group, load_status, name);
    _advanceOpenBatch();
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::_completeOpenRaw(std::shared_ptr<RAW_Model> raw_model)
{
    const QString name = _open_current;
    const FILE_GROUP group = _open_group;
    File_Loaded_Status load_status = FAILED_LOADING;
    QPointer<MapsWorkspaceFilesWidget> alive(this);

    if (raw_model != nullptr)
    {
        load_status = LOADED;
        emit loaded_model(name, MODEL_TYPE::RAW);
        if (alive.isNull())
        {
            return;
        }
    }

    _file_browser->loaded_file_status_changed(group, load_status, name);
    _advanceOpenBatch();
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::_advanceOpenBatch()
{
    _open_done++;

    QPointer<MapsWorkspaceFilesWidget> alive(this);
    emit loaded_perc(_open_done, _open_total);
    if (alive.isNull())
    {
        return;
    }

    if (_open_queue.isEmpty())
    {
        _finishOpenBatch();
        // Only the natural end of a batch pulls the next one in. The teardown
        // paths drop whatever is pending before they call _finishOpenBatch().
        if (false == _pending_batches.isEmpty())
        {
            QTimer::singleShot(0, this, &MapsWorkspaceFilesWidget::_startPendingBatch);
        }
        return;
    }

    // Single shot rather than calling straight through: it keeps the stack flat over
    // a long file list and gives the event loop a turn between files without
    // anything in here pumping it.
    QTimer::singleShot(0, this, &MapsWorkspaceFilesWidget::_startNextOpen);
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::_finishOpenBatch()
{
    _open_poll_timer.stop();
    _open_queue.clear();
    _open_current.clear();

    const bool was_running = (_open_total > 0);
    _open_total = 0;
    _open_done = 0;

    if (_open_cursor_set)
    {
        QApplication::restoreOverrideCursor();
        _open_cursor_set = false;
    }

    if (was_running)
    {
        setFileTabActionsEnabled(true);
    }
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::waitForPendingOpenJobs()
{
    // Same sequence setModel() uses: drain the in flight job, then tear the batch
    // down (which clears the queue and restores the wait cursor).
    _waitForOpenJob();
    _pending_batches.clear();
    _finishOpenBatch();
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::_waitForOpenJob()
{
    _open_poll_timer.stop();

    // Nothing may start off the back of a classify result once we are tearing
    // the batch down.
    _abandonClassifyJob();

    // Deliberately a blocking wait with no processEvents(): the job is running
    // through the MapsWorkspaceModel, and pumping here is exactly what let that
    // model be destroyed underneath it.
    if (_open_h5_future.valid())
    {
        try
        {
            static_cast<void>(_open_h5_future.get());
        }
        catch (...)
        {
            logE << "Failed loading " << _open_current.toStdString() << "\n";
        }
    }
    if (_open_raw_future.valid())
    {
        try
        {
            static_cast<void>(_open_raw_future.get());
        }
        catch (...)
        {
            logE << "Failed loading " << _open_current.toStdString() << "\n";
        }
    }
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::closeAllModels(MODEL_TYPE mt)
{
    // An open job may be inserting into the very maps unload_all_*_Model() is
    // about to clear, from a pool thread. Finish it before clearing.
    waitForPendingOpenJobs();

    setFileTabActionsEnabled(false);
    File_Loaded_Status load_status = UNLOADED;
    QStringList names_list;
    if (_model != nullptr)
    {
        switch (mt)
        {
        case MODEL_TYPE::MAPS_H5:
            _model->unload_all_H5_Model();
            names_list = _model->get_h5_names_as_qstringlist();
            break;
        case MODEL_TYPE::RAW:
            _model->unload_all_RAW_Model();
            break;
        case MODEL_TYPE::VLM:
            _model->unload_all_VLM_Model();
            break;
        }

        _file_browser->loaded_file_status_changed_all(_group_for_type(mt), load_status);
        // Files opened out of the "Other" branch went into the same map, so
        // their rows are stale too. Only the ones that actually opened: see
        // onCloseModel() on why a red row keeps its icon.
        QStringList done;
        for (const auto& itr : _other_types)
        {
            if (itr.second != mt)
            {
                continue;
            }
            if (_file_browser->file_status(FILE_GROUP::OTHER, itr.first) == LOADED)
            {
                _file_browser->loaded_file_status_changed(FILE_GROUP::OTHER, load_status, itr.first);
            }
            done.append(itr.first);
        }
        for (const QString& key : done)
        {
            _other_types.erase(key);
        }
    }

    setFileTabActionsEnabled(true);
    emit unloadList_model(names_list, mt);
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::onCloseModel(const QStringList& names_list, MODEL_TYPE mt, FILE_GROUP group)
{
    // The open job running right now may be inserting the very model this is
    // about to erase; let it finish first.
    waitForPendingOpenJobs();

    setFileTabActionsEnabled(false);
    if (_model != nullptr)
    {
        foreach(QString name, names_list)
        {
            // A row that never opened, or that went red, keeps the icon it
            // has. Painting it gray would claim the file had been open and
            // was closed cleanly, which is how a failed load used to lose its
            // red marker to the next Unload.
            const bool was_loaded = (_file_browser->file_status(group, name) == LOADED);

            switch (mt)
            {
            case MODEL_TYPE::MAPS_H5:
                _model->unload_H5_Model(name);
                break;
            case MODEL_TYPE::RAW:
                _model->unload_RAW_Model(name);
                break;
            case MODEL_TYPE::VLM:
                _model->unload_VLM_Model(name);
                break;
            }

            if (group == FILE_GROUP::OTHER)
            {
                _other_types.erase(name);
            }

            if (was_loaded)
            {
                _file_browser->loaded_file_status_changed(group, File_Loaded_Status::UNLOADED, name);
            }
        }
    }

    setFileTabActionsEnabled(true);
    emit unloadList_model(names_list, mt);
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::clearLists()
{
    _other_types.clear();
	_file_browser->unload_all();
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::onCustomContext(const QString& context_label, const QStringList& file_list, FILE_GROUP group)
{
    Q_UNUSED(group);

    if (context_label == STR_PROCESS)
    {
        onPerPixelProcessList(file_list);
    }
    else if (context_label == STR_PROCESS_ANALYZED)
    {
        onPerPixelProcessListAnalyzed(file_list);
    }
    else if (context_label == STR_BATCH_ROI)
    {
        onBatchRoiList(file_list);
    }
    else if (context_label == STR_ELEMENT_STATS)
    {
        onElementStatistics(file_list);
    }
    else if (context_label == STR_H5_EXPORT)
    {
        //onExportImages(file_list);
    }
    else if (context_label == STR_GEN_SCAN_AREA)
    {
        onGenScanArea(file_list);
    }
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::onCustomButton(const QString& context_label, const QStringList& file_list, FILE_GROUP group)
{
    Q_UNUSED(group);

    if (context_label == STR_PROCESS)
    {
        onPerPixelProcessList(file_list);
    }
    if (context_label == STR_PROCESS_ANALYZED)
    {
        onPerPixelProcessListAnalyzed(file_list);
    }
    else if (context_label == STR_BATCH_ROI)
    {
        onBatchRoiList(file_list);
    }
    else if (context_label == STR_ELEMENT_STATS)
    {
        onElementStatistics(file_list);
    }
    else if (context_label == STR_GEN_SCAN_AREA)
    {
        onGenScanArea(file_list);
    }
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::onPerPixelProcessList(const QStringList& file_list)
{
    if (_model == nullptr)
    {
        return;
    }

    _per_pixel_fit_widget->setDir(_model->get_directory_name().toStdString());
    onCloseModel(file_list, MODEL_TYPE::MAPS_H5, FILE_GROUP::ANALYZED);
    _per_pixel_fit_widget->updateFileList(file_list);
    _per_pixel_fit_widget->show();
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::onPerPixelProcessListAnalyzed(const QStringList& file_list)
{
    if (_model == nullptr)
    {
        return;
    }

    _per_pixel_fit_widget->setDir(_model->get_directory_name().toStdString());
    onCloseModel(file_list, MODEL_TYPE::MAPS_H5, FILE_GROUP::ANALYZED);
    QStringList nfile_list = file_list;
    // for each files replace .mda.h5[0-n] to .mda and remove duplicates
    for(QString &str : nfile_list)
    {
        if(str.endsWith(".mda.h5"))
        {
            str = str.replace(".mda.h5", ".mda");
        }
        else if(str.endsWith(".h5"))
        {
            str = str.replace(".h5", ".mda");
        }
        else
        {
            for(int i =0; i<30; i++)
            {
                QString cmp = ".h5"+QString::number(i);
                if(str.endsWith(cmp))
                {
                    str = str.replace(cmp, "");
                }
            }
        }
    }
    nfile_list.removeDuplicates();
    _per_pixel_fit_widget->updateFileList(nfile_list);
    _per_pixel_fit_widget->show();
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::onBatchRoiList(const QStringList& file_list)
{
    if (_model == nullptr)
    {
        return;
    }

    std::map<QString, std::string> map_set;
    std::unordered_map<QString, QFileInfo> roi_map;
    for (auto& itr : file_list)
    {
        QFileInfo finfo(itr);
        map_set[finfo.baseName()] = finfo.baseName().toStdString();
    }

    logI << "file cnt = " << file_list.size() << "\n";
    logI << "map_set cnt = " << map_set.size() << "\n";

    QDir directory = _model->get_directory();
    if (false == directory.cd(STR_MAPS_ROIS_DIR_NAME.c_str()))
    {
        QMessageBox::warning(nullptr, "ROI Warning", "Did not find folder 'rois' in this workspace. Please create ROI's and try again");
        return;
    }
    QStringList roi_list = directory.entryList(QStringList() << "*.roi" << "*.r0i", QDir::Files);
    logI << "roi_list = " << roi_list.size();

    foreach(QString filename, roi_list)
    {
        QFileInfo finfo(filename);
        if (map_set.count(finfo.baseName()) > 0)
        {
            roi_map[finfo.baseName()] = finfo;
        }
    }


    //create batch roi process widget and pass workspace
    if (_batch_roi_fit_widget == nullptr)
    {
        _batch_roi_fit_widget = std::make_unique<BatchRoiFitWidget>(_model->get_directory_name().toStdString());
    }
    _batch_roi_fit_widget->updateFileList(roi_map);
    _batch_roi_fit_widget->show();

}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::onElementStatistics(const QStringList& file_list)
{
    if (_model == nullptr)
    {
        return;
    }

    if (_element_statistics_widget == nullptr)
    {
        _element_statistics_widget = std::make_unique<ElementStatisticsWidget>();
    }

    // setDir() before updateFileList(): changing workspace clears the loaded
    // rows, which would otherwise wipe the dataset list just set.
    _element_statistics_widget->setDir(_model->get_directory_name().toStdString());
    _element_statistics_widget->updateFileList(file_list);
    _element_statistics_widget->show();
    _element_statistics_widget->raise();
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::onGenScanArea(const QStringList& file_list)
{
    if (_model == nullptr)
    {
        return;
    }

    _gen_scan_vlm_widget.setDir(_model->get_directory_name());
    _gen_scan_vlm_widget.updateFileList(_model->get_hdf5_file_list());
    _gen_scan_vlm_widget.show();
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::newScanArea(const QString &name)
{
    QStringList vlm_list;
    vlm_list.append(name);
    if(_model != nullptr)
    {
        _model->reload_vlm();
    }
    onOpenModel(vlm_list, MODEL_TYPE::VLM, FILE_GROUP::VLM);

}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::onProcessed_list_update(QStringList file_list)
{
    if (_model != nullptr)
    {
        _model->reload_analyzed();

        onOpenModel(file_list, MODEL_TYPE::MAPS_H5, FILE_GROUP::ANALYZED);
    }
}

//---------------------------------------------------------------------------

void MapsWorkspaceFilesWidget::onDatasetSelected(const QString name)
{
    if (Preferences::inst()->getValue(STR_PRF_SHOW_DATASET_ON_FILE_SELECT).toBool())
    {
        emit datasetSelected(name);
    }
}

//---------------------------------------------------------------------------
