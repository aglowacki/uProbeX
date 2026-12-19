/*-----------------------------------------------------------------------------
 * Copyright (c) 2019, UChicago Argonne, LLC
 * See LICENSE file.
 *---------------------------------------------------------------------------*/

#include <mvc/ElementInfoDialog.h>

#include <algorithm>
#include <memory>
#include <map>
#include <QGridLayout>
#include <QScreen>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QTabWidget>
#include <QVBoxLayout>
#include "core/defines.h"
#include "data_struct/element_info_xraylib.h"
#include "data_struct/fit_element_map.h"
#include "mvc/PeriodicTableWidget.h"

//---------------------------------------------------------------------------

/// Full element names, indexed by atomic number to line up with
/// data_struct::Element_Symbols (index 0 is the unused placeholder).
static const char* const Element_Full_Names[] = {"",
    "Hydrogen", "Helium", "Lithium", "Beryllium", "Boron", "Carbon", "Nitrogen", "Oxygen", "Fluorine", "Neon",
    "Sodium", "Magnesium", "Aluminium", "Silicon", "Phosphorus", "Sulfur", "Chlorine", "Argon", "Potassium", "Calcium",
    "Scandium", "Titanium", "Vanadium", "Chromium", "Manganese", "Iron", "Cobalt", "Nickel", "Copper", "Zinc",
    "Gallium", "Germanium", "Arsenic", "Selenium", "Bromine", "Krypton", "Rubidium", "Strontium", "Yttrium", "Zirconium",
    "Niobium", "Molybdenum", "Technetium", "Ruthenium", "Rhodium", "Palladium", "Silver", "Cadmium", "Indium", "Tin",
    "Antimony", "Tellurium", "Iodine", "Xenon", "Cesium", "Barium", "Lanthanum", "Cerium", "Praseodymium", "Neodymium",
    "Promethium", "Samarium", "Europium", "Gadolinium", "Terbium", "Dysprosium", "Holmium", "Erbium", "Thulium", "Ytterbium",
    "Lutetium", "Hafnium", "Tantalum", "Tungsten", "Rhenium", "Osmium", "Iridium", "Platinum", "Gold", "Mercury",
    "Thallium", "Lead", "Bismuth", "Polonium", "Astatine", "Radon", "Francium", "Radium", "Actinium", "Thorium",
    "Protactinium", "Uranium", "Neptunium", "Plutonium", "Americium", "Curium", "Berkelium", "Californium", "Einsteinium", "Fermium",
    "Mendelevium", "Nobelium", "Lawrencium", "Rutherfordium", "Dubnium", "Seaborgium", "Bohrium", "Hassium", "Meitnerium"};

static const int Num_Element_Full_Names = sizeof(Element_Full_Names) / sizeof(Element_Full_Names[0]);

/// Absorption edges in the order they are displayed. Matches the keys that
/// XRF-Maps fills into Element_Info::bindingE and Element_Info::jump.
static const char* const Absorption_Edges[] = {"K",
    "L1", "L2", "L3",
    "M1", "M2", "M3", "M4", "M5",
    "N1", "N2", "N3", "N4", "N5", "N6", "N7",
    "O1", "O2", "O3", "O4", "O5",
    "P1", "P2", "P3"};

/// Fluorescence yield keys in Element_Info::yieldD, with their display names and the
/// subshell xraylib names the Auger yield of that row is read from. The reference csv
/// carries one lumped "m" yield; M5 is the dominant M subshell and stands in for it,
/// matching how element_info_xraylib.cpp fills that same entry.
struct Yield_Row
{
    const char* yield_key;
    const char* display;
    const char* xrl_shell;
};

static const Yield_Row Fluor_Yields[] = {
    {"k", "K", "K"}, {"l1", "L1", "L1"}, {"l2", "L2", "L2"}, {"l3", "L3", "L3"}, {"m", "M", "M5"}};

/// Coster-Kronig channels, in display order. The names are the ones
/// data_struct::xraylib_get_coster_kronig takes.
struct CK_Row
{
    const char* key;
    const char* display;
    const char* description;
};

static const CK_Row CK_Transitions[] = {
    {"L12",  "f12",  "L1 vacancy shifts to L2"},
    {"L13",  "f13",  "L1 vacancy shifts to L3"},
    {"LP13", "f'13", "L1 vacancy shifts to L3, radiative channel"},
    {"L23",  "f23",  "L2 vacancy shifts to L3"},
    {"M12",  "f12",  "M1 vacancy shifts to M2"},
    {"M13",  "f13",  "M1 vacancy shifts to M3"},
    {"M14",  "f14",  "M1 vacancy shifts to M4"},
    {"M15",  "f15",  "M1 vacancy shifts to M5"},
    {"M23",  "f23",  "M2 vacancy shifts to M3"},
    {"M24",  "f24",  "M2 vacancy shifts to M4"},
    {"M25",  "f25",  "M2 vacancy shifts to M5"},
    {"M34",  "f34",  "M3 vacancy shifts to M4"},
    {"M35",  "f35",  "M3 vacancy shifts to M5"},
    {"M45",  "f45",  "M4 vacancy shifts to M5"},
};

/// Interaction channels shown in the mass attenuation table.
struct Atten_Row
{
    const char* display;
    double (*fn)(int, double);
};

static const Atten_Row Atten_Rows[] = {
    {"Total",          &data_struct::xraylib_get_cs_total},
    {"Photoelectric",  &data_struct::xraylib_get_cs_photo},
    {"Rayleigh",       &data_struct::xraylib_get_cs_rayleigh},
    {"Compton",        &data_struct::xraylib_get_cs_compton},
};

//---------------------------------------------------------------------------

static QTableWidget* _make_table(const QStringList& headers)
{
    QTableWidget* table = new QTableWidget();
    table->setColumnCount(headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->verticalHeader()->setVisible(false);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setAlternatingRowColors(true);
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    return table;
}

//---------------------------------------------------------------------------

static void _set_cell(QTableWidget* table, int row, int col, const QString& text, bool numeric)
{
    QTableWidgetItem* item = new QTableWidgetItem(text);
    if (numeric)
    {
        item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    }
    table->setItem(row, col, item);
}

//---------------------------------------------------------------------------

/// Pins a table to exactly the height its current rows need, for the short fixed
/// length tables that should not soak up the leftover space in a tab.
static void _fit_table_height(QTableWidget* table)
{
    int height = table->horizontalHeader()->height() + (2 * table->frameWidth());
    for (int i = 0; i < table->rowCount(); i++)
    {
        height += table->rowHeight(i);
    }
    table->setFixedHeight(height);
}

//---------------------------------------------------------------------------

static QLabel* _make_value_label()
{
    QLabel* label = new QLabel("--");
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

//---------------------------------------------------------------------------
//---------------------------------------------------------------------------

ElementInfoDialog::ElementInfoDialog(QWidget* parent) : QDialog(parent)
{

	_param_override = nullptr;
	_xrl_available = data_struct::xraylib_available();
    createLayout();

}

//---------------------------------------------------------------------------

ElementInfoDialog::~ElementInfoDialog()
{

}

//---------------------------------------------------------------------------

void ElementInfoDialog::createLayout()
{
	QLabel *lbl_element = new QLabel("Element:");
	_cb_element_selector = new QComboBox();

	for(const std::string& e : data_struct::Element_Symbols)
    {
		// index 0 is a placeholder so that H lines up with atomic number 1
		if (e == "_")
		{
			continue;
		}
        _cb_element_selector->addItem(QString::fromStdString(e));
    }
	connect(_cb_element_selector, &QComboBox::currentTextChanged, this, &ElementInfoDialog::onElementChanged);

	QHBoxLayout *selector_layout = new QHBoxLayout();
	selector_layout->addWidget(lbl_element);
	selector_layout->addWidget(_cb_element_selector);
	selector_layout->addStretch(1);

	// ---- general properties ----
	_lbl_name = _make_value_label();
	_lbl_symbol = _make_value_label();
	_lbl_number = _make_value_label();
	_lbl_mass = _make_value_label();
	_lbl_density = _make_value_label();
	_lbl_class = _make_value_label();

	QGridLayout *general_layout = new QGridLayout();
	general_layout->addWidget(new QLabel("Name:"), 0, 0);
	general_layout->addWidget(_lbl_name, 0, 1);
	general_layout->addWidget(new QLabel("Symbol:"), 1, 0);
	general_layout->addWidget(_lbl_symbol, 1, 1);
	general_layout->addWidget(new QLabel("Atomic Number (Z):"), 2, 0);
	general_layout->addWidget(_lbl_number, 2, 1);
	general_layout->addWidget(new QLabel("Atomic Mass:"), 0, 2);
	general_layout->addWidget(_lbl_mass, 0, 3);
	general_layout->addWidget(new QLabel("Density:"), 1, 2);
	general_layout->addWidget(_lbl_density, 1, 3);
	general_layout->addWidget(new QLabel("Classification:"), 2, 2);
	general_layout->addWidget(_lbl_class, 2, 3);
	general_layout->setColumnStretch(1, 1);
	general_layout->setColumnStretch(3, 1);

	QGroupBox *general_group = new QGroupBox("General Properties");
	general_group->setLayout(general_layout);

	// ---- x-ray properties ----
	_tbl_lines = _make_table({"Line", "Shell", "Energy (keV)", "Rel. Yield", "Fit Ratio"});
	_tbl_lines->horizontalHeaderItem(3)->setToolTip("Reference branching ratio, relative to the strongest line of the shell (Ka1 / La1 / Ma1).");
	_tbl_lines->horizontalHeaderItem(4)->setToolTip("Branching ratio after the current params override custom factors are applied. This is what the fit uses.");

	_lbl_lines_note = new QLabel();
	_lbl_lines_note->setWordWrap(true);

	QWidget *lines_page = new QWidget();
	QVBoxLayout *lines_layout = new QVBoxLayout();
	lines_layout->addWidget(_tbl_lines);
	lines_layout->addWidget(_lbl_lines_note);
	lines_page->setLayout(lines_layout);

	// The level width and Auger yield columns come from xraylib rather than from
	// Element_Info, so they are dropped outright in a build without it.
	_tbl_edges = _make_table({"Edge", "Binding Energy (keV)", "Jump Ratio", "Level Width (eV)"});
	_tbl_edges->horizontalHeaderItem(3)->setToolTip("Natural (Lorentzian) width of the level, from xraylib.");
	_tbl_yields = _make_table({"Shell", "Fluorescence Yield", "Auger Yield"});
	_tbl_yields->horizontalHeaderItem(2)->setToolTip("Probability the vacancy is filled non-radiatively, from xraylib.");
	if (false == _xrl_available)
	{
		_tbl_edges->setColumnCount(3);
		_tbl_yields->setColumnCount(2);
	}

	_lbl_yields_note = new QLabel();
	_lbl_yields_note->setWordWrap(true);
	_lbl_yields_note->setVisible(_xrl_available);

	QWidget *yields_page = new QWidget();
	QVBoxLayout *yields_layout = new QVBoxLayout();
	yields_layout->addWidget(_tbl_yields);
	yields_layout->addWidget(_lbl_yields_note);
	yields_page->setLayout(yields_layout);

	_xray_tabs = new QTabWidget();
	_xray_tabs->addTab(lines_page, "Emission Lines");
	_xray_tabs->addTab(_tbl_edges, "Absorption Edges");
	_xray_tabs->addTab(yields_page, "Fluorescence Yields");

	if (_xrl_available)
	{
		// ---- Coster-Kronig ----
		_tbl_ck = _make_table({"Transition", "Shell", "Probability", "Meaning"});
		// let the prose column take whatever the three narrow ones leave
		for (int col = 0; col < 3; col++)
		{
			_tbl_ck->horizontalHeader()->setSectionResizeMode(col, QHeaderView::ResizeToContents);
		}
		_tbl_ck->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
		_lbl_ck_note = new QLabel("Probability that a vacancy moves to a higher subshell of the same shell "
		                          "before it radiates. These redistribute L and M subshell vacancies and so "
		                          "shift the relative line intensities. Source: xraylib.");
		_lbl_ck_note->setWordWrap(true);

		QWidget *ck_page = new QWidget();
		QVBoxLayout *ck_layout = new QVBoxLayout();
		ck_layout->addWidget(_tbl_ck);
		ck_layout->addWidget(_lbl_ck_note);
		ck_page->setLayout(ck_layout);
		_xray_tabs->addTab(ck_page, "Coster" + QString(QChar(0x2013)) + "Kronig");

		// ---- cross sections ----
		_sb_incident_energy = new QDoubleSpinBox();
		_sb_incident_energy->setRange(0.1, 1000.0);
		_sb_incident_energy->setDecimals(3);
		_sb_incident_energy->setSingleStep(0.5);
		_sb_incident_energy->setSuffix(" keV");
		_sb_incident_energy->setValue(_default_incident_energy());
		connect(_sb_incident_energy, &QDoubleSpinBox::valueChanged, this, &ElementInfoDialog::onIncidentEnergyChanged);

		QHBoxLayout *energy_layout = new QHBoxLayout();
		energy_layout->addWidget(new QLabel("Incident energy:"));
		energy_layout->addWidget(_sb_incident_energy);
		energy_layout->addStretch(1);

		_tbl_atten = _make_table({"Interaction", "Mass Attenuation (cm" + QString(QChar(0x00B2)) + "/g)"});
		_tbl_cs_fluor = _make_table({"Line", "Shell", "Energy (keV)", "Production (cm" + QString(QChar(0x00B2)) + "/g)"});

		_lbl_cs_note = new QLabel();
		_lbl_cs_note->setWordWrap(true);

		QWidget *cs_page = new QWidget();
		QVBoxLayout *cs_layout = new QVBoxLayout();
		cs_layout->addItem(energy_layout);
		cs_layout->addWidget(_tbl_atten, 0);
		cs_layout->addWidget(_tbl_cs_fluor, 1);
		cs_layout->addWidget(_lbl_cs_note);
		cs_page->setLayout(cs_layout);
		_xray_tabs->addTab(cs_page, "Cross Sections");
	}
	else
	{
		_tbl_ck = nullptr;
		_lbl_ck_note = nullptr;
		_sb_incident_energy = nullptr;
		_tbl_atten = nullptr;
		_tbl_cs_fluor = nullptr;
		_lbl_cs_note = nullptr;
	}

	QGroupBox *xray_group = new QGroupBox("X-Ray Properties");
	QVBoxLayout *xray_layout = new QVBoxLayout();
	xray_layout->addWidget(_xray_tabs);
	xray_group->setLayout(xray_layout);

	// ---- buttons ----
	_btn_close = new QPushButton("Close");
	_btn_close->setAutoDefault(false);
	connect(_btn_close, &QPushButton::pressed, this, &ElementInfoDialog::close);

	QHBoxLayout *btn_layout = new QHBoxLayout();
	btn_layout->addStretch(1);
	btn_layout->addWidget(_btn_close);

	QVBoxLayout *mainLayout = new QVBoxLayout();
	mainLayout->addItem(selector_layout);
	mainLayout->addWidget(general_group);
	mainLayout->addWidget(xray_group, 1);
	mainLayout->addItem(btn_layout);

	setLayout(mainLayout);

	setWindowTitle("Element Info");
	// tall enough to show all the emission lines of a heavy element without
	// scrolling, but never taller than the screen it opens on
	int height = 820;
	QScreen* scr = screen();
	if (scr != nullptr)
	{
		height = std::min(height, static_cast<int>(scr->availableGeometry().height() * 0.9));
	}
	resize(700, height);

	_update_display(_cb_element_selector->currentText());
}

//---------------------------------------------------------------------------

void ElementInfoDialog::set_param_override(data_struct::Params_Override<double>* param_override)
{
	_param_override = param_override;

	// The spin box was built before any override existed, so pick the fit's incident
	// energy up now. Setting it re-fills the cross section tab through valueChanged.
	if (_sb_incident_energy != nullptr)
	{
		_sb_incident_energy->setValue(_default_incident_energy());
	}
}

//---------------------------------------------------------------------------

double ElementInfoDialog::_default_incident_energy() const
{
	if (_param_override != nullptr && _param_override->fit_params.contains(STR_COHERENT_SCT_ENERGY))
	{
		double energy = _param_override->fit_params.value(STR_COHERENT_SCT_ENERGY);
		if (energy > 0.0)
		{
			return energy;
		}
	}
	return 12.0;
}

//---------------------------------------------------------------------------

std::string ElementInfoDialog::_detector_element_name() const
{
	if (_param_override != nullptr && false == _param_override->detector_element.empty())
	{
		return _param_override->detector_element;
	}
	return "Si";
}

//---------------------------------------------------------------------------

void ElementInfoDialog::set_selected_element(const QString& el_name)
{
	// accept shell qualified names such as "Fe_L"
	QString symbol = el_name.section('_', 0, 0).trimmed();

	// setCurrentIndex fires currentTextChanged, which refreshes the display.
	// Refresh by hand when the selection does not actually change so that a
	// re-open with a new params override still picks up the new values. An
	// unknown symbol (a pileup or a non element peak) leaves the selection
	// alone rather than blanking the dialog out.
	int idx = _cb_element_selector->findText(symbol);
	if (idx >= 0 && idx != _cb_element_selector->currentIndex())
	{
		_cb_element_selector->setCurrentIndex(idx);
	}
	else
	{
		_update_display(_cb_element_selector->currentText());
	}
}

//---------------------------------------------------------------------------

void ElementInfoDialog::onElementChanged(const QString& el_name)
{
	_update_display(el_name);
}

//---------------------------------------------------------------------------

void ElementInfoDialog::_clear_tables()
{
	_tbl_lines->clearContents();
	_tbl_lines->setRowCount(0);
	_tbl_edges->clearContents();
	_tbl_edges->setRowCount(0);
	_tbl_yields->clearContents();
	_tbl_yields->setRowCount(0);

	if (_tbl_ck != nullptr)
	{
		_tbl_ck->clearContents();
		_tbl_ck->setRowCount(0);
	}
	if (_tbl_atten != nullptr)
	{
		_tbl_atten->clearContents();
		_tbl_atten->setRowCount(0);
	}
	if (_tbl_cs_fluor != nullptr)
	{
		_tbl_cs_fluor->clearContents();
		_tbl_cs_fluor->setRowCount(0);
	}
}

//---------------------------------------------------------------------------

void ElementInfoDialog::_update_display(const QString& symbol)
{
	_clear_tables();

	data_struct::Element_Info<double>* el_info = data_struct::Element_Info_Map<double>::inst()->get_element(symbol.toStdString());

	_fill_general(el_info, symbol);

	if (el_info == nullptr)
	{
		_lbl_lines_note->setText("No x-ray reference data loaded for " + symbol + ".");
		return;
	}

	_fill_emission_lines(symbol);
	_fill_absorption_edges(el_info);
	_fill_yields(el_info);
	_fill_coster_kronig(el_info);
	_fill_cross_sections(el_info);
}

//---------------------------------------------------------------------------

void ElementInfoDialog::onIncidentEnergyChanged(double /*energy_kev*/)
{
	data_struct::Element_Info<double>* el_info =
		data_struct::Element_Info_Map<double>::inst()->get_element(_cb_element_selector->currentText().toStdString());
	if (el_info != nullptr)
	{
		_fill_cross_sections(el_info);
	}
}

//---------------------------------------------------------------------------

void ElementInfoDialog::_fill_general(data_struct::Element_Info<double>* el_info, const QString& symbol)
{
	_lbl_symbol->setText(symbol);

	int number = (el_info != nullptr) ? el_info->number : 0;
	if (number <= 0)
	{
		// fall back to the position in the symbol table when no reference data loaded
		for (int i = 1; i < Num_Element_Full_Names; i++)
		{
			if (QString::fromStdString(data_struct::Element_Symbols[i]) == symbol)
			{
				number = i;
				break;
			}
		}
	}

	_lbl_number->setText(number > 0 ? QString::number(number) : "--");

	if (number > 0 && number < Num_Element_Full_Names)
	{
		_lbl_name->setText(Element_Full_Names[number]);
	}
	else
	{
		_lbl_name->setText("--");
	}

	double mass = (el_info != nullptr) ? el_info->mass : 0.0;
	if (mass <= 0.0 && data_struct::Element_Weight<double>.count(number) > 0)
	{
		mass = data_struct::Element_Weight<double>.at(number);
	}
	_lbl_mass->setText(mass > 0.0 ? QString::number(mass, 'f', 4) + " u" : "--");

	double density = (el_info != nullptr) ? el_info->density : 0.0;
	_lbl_density->setText(density > 0.0 ? QString::number(density, 'g', 4) + " g/cm" + QChar(0x00B3) : "--");

	auto class_itr = PeriodicTableWidget::Element_Class_Map.find(symbol);
	if (class_itr != PeriodicTableWidget::Element_Class_Map.end() && Element_Class_Name.count(class_itr->second) > 0)
	{
		_lbl_class->setText(Element_Class_Name.at(class_itr->second));
	}
	else
	{
		_lbl_class->setText("--");
	}
}

//---------------------------------------------------------------------------

void ElementInfoDialog::_fill_emission_lines(const QString& symbol)
{
	const std::string detector_name = _detector_element_name();
	data_struct::Element_Info<double>* detector_element = data_struct::Element_Info_Map<double>::inst()->get_element(detector_name);

	if (detector_element == nullptr)
	{
		_lbl_lines_note->setText("Detector element '" + QString::fromStdString(detector_name) + "' is not in the reference data, cannot compute line ratios.");
		return;
	}

	bool has_override = false;
	const QStringList shells = {"K", "L", "M"};
	int row = 0;

	for (const QString& shell : shells)
	{
		const QString full_name = (shell == "K") ? symbol : (symbol + "_" + shell);
		const std::string full_name_str = full_name.toStdString();

		// reference ratios straight out of the element database
		std::shared_ptr<data_struct::Fit_Element_Map<double>> ref_map = data_struct::gen_element_map<double>(full_name_str);
		if (ref_map == nullptr)
		{
			continue;
		}
		ref_map->init_energy_ratio_for_detector_element(detector_element, false, false);

		// the same ratios scaled by the custom branching factors of the current fit
		std::map<data_struct::Element_Param_Type, double> fit_ratios;
		std::shared_ptr<data_struct::Fit_Element_Map<double>> fit_map = data_struct::gen_element_map<double>(full_name_str);
		if (fit_map != nullptr)
		{
			if (_param_override != nullptr)
			{
				const std::map<int, double> factors = _param_override->get_custom_factor(full_name_str);
				for (const auto& itr : factors)
				{
					fit_map->multiply_custom_multiply_ratio(itr.first, itr.second);
					has_override = true;
				}
			}
			fit_map->init_energy_ratio_for_detector_element(detector_element, false, false);
			for (const auto& er : fit_map->energy_ratios())
			{
				fit_ratios[er.ptype] = er.ratio;
			}
		}

		for (const auto& er : ref_map->energy_ratios())
		{
			if (er.energy <= 0.0)
			{
				continue;
			}

			QString line_name = "?";
			auto name_itr = data_struct::Element_Param_Str_Map.find(er.ptype);
			if (name_itr != data_struct::Element_Param_Str_Map.end())
			{
				line_name = QString::fromStdString(name_itr->second);
			}

			_tbl_lines->insertRow(row);
			_set_cell(_tbl_lines, row, 0, line_name, false);
			_set_cell(_tbl_lines, row, 1, shell, false);
			_set_cell(_tbl_lines, row, 2, QString::number(er.energy, 'f', 4), true);
			_set_cell(_tbl_lines, row, 3, QString::number(er.ratio, 'g', 4), true);

			auto fit_itr = fit_ratios.find(er.ptype);
			_set_cell(_tbl_lines, row, 4, (fit_itr != fit_ratios.end()) ? QString::number(fit_itr->second, 'g', 4) : "--", true);
			row++;
		}
	}

	QString note = "Ratios for detector element " + QString::fromStdString(detector_name) + " " + QChar(0x2014) + " ";
	note += has_override ? "Fit Ratio includes the custom branching factors of the current params override."
	                     : "the current params override has no custom branching factors, so Fit Ratio matches Rel. Yield.";
	_lbl_lines_note->setText(note);
}

//---------------------------------------------------------------------------

void ElementInfoDialog::_fill_absorption_edges(data_struct::Element_Info<double>* el_info)
{
	int row = 0;
	for (const char* const edge : Absorption_Edges)
	{
		auto binding_itr = el_info->bindingE.find(edge);
		if (binding_itr == el_info->bindingE.end() || binding_itr->second <= 0.0)
		{
			continue;
		}

		_tbl_edges->insertRow(row);
		_set_cell(_tbl_edges, row, 0, edge, false);
		_set_cell(_tbl_edges, row, 1, QString::number(binding_itr->second, 'f', 4), true);

		auto jump_itr = el_info->jump.find(edge);
		_set_cell(_tbl_edges, row, 2, (jump_itr != el_info->jump.end() && jump_itr->second > 0.0) ? QString::number(jump_itr->second, 'g', 4) : "--", true);

		if (_xrl_available)
		{
			// xraylib reports the level width in keV; eV reads better at these sizes.
			double width_ev = data_struct::xraylib_get_atomic_level_width(el_info->number, edge) * 1000.0;
			_set_cell(_tbl_edges, row, 3, (width_ev > 0.0) ? QString::number(width_ev, 'g', 4) : "--", true);
		}
		row++;
	}
}

//---------------------------------------------------------------------------

void ElementInfoDialog::_fill_yields(data_struct::Element_Info<double>* el_info)
{
	int row = 0;
	for (const Yield_Row& shell : Fluor_Yields)
	{
		auto yield_itr = el_info->yieldD.find(shell.yield_key);
		if (yield_itr == el_info->yieldD.end() || yield_itr->second <= 0.0)
		{
			continue;
		}

		_tbl_yields->insertRow(row);
		_set_cell(_tbl_yields, row, 0, shell.display, false);
		_set_cell(_tbl_yields, row, 1, QString::number(yield_itr->second, 'g', 4), true);

		if (_xrl_available)
		{
			double auger = data_struct::xraylib_get_auger_yield(el_info->number, shell.xrl_shell);
			_set_cell(_tbl_yields, row, 2, (auger > 0.0) ? QString::number(auger, 'g', 4) : "--", true);
		}
		row++;
	}

	if (_xrl_available)
	{
		if (data_struct::get_use_xraylib())
		{
			_lbl_yields_note->setText("Both columns come from xraylib, so each row sums to 1.");
		}
		else
		{
			// The csv stores a single lumped L yield that it repeats for L1/L2/L3, and one
			// lumped M yield, while the Auger column is resolved per subshell. Saying so is
			// cheaper than letting someone read a row that does not add up as an error.
			_lbl_yields_note->setText("Fluorescence Yield is from reference/xrf_library.csv, which stores one "
			                          "lumped L yield repeated across L1-L3 and one M yield; Auger Yield is "
			                          "per subshell from xraylib. The two columns are different sources, so "
			                          "only the K row sums to 1.");
		}
	}
}

//---------------------------------------------------------------------------

void ElementInfoDialog::_fill_coster_kronig(data_struct::Element_Info<double>* el_info)
{
	if (false == _xrl_available)
	{
		return;
	}

	int row = 0;
	for (const CK_Row& ck : CK_Transitions)
	{
		double prob = data_struct::xraylib_get_coster_kronig(el_info->number, ck.key);
		if (prob <= 0.0)
		{
			// channel closed for this element, or no tabulated value
			continue;
		}

		_tbl_ck->insertRow(row);
		_set_cell(_tbl_ck, row, 0, ck.display, false);
		_set_cell(_tbl_ck, row, 1, QString(ck.key).startsWith("M") ? "M" : "L", false);
		_set_cell(_tbl_ck, row, 2, QString::number(prob, 'g', 4), true);
		_set_cell(_tbl_ck, row, 3, ck.description, false);
		row++;
	}
}

//---------------------------------------------------------------------------

void ElementInfoDialog::_fill_cross_sections(data_struct::Element_Info<double>* el_info)
{
	if (false == _xrl_available)
	{
		return;
	}

	_tbl_atten->clearContents();
	_tbl_atten->setRowCount(0);
	_tbl_cs_fluor->clearContents();
	_tbl_cs_fluor->setRowCount(0);

	const double energy = _sb_incident_energy->value();

	int row = 0;
	for (const Atten_Row& a : Atten_Rows)
	{
		double cs = a.fn(el_info->number, energy);
		_tbl_atten->insertRow(row);
		_set_cell(_tbl_atten, row, 0, a.display, false);
		_set_cell(_tbl_atten, row, 1, (cs > 0.0) ? QString::number(cs, 'g', 5) : "--", true);
		row++;
	}
	_fit_table_height(_tbl_atten);

	// Per line fluorescence production. xraylib returns 0 below the parent edge, which
	// is exactly the set of lines that cannot be excited at this energy, so those rows
	// are left out rather than shown as zero.
	const QStringList shells = {"K", "L", "M"};
	int fluor_row = 0;
	for (const QString& shell : shells)
	{
		for (const auto& itr : data_struct::Element_Param_Str_Map)
		{
			// only the lines of the shell being walked
			QString line_name = QString::fromStdString(itr.second);
			if (false == line_name.startsWith(shell, Qt::CaseInsensitive))
			{
				continue;
			}

			const std::string key = line_name.toLower().toStdString();
			auto energy_itr = el_info->xrf.find(key);
			if (energy_itr == el_info->xrf.end() || energy_itr->second <= 0.0)
			{
				continue;
			}

			double cs = data_struct::xraylib_get_cs_fluor_line(el_info->number, key.c_str(), energy);
			if (cs <= 0.0)
			{
				continue;
			}

			_tbl_cs_fluor->insertRow(fluor_row);
			_set_cell(_tbl_cs_fluor, fluor_row, 0, line_name, false);
			_set_cell(_tbl_cs_fluor, fluor_row, 1, shell, false);
			_set_cell(_tbl_cs_fluor, fluor_row, 2, QString::number(energy_itr->second, 'f', 4), true);
			_set_cell(_tbl_cs_fluor, fluor_row, 3, QString::number(cs, 'g', 4), true);
			fluor_row++;
		}
	}

	QString note = "Production is the cross section for exciting each line at the incident energy, "
	               "so it folds photoionisation and fluorescence yield together. Lines below their "
	               "parent edge are omitted. Source: xraylib.";
	if (fluor_row == 0)
	{
		note = "No emission line of this element can be excited at " + QString::number(energy, 'g', 4) + " keV. " + note;
	}
	_lbl_cs_note->setText(note);
}

//---------------------------------------------------------------------------
//---------------------------------------------------------------------------
