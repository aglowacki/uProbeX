/*-----------------------------------------------------------------------------
 * Copyright (c) 2019, UChicago Argonne, LLC
 * See LICENSE file.
 *---------------------------------------------------------------------------*/

#ifndef ELEMENT_INFO_DIALOG_H
#define ELEMENT_INFO_DIALOG_H

//---------------------------------------------------------------------------

#include <QDialog>
#include <QPushButton>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QTableWidget>
#include <QTabWidget>
#include "data_struct/element_info.h"
#include "data_struct/params_override.h"

//---------------------------------------------------------------------------

/**
 * @brief Read only viewer for the properties of a single element. Shows the
 * general (periodic table) properties along with the x-ray properties that
 * drive the fitting: emission line energies and relative yields, absorption
 * edge binding energies and jump ratios, and fluorescence yields.
 */
class ElementInfoDialog : public QDialog
{

   Q_OBJECT

public:

   /**
    * Constructor.
    */
   ElementInfoDialog(QWidget* parent = nullptr);

   /**
    * Destructor.
    */
   ~ElementInfoDialog();

   /// Optional. When set, the emission line table gains a column showing the
   /// branching ratios the current fit actually uses, i.e. the reference
   /// ratios scaled by this override's custom branching factors.
   void set_param_override(data_struct::Params_Override<double>* param_override);

   /// Selects el_name in the combo box and displays its properties. Accepts
   /// either a bare symbol ("Fe") or a shell qualified name ("Fe_L").
   void set_selected_element(const QString& el_name);

public slots:

   void onElementChanged(const QString& el_name);

   void onIncidentEnergyChanged(double energy_kev);

protected:

   void createLayout();

private:

   /// Name of the detector element the emission line ratios are computed for.
   /// Taken from the params override when available, otherwise silicon.
   std::string _detector_element_name() const;

   /// Incident energy the cross section tab is evaluated at. Defaults to the fit's
   /// COHERENT_SCT_ENERGY when a params override is set.
   double _default_incident_energy() const;

   void _update_display(const QString& symbol);
   void _fill_general(data_struct::Element_Info<double>* el_info, const QString& symbol);
   void _fill_emission_lines(const QString& symbol);
   void _fill_absorption_edges(data_struct::Element_Info<double>* el_info);
   void _fill_yields(data_struct::Element_Info<double>* el_info);
   void _fill_coster_kronig(data_struct::Element_Info<double>* el_info);
   void _fill_cross_sections(data_struct::Element_Info<double>* el_info);
   void _clear_tables();

   /// True when XRF-Maps was built with xraylib, which is what decides whether the
   /// xraylib-only tabs and columns exist at all.
   bool _xrl_available;

   data_struct::Params_Override<double>* _param_override;

   QComboBox *_cb_element_selector;

   QPushButton *_btn_close;

   QLabel *_lbl_name;
   QLabel *_lbl_symbol;
   QLabel *_lbl_number;
   QLabel *_lbl_mass;
   QLabel *_lbl_density;
   QLabel *_lbl_class;
   QLabel *_lbl_lines_note;
   QLabel *_lbl_yields_note;
   QLabel *_lbl_ck_note;
   QLabel *_lbl_cs_note;

   QTabWidget *_xray_tabs;
   QDoubleSpinBox *_sb_incident_energy;

   QTableWidget *_tbl_lines;
   QTableWidget *_tbl_edges;
   QTableWidget *_tbl_yields;
   QTableWidget *_tbl_ck;
   QTableWidget *_tbl_atten;
   QTableWidget *_tbl_cs_fluor;
};


//---------------------------------------------------------------------------

#endif /* ElementInfoDialog_H_ */

//---------------------------------------------------------------------------

