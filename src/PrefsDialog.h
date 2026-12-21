// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Juerg Kuenzi

#pragma once
// Einstellungsdialog (OpenCPN: Optionen -> Plugins -> ExhaustTemp -> Einstellungen)

#include <wx/wx.h>

#include "exhaust_types.h"

class wxSpinCtrl;
class wxSpinCtrlDouble;
class wxFilePickerCtrl;

class PrefsDialog : public wxDialog {
public:
  PrefsDialog(wxWindow* parent, const ExhaustSettings& s);
  ExhaustSettings GetSettings() const;

private:
  void OnOk(wxCommandEvent& evt);

  wxSpinCtrlDouble* m_minOp;
  wxSpinCtrlDouble* m_rate;
  wxSpinCtrlDouble* m_warn;
  wxSpinCtrlDouble* m_limit;
  wxSpinCtrlDouble* m_hyst;
  wxTextCtrl* m_name;
  wxSpinCtrl* m_timeout;
  wxCheckBox* m_sound;
  wxCheckBox* m_loss;
  wxCheckBox* m_engine;
  wxFilePickerCtrl* m_file;
};
