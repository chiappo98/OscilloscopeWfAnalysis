// ============================================================
// plotWaveforms.C
//
// Legge le forme d'onda da due o piu' file ROOT prodotti da
// convertWfm.C e sovrappone le forme d'onda:
// una canvas per canale e per evento, una curva per file.
//
// USO:
//   root -l 'plotWaveforms.C(42)'           // evento 42, solo a schermo
//   root -l 'plotWaveforms.C(42, true)'     // salva anche i PDF
//   root -l -b -q 'plotWaveforms.C(42, true)'  // batch: solo PDF
//   root -l 'plotWaveforms.C("se", 42)'     // modalita' singleEvent
//   root -l 'plotWaveforms.C("me", 10, 42)' // 10 eventi a partire dal 42
//   In modalita' me: solo ch0, una canvas per file con gli eventi sovrapposti.
//   noiseReduction (attivo di default) calcola l'RMS e filtra con max < 4*RMS.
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

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <map>
#include <string>
#include <vector>

// --- File da confrontare: percorso + etichetta per la legenda ---
struct InputFile {
  std::string path;
  std::string label;
};

static const std::vector<InputFile>& GetInputFiles() {
  static const std::string fpath = "/mnt/d/data/drift_chamber/misure_noise_DCH/acq1000ev";
  static const std::vector<InputFile> files = {
      {fpath + "/wire14_500mVin_end.Wfm.root", "wire14 end"},
      {fpath + "/wire14_500mVin.Wfm.root", "wire14"},
      {fpath + "/wire12_500mVin_end.Wfm.root", "wire12 end"},
      {fpath + "/wire12_500mVin.Wfm.root", "wire12"},
      // {"altro_file_Wfm.root", "etichetta"},
  };
  return files;
}

// Legge un TParameter<double> dal file; restituisce def se manca
static double GetParam(TFile* f, const char* name, double def) {
  auto* p = dynamic_cast<TParameter<double>*>(f->Get(name));
  return p ? p->GetVal() : def;
}

static void PlotSingleEvent(int event, bool save) {
  const std::vector<InputFile>& kFiles = GetInputFiles();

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
    auto* cv = new TCanvas(Form("c_evt%d_ch%d", event, c),
                           Form("Evento %d - ch%d", event, c), 900, 600);
    cv->SetGrid();
    m->SetTitle(Form("Evento %d - ch%d;%s;Ampiezza [V]", event, c, xTitle));
    m->Draw("A");
    leg[c]->Draw();
    cv->Update();
    if (save) cv->SaveAs(Form("waveform_evt%d_ch%d.pdf", event, c));
  }
}

static void PlotMultipleEvents(int nEvents, int startEvent, bool save,
                               bool noiseReduction) {
  const std::vector<InputFile>& kFiles = GetInputFiles();
  const int colors[] = {kBlack, kRed + 1, kBlue + 1, kGreen + 2,
                        kMagenta + 1, kOrange + 7, kCyan + 2, kViolet + 1};
  const int nColors = sizeof(colors) / sizeof(colors[0]);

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
    if (!tree->GetBranch("ch0") || !tree->GetLeaf("ch0")) {
      std::cerr << "ATTENZIONE: branch 'ch0' assente in " << in.path << ", salto.\n";
      f->Close();
      delete f;
      continue;
    }

    const int nSamples = tree->GetLeaf("ch0")->GetLen();
    if (nSamples <= 0) {
      std::cerr << "ATTENZIONE: lunghezza del branch 'ch0' non valida in "
                << in.path << ", salto.\n";
      f->Close();
      delete f;
      continue;
    }
    std::vector<Float_t> wf(nSamples);
    tree->SetBranchAddress("ch0", wf.data());
    const double dt = GetParam(f, "dt_ns", 0.);
    const double t0 = GetParam(f, "t0_ns", 0.);
    const bool haveTime = std::isfinite(dt) && dt > 0.;
    const Long64_t nEntries = tree->GetEntries();
    int windowSamples = 0;
    if (noiseReduction && haveTime) {
      const double samplesInWindow = std::ceil(50. / dt);
      windowSamples = samplesInWindow >= nSamples
                          ? nSamples
                          : static_cast<int>(samplesInWindow);
    } else if (noiseReduction) {
      std::cerr << "ATTENZIONE: dt_ns assente o non valido in " << in.path
                << "; noiseReduction e filtro RMS non applicati, plotto tutti gli eventi.\n";
    }
    if (noiseReduction && haveTime && windowSamples == 0) {
      std::cerr << "ATTENZIONE: nessun campione nei primi 50 ns in " << in.path
                << "; noiseReduction e filtro RMS non applicati.\n";
    }

    auto* mg = new TMultiGraph();
    auto* legend = new TLegend(0.65, 0.75, 0.88, 0.88);
    legend->SetBorderSize(0);
    legend->SetFillStyle(0);
    int plottedEvents = 0;
    std::vector<int> plottedEventIds;
    std::vector<int> eventsToPlot;
    std::vector<double> maxAmplitudes;

    if (noiseReduction && haveTime && windowSamples > 0) {
      std::map<int, double> maxAmplitudeByEvent;
      const auto measureMaxAmplitude = [&](int event, double& maxAmplitude) {
        if (tree->GetEntry(event) <= 0) {
          std::cerr << "ATTENZIONE: impossibile leggere evento " << event << " da "
                    << in.path << ", salto.\n";
          return false;
        }
        maxAmplitude = -std::numeric_limits<double>::infinity();
        for (int i = 0; i < windowSamples; ++i) {
          const double amplitude = wf[i];
          if (std::isfinite(amplitude))
            maxAmplitude = std::max(maxAmplitude, amplitude);
        }
        return std::isfinite(maxAmplitude);
      };

      for (int offset = 0; offset < nEvents; ++offset) {
        const int event = startEvent + offset;
        if (event >= nEntries) {
          break;
        }
        double maxAmplitude = 0.;
        if (measureMaxAmplitude(event, maxAmplitude)) {
          maxAmplitudes.push_back(maxAmplitude);
          maxAmplitudeByEvent[event] = maxAmplitude;
        }
      }

      if (maxAmplitudes.empty()) {
        std::cout << "Noise reduction ch0 - " << in.label
                  << ": nessun evento valido per il calcolo RMS.\n";
      } else {
        double mean = 0.;
        for (double amplitude : maxAmplitudes) mean += amplitude;
        mean /= maxAmplitudes.size();
        double squaredDeviations = 0.;
        for (double amplitude : maxAmplitudes) {
          const double deviation = amplitude - mean;
          squaredDeviations += deviation * deviation;
        }
        const double rms = std::sqrt(squaredDeviations / maxAmplitudes.size());
        const double threshold = 4. * rms;
        for (Long64_t candidate = startEvent;
             candidate < nEntries && eventsToPlot.size() < static_cast<size_t>(nEvents);
             ++candidate) {
          if (candidate > std::numeric_limits<int>::max()) {
            std::cerr << "ATTENZIONE: indice evento oltre il limite supportato.\n";
            break;
          }
          const int event = static_cast<int>(candidate);
          double maxAmplitude = 0.;
          const auto measured = maxAmplitudeByEvent.find(event);
          if (measured != maxAmplitudeByEvent.end()) {
            maxAmplitude = measured->second;
          } else if (!measureMaxAmplitude(event, maxAmplitude)) {
            continue;
          }
          if (maxAmplitude < threshold)
            eventsToPlot.push_back(event);
        }
        std::cout << "Noise reduction ch0 - " << in.label
                  << " (primi 50 ns): RMS dei massimi = " << rms
                  << " V, soglia = " << threshold << " V; eventi mantenuti = "
                  << eventsToPlot.size() << "/" << nEvents
                  << " richiesti; candidati RMS = " << maxAmplitudes.size() << "\n";
      }
    } else {
      for (int offset = 0; offset < nEvents; ++offset) {
        const int event = startEvent + offset;
        if (event < nEntries)
          eventsToPlot.push_back(event);
        else
          std::cerr << "ATTENZIONE: evento " << event << " fuori range in " << in.path
                    << " (entries = " << nEntries << "), salto.\n";
      }
    }

    for (int event : eventsToPlot) {
      if (tree->GetEntry(event) <= 0) {
        std::cerr << "ATTENZIONE: impossibile leggere evento " << event << " da "
                  << in.path << ", salto.\n";
        continue;
      }
      auto* graph = new TGraph(nSamples);
      for (int i = 0; i < nSamples; ++i) {
        graph->SetPoint(i, haveTime ? t0 + i * dt : i, wf[i]);
      }
      graph->SetLineColor(colors[(event - startEvent) % nColors]);
      graph->SetLineWidth(2);
      mg->Add(graph, "L");
      legend->AddEntry(graph, Form("Evento %d", event), "l");
      plottedEventIds.push_back(event);
      ++plottedEvents;
    }
    if (plottedEvents < nEvents) {
      std::cerr << "ATTENZIONE: in " << in.path << " sono stati plottati "
                << plottedEvents << " eventi su " << nEvents
                << " richiesti (fine file o eventi non leggibili).\n";
    }

    tree->ResetBranchAddresses();
    f->Close();
    delete f;

    if (plottedEvents == 0) {
      delete mg;
      delete legend;
      continue;
    }

    auto* cv = new TCanvas(Form("c_me_file%zu_evt%d_%d", k,
                                plottedEventIds.front(), plottedEventIds.back()),
                           Form("%s - eventi %d-%d - ch0", in.label.c_str(),
                                plottedEventIds.front(), plottedEventIds.back()),
                           900, 600);
    cv->SetGrid();
    mg->SetTitle(Form("%s - eventi %d-%d - ch0;%s;Ampiezza [V]",
                      in.label.c_str(), plottedEventIds.front(), plottedEventIds.back(),
                      haveTime ? "t [ns]" : "sample"));
    mg->Draw("A");
    legend->Draw();
    cv->Update();
    if (save) {
      cv->SaveAs(Form("waveform_file%zu_evt%d-%d_ch0.pdf", k,
                      plottedEventIds.front(), plottedEventIds.back()));
    }
  }
}

void plotWaveforms(int event = 0, bool save = false) {
  PlotSingleEvent(event, save);
}

void plotWaveforms(const char* mode, int number, int startEvent = 0, bool save = false,
                   bool noiseReduction = true) {
  const std::string option = mode ? mode : "";
  if (option == "se") {
    PlotSingleEvent(number, save);
  } else if (option == "me") {
    if (number <= 0 || startEvent < 0 ||
        startEvent > std::numeric_limits<int>::max() - number) {
      std::cerr << "ERRORE: in modalita' me, number deve essere positivo e startEvent non negativo.\n";
      return;
    }
    PlotMultipleEvents(number, startEvent, save, noiseReduction);
  } else {
    std::cerr << "ERRORE: modalita' non valida. Usa \"se\" (singleEvent) o \"me\" (multipleEvents).\n";
  }
}
