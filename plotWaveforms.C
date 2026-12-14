// ============================================================
// plotWaveforms.C
//
// Legge le forme d'onda da due o piu' file ROOT prodotti da
// convertWfm.C e, per l'evento scelto, le sovrappone:
// una canvas per canale, una curva per file.
//
// USO:
//   root -l 'plotWaveforms.C(42)'           // evento 42, solo a schermo
//   root -l 'plotWaveforms.C(42, true)'     // salva anche i PDF
//   root -l -b -q 'plotWaveforms.C(42, true)'  // batch: solo PDF
//
// I file da confrontare si impostano in kFiles qui sotto.
// ============================================================

#include <TCanvas.h>
#include <TFile.h>
#include <TGraph.h>
#include <TLeaf.h>
#include <TLegend.h>
#include <TMultiGraph.h>
#include <TParameter.h>
#include <TString.h>
#include <TTree.h>

#include <iostream>
#include <map>
#include <string>
#include <vector>

// --- File da confrontare: percorso + etichetta per la legenda ---
struct InputFile {
  std::string path;
  std::string label;
};

const std::vector<InputFile> kFiles = {
    {"wire14_500mVin_end_Wfm.root", "wire14 end"},
    {"wire14_500mVin_start_Wfm.root", "wire14 start"},
    // {"altro_file_Wfm.root", "etichetta"},
};

// Legge un TParameter<double> dal file; restituisce def se manca
static double GetParam(TFile* f, const char* name, double def) {
  auto* p = dynamic_cast<TParameter<double>*>(f->Get(name));
  return p ? p->GetVal() : def;
}

void plotWaveforms(int event = 0, bool save = false) {

  const int colors[] = {kBlack, kRed + 1, kBlue + 1, kGreen + 2,
                        kMagenta + 1, kOrange + 7, kCyan + 2, kViolet + 1};
  const int nColors = sizeof(colors) / sizeof(colors[0]);

  std::map<int, TMultiGraph*> mg;   // canale -> grafici sovrapposti
  std::map<int, TLegend*> leg;      // canale -> legenda
  bool anyTime = false, anySample = false;

  for (size_t k = 0; k < kFiles.size(); ++k) {
    const auto& in = kFiles[k];

    TFile* f = TFile::Open(in.path.c_str(), "READ");
    if (!f || f->IsZombie()) {
      std::cerr << "ATTENZIONE: impossibile aprire " << in.path << ", salto.\n";
      delete f;
      continue;
    }
    auto* tree = dynamic_cast<TTree*>(f->Get("waveforms"));
    if (!tree) {
      std::cerr << "ATTENZIONE: TTree 'waveforms' assente in " << in.path << ", salto.\n";
      f->Close();
      delete f;
      continue;
    }
    if (event < 0 || event >= tree->GetEntries()) {
      std::cerr << "ATTENZIONE: evento " << event << " fuori range in " << in.path
                << " (entries = " << tree->GetEntries() << "), salto.\n";
      f->Close();
      delete f;
      continue;
    }

    // Asse dei tempi (dt = 0 -> indice di campione)
    const double dt = GetParam(f, "dt_ns", 0.);
    const double t0 = GetParam(f, "t0_ns", 0.);
    const bool haveTime = dt > 0.;
    if (haveTime) anyTime = true;
    else anySample = true;

    // Canali presenti: ch0, ch1, ... finche' esistono i branch
    std::vector<std::vector<Float_t>> wf;
    for (int c = 0; tree->GetBranch(Form("ch%d", c)); ++c) {
      const int len = tree->GetLeaf(Form("ch%d", c))->GetLen();
      wf.emplace_back(len);
      tree->SetBranchAddress(Form("ch%d", c), wf.back().data());
    }
    tree->GetEntry(event);

    for (int c = 0; c < static_cast<int>(wf.size()); ++c) {
      const int n = static_cast<int>(wf[c].size());
      auto* g = new TGraph(n);
      for (int i = 0; i < n; ++i) {
        g->SetPoint(i, haveTime ? t0 + i * dt : i, wf[c][i]);
      }
      g->SetLineColor(colors[k % nColors]);
      g->SetLineWidth(2);

      if (!mg.count(c)) {
        mg[c] = new TMultiGraph();
        leg[c] = new TLegend(0.65, 0.75, 0.88, 0.88);
        leg[c]->SetBorderSize(0);
        leg[c]->SetFillStyle(0);
      }
      mg[c]->Add(g, "L");
      leg[c]->AddEntry(g, in.label.c_str(), "l");
    }

    tree->ResetBranchAddresses();
    f->Close();   // i TGraph restano: non appartengono al file
    delete f;
  }

  if (mg.empty()) {
    std::cerr << "Nessuna forma d'onda da disegnare.\n";
    return;
  }
  if (anyTime && anySample) {
    std::cerr << "ATTENZIONE: alcuni file hanno l'asse dei tempi in ns, altri l'indice "
                 "di campione: le curve non sono confrontabili sull'asse x.\n";
  }
  const char* xTitle = anyTime && !anySample ? "t [ns]" : "sample";

  // --- Una canvas per canale -----------------------------------
  for (auto& entry : mg) {
    const int c = entry.first;
    TMultiGraph* m = entry.second;
    auto* cv = new TCanvas(Form("c_ch%d", c), Form("Evento %d - ch%d", event, c), 900, 600);
    cv->SetGrid();
    m->SetTitle(Form("Evento %d - ch%d;%s;Ampiezza [V]", event, c, xTitle));
    m->Draw("A");
    leg[c]->Draw();
    cv->Update();
    if (save) cv->SaveAs(Form("waveform_evt%d_ch%d.pdf", event, c));
  }
}
