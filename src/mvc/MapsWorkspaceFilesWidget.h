/*-----------------------------------------------------------------------------
 * Copyright (c) 2012, UChicago Argonne, LLC
 * See LICENSE file.
 *---------------------------------------------------------------------------*/

#ifndef MAPS_WORKSPACE_FILES_WIDGET_H
#define MAPS_WORKSPACE_FILES_WIDGET_H

//---------------------------------------------------------------------------

#include <QAction>
#include <QMenu>
#include <QWidget>
#include <QLabel>
#include <memory>
#include <mvc/MapsWorkspaceModel.h>
#include <QListView>
#include <QTableView>
#include <QStringListModel>
#include <QListWidgetItem>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <future>
#include "FitParamsTableModel.h"
#include "mvc/ComboBoxDelegate.h"
#include "mvc/FileBrowserWidget.h"
#include "mvc/FileTreeWidget.h"
#include "mvc/FileTabsWidget.h"
#include "mvc/PerPixelFitWidget.h"
#include "mvc/BatchRoiFitWidget.h"
#include "mvc/ElementStatisticsWidget.h"
#include <mvc/GenScanVlmWidget.h>

// MODEL_TYPE now lives in MapsWorkspaceModel.h, which this header includes.

//---------------------------------------------------------------------------
/**
 * @brief When open the acquisition window, the widget is showing for capturing
 * the image from the area detector writer, the window will also be updated to
 * show the image.
 */
class MapsWorkspaceFilesWidget : public QWidget
{

   Q_OBJECT

public:

   /**
    * Constructor.
    */
   MapsWorkspaceFilesWidget(QWidget* parent = nullptr);

   /**
    * Destructor.
    */
   ~MapsWorkspaceFilesWidget();

   void setModel(MapsWorkspaceModel* model);

   void setLabelWorkspacePath(QString path) {_lbl_workspace->setText(path);}

   void setFileTabActionsEnabled(bool val);

   // Swaps the file browser over if the "File browser style" preference no
   // longer matches what is on screen. Nothing is unloaded: the rows are
   // rebuilt from the model, load markers and all.
   void reloadFileBrowserStyle();

   // Blocks until any in flight open job has finished, and abandons anything
   // still queued. Anyone about to unload models or tear this widget's model
   // down must call this first: the open jobs insert into MapsWorkspaceModel's
   // model maps from a thread pool thread, so clearing those maps underneath a
   // running job races an insert against a clear on the same std::map.
   void waitForPendingOpenJobs();

signals:

   void loaded_model(const QString, MODEL_TYPE);

   void unloadList_model(const QStringList, MODEL_TYPE);

   void loaded_perc(int, int);

   void datasetSelected(const QString);

public slots:

   void updatedMDA();

   void updatedVLM();

   void updatedHDF();

   void updateROIS();

   void update_roi_num(QString, int);

   void clearLists();

   // Every file of one batch is opened into the same model map and reports to
   // the same branch of the tree, so the group travels with the type.
   void onOpenModel(const QStringList& names_list, MODEL_TYPE mt, FILE_GROUP group);

   void onCloseModel(const QStringList& names_list, MODEL_TYPE mt, FILE_GROUP group);

   void closeAllModels(MODEL_TYPE mt);

   // The tree's load/unload, which carry a branch rather than a model type.
   void onTreeLoadList(const QStringList& names_list, FILE_GROUP group);

   void onTreeUnloadList(const QStringList& names_list, FILE_GROUP group);

   void onRefreshGroup(FILE_GROUP group);

   // The workspace scans have all finished, so what is left over in the
   // directory can be worked out and shown under "Other".
   void onWorkspaceLoaded();

   void onCustomContext(const QString& context_label, const QStringList& file_list, FILE_GROUP group);

   void onCustomButton(const QString& context_label, const QStringList& file_list, FILE_GROUP group);

   void onPerPixelProcessList(const QStringList& file_list);

   void onPerPixelProcessListAnalyzed(const QStringList& file_list);

   void onBatchRoiList(const QStringList& file_list);

   void onElementStatistics(const QStringList& file_list);

   void onProcessed_list_update(QStringList file_list);

   void onDatasetSelected(const QString name);

   void onGenScanArea(const QStringList& file_list);

   void newScanArea(const QString& name);

protected:

   /**
    * @brief Create layout
    */
   void createLayout();

   // Creates the browser the preference asks for, wires it up and puts it in
   // the layout. The only place that knows which of the two is up.
   void _buildFileBrowser();

   static bool _tree_style_preferred();

   // The onOpenModel() state machine. One file at a time: _startNextOpen() takes the
   // next name off _open_queue, _pollOpenJob() collects the thread pool future from
   // the real event loop, _completeOpen*() does the GUI side work, and
   // _advanceOpenBatch() re-enters _startNextOpen() through a zero delay single shot.
   void _startNextOpen();

   void _pollOpenJob();

   void _completeOpenH5(std::shared_ptr<MapsH5Model> h5_model);

   void _completeOpenRaw(std::shared_ptr<RAW_Model> raw_model);

   void _advanceOpenBatch();

   void _finishOpenBatch();

   // A selection in the "Other" branch can cover several model types, and one
   // batch is one type, so the leftovers wait here and _startPendingBatch()
   // picks them up when the running batch drains.
   void _startPendingBatch();

   // Works out which model a file outside the scanned directories would open
   // as. Containers that could be either analyzed or raw are opened and
   // checked rather than guessed at from the suffix, so this does file IO and
   // runs on a thread pool thread - hence static, it must not touch the widget.
   static bool _classifyOtherFile(const QFileInfo& fileinfo, MODEL_TYPE& out_type);

   // Hands the selected "Other" files to the pool to be classified. The
   // batches start from _pollClassifyJob() once that comes back.
   void _openOtherList(const QStringList& keys);

   void _pollClassifyJob();

   // Drops a classify job without using its result. Safe at any point: the
   // job holds only its own copy of the file list.
   void _abandonClassifyJob();

   // Blocks until any in flight open job has finished. The pool jobs hold the
   // MapsWorkspaceModel pointer, so neither this widget nor that model may be torn
   // down while one is still running.
   void _waitForOpenJob();

   static FILE_GROUP _group_for_type(MODEL_TYPE mt);

private:

   FileBrowserWidget* _file_browser;

   // What _file_browser currently is, so a preference change can be spotted.
   bool _showing_tree;

   QVBoxLayout* _vlayout;

   QLabel* _lbl_workspace;

   MapsWorkspaceModel* _model;

   std::unique_ptr<PerPixelFitWidget> _per_pixel_fit_widget;

   std::unique_ptr<BatchRoiFitWidget> _batch_roi_fit_widget;

   std::unique_ptr<ElementStatisticsWidget> _element_statistics_widget;

   GenScanVlmWidget _gen_scan_vlm_widget;

   // Names still waiting to be opened, and the name currently being opened.
   QStringList _open_queue;

   QString _open_current;

   MODEL_TYPE _open_type;

   // The branch the running batch reports its load status to. It is not
   // derivable from _open_type: an "Other" file opens as one of the three
   // model types but its row lives under "Other".
   FILE_GROUP _open_group;

   struct OpenBatch
   {
      QStringList names;
      MODEL_TYPE type;
      FILE_GROUP group;
   };

   QList<OpenBatch> _pending_batches;

   // Which map each "Other" file was opened into, so it can be closed again.
   std::map<QString, MODEL_TYPE> _other_types;

   struct OtherClassification
   {
      QString key;
      MODEL_TYPE type;
      bool ok;
   };

   std::future<std::vector<OtherClassification>> _classify_future;

   QTimer _classify_poll_timer;

   // Non zero exactly while a batch is draining.
   int _open_total;

   int _open_done;

   // setOverrideCursor() and restoreOverrideCursor() have to pair across the
   // callbacks the batch is now spread over.
   bool _open_cursor_set;

   QTimer _open_poll_timer;

   // At most one of these is valid at a time; which one says what is in flight.
   std::future<std::shared_ptr<MapsH5Model>> _open_h5_future;

   std::future<std::shared_ptr<RAW_Model>> _open_raw_future;
};


//---------------------------------------------------------------------------

#endif /* MapsWorkspaceFilesWidget_H_ */

//---------------------------------------------------------------------------

