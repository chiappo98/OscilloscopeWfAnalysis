// ============================================================
// convertWfm.C
//
// Converte un file binario di forme d'onda (export "_Wfm.bin" /
// ".Wfm.bin" di oscilloscopio Rohde & Schwarz) in un file ROOT.
//
// FORMATO DEL BINARIO (little-endian):
//   uint32  bytesPerSample   (4 = float32)
//   uint32  recordLength     (campioni per acquisizione e per canale)
//   float32 dati[...]        canali interlacciati campione per campione:
//           acq0: s0_ch0 s0_ch1 s1_ch0 s1_ch1 ... ; acq1: ...
//
// ASSE DEI TEMPI:
//   Se accanto al file dati c'e' l'header XML dell'oscilloscopio
//   (stesso nome senza "_Wfm"/".Wfm", es. "wire14_500mVin_end.bin"),
//   la macro legge da li' risoluzione e tempo di inizio.
//   Altrimenti usa dt_ns / t0_ns passati come argomento;
//   se dt_ns <= 0 l'asse x e' l'indice di campione.
//
// OUTPUT (file ROOT):
//   TTree "waveforms", una entry per acquisizione:
//     evt          (Int_t)
//     ch0[N], ch1[N], ...  (Float_t, in volt)
//   TProfile "avg_ch0", "avg_ch1", ...  forma d'onda media
//   TParameter<double> "dt_ns", "t0_ns", "nChannels", "recordLength"
//
// USO:
//   root -l -b -q -e 'gSystem->SetBuildDir("processing", kFALSE)' 'convertWfm.C+("wire14_500mVin_end_Wfm.bin")'
//   Gli artefatti ACLiC vengono salvati in "processing"; il file ROOT accanto all'input.
// ============================================================

#include <TFile.h>
#include <TTree.h>
#include <TProfile.h>
#include <TParameter.h>
#include <TString.h>
#include <TSystem.h>

#include <cstdint>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

// Cerca nell'XML un elemento con Name="<name>" e ne legge Value="..."
static bool ReadXmlProp(const std::string& xml, const std::string& name, double& value) {
  const std::regex re("Name=\"" + name + "\"[^>]*?Value=\"([^\"]+)\"");
  std::smatch m;
  if (std::regex_search(xml, m, re)) {
    try {
      value = std::stod(m[1].str());
      return true;
    } catch (...) {
    }
  }
  return false;
}

// Deduce il nome dell'header XML dal nome del file dati
static std::string HeaderFileName(const std::string& dataFile) {
  for (const std::string suffix : {"_Wfm.bin", ".Wfm.bin"}) {
    if (dataFile.size() > suffix.size() &&
        dataFile.compare(dataFile.size() - suffix.size(), suffix.size(), suffix) == 0) {
      return dataFile.substr(0, dataFile.size() - suffix.size()) + ".bin";
    }
  }
  return "";
}

void convertWfm(const char* inFile, const char* outFile = "", int nCh = 2,
                double dt_ns = -1., double t0_ns = 0.) {

  // --- Apertura e header binario ---------------------------
  std::ifstream in(inFile, std::ios::binary);
  if (!in) {
    std::cerr << "ERRORE: impossibile aprire " << inFile << "\n";
    return;
  }
  uint32_t bytesPerSample = 0, recLen = 0;
  in.read(reinterpret_cast<char*>(&bytesPerSample), sizeof(uint32_t));
  in.read(reinterpret_cast<char*>(&recLen), sizeof(uint32_t));
  if (!in || bytesPerSample != 4 || recLen == 0) {
    std::cerr << "ERRORE: header non riconosciuto (bytesPerSample=" << bytesPerSample
              << ", recordLength=" << recLen << "). Supportato solo float32.\n";
    return;
  }
  if (nCh < 1) {
    std::cerr << "ERRORE: numero di canali non valido.\n";
    return;
  }

  // --- Numero di acquisizioni dalla dimensione del file -----
  in.seekg(0, std::ios::end);
  const long long fileSize = in.tellg();
  in.seekg(8, std::ios::beg);
  const long long nSamples = (fileSize - 8) / 4;
  const long long perAcq = static_cast<long long>(nCh) * recLen;
  if ((fileSize - 8) % 4 != 0 || nSamples % perAcq != 0) {
    std::cerr << "ERRORE: " << nSamples << " campioni non divisibili per "
              << nCh << " canali x " << recLen << " campioni. "
              << "Controlla il numero di canali.\n";
    return;
  }
  const long long nAcq = nSamples / perAcq;

  // --- Asse dei tempi dall'header XML, se presente ----------
  const std::string hdr = HeaderFileName(inFile);
  bool timeFromXml = false;
  if (!hdr.empty()) {
    std::ifstream hin(hdr);
    if (hin) {
      std::stringstream ss;
      ss << hin.rdbuf();
      const std::string xml = ss.str();
      double res = 0., xstart = 0., xstop = 0.;
      const bool hasStart = ReadXmlProp(xml, "XStart", xstart);
      const bool hasStop = ReadXmlProp(xml, "XStop", xstop);
      if (ReadXmlProp(xml, "Resolution", res) && res > 0.) {
        dt_ns = res * 1e9;
        timeFromXml = true;
      } else if (hasStart && hasStop && xstop > xstart) {
        dt_ns = (xstop - xstart) / recLen * 1e9;
        timeFromXml = true;
      }
      if (timeFromXml && hasStart) t0_ns = xstart * 1e9;
    }
  }
  const bool haveTime = dt_ns > 0.;
  const double dx = haveTime ? dt_ns : 1.;
  const double x0 = haveTime ? t0_ns : 0.;

  std::cout << "File:            " << inFile << "\n"
            << "Canali:          " << nCh << "\n"
            << "Campioni/acq:    " << recLen << "\n"
            << "Acquisizioni:    " << nAcq << "\n";
  if (haveTime) {
    std::cout << "dt = " << dt_ns << " ns, t0 = " << t0_ns << " ns"
              << (timeFromXml ? "  (da header XML)\n" : "  (da argomenti)\n");
  } else {
    std::cout << "ATTENZIONE: asse dei tempi sconosciuto, x = indice di campione.\n"
              << "            Passa dt_ns (e t0_ns) o metti l'header XML accanto al file.\n";
  }

  // --- File di output accanto all'input -----------------------
  TString outputBase(outFile);
  if (outputBase.IsNull()) {
    outputBase = gSystem->BaseName(inFile);
    if (outputBase.EndsWith(".bin")) outputBase.Remove(outputBase.Length() - 4);
    outputBase += ".root";
  } else {
    outputBase = gSystem->BaseName(outFile);
  }
  TString inputDir = gSystem->DirName(inFile);
  TString outName = inputDir.IsNull() || inputDir == "."
                        ? outputBase
                        : inputDir + "/" + outputBase;
  TFile fout(outName, "RECREATE");
  if (fout.IsZombie()) {
    std::cerr << "ERRORE: impossibile creare " << outName << "\n";
    return;
  }

  // creato sull'heap: alla chiusura e' il TFile a cancellarlo
  auto* tree = new TTree("waveforms", "Forme d'onda oscilloscopio");
  Int_t evt = 0;
  tree->Branch("evt", &evt, "evt/I");
  std::vector<std::vector<Float_t>> wf(nCh, std::vector<Float_t>(recLen));
  std::vector<TProfile*> prof(nCh);
  const char* xTitle = haveTime ? "t [ns]" : "sample";
  for (int c = 0; c < nCh; ++c) {
    tree->Branch(Form("ch%d", c), wf[c].data(), Form("ch%d[%u]/F", c, recLen));
    prof[c] = new TProfile(Form("avg_ch%d", c),
                           Form("Forma d'onda media ch%d;%s;V", c, xTitle),
                           recLen, x0 - 0.5 * dx, x0 + (recLen - 0.5) * dx);
  }

  // --- Lettura e de-interlacciamento -------------------------
  std::vector<float> buf(perAcq);
  for (long long a = 0; a < nAcq; ++a) {
    in.read(reinterpret_cast<char*>(buf.data()), perAcq * sizeof(float));
    if (!in) {
      std::cerr << "ERRORE di lettura all'acquisizione " << a << "\n";
      break;
    }
    for (uint32_t i = 0; i < recLen; ++i) {
      const double x = x0 + i * dx;
      for (int c = 0; c < nCh; ++c) {
        const float v = buf[static_cast<size_t>(i) * nCh + c];
        wf[c][i] = v;
        prof[c]->Fill(x, v);
      }
    }
    evt = static_cast<Int_t>(a);
    tree->Fill();
    if ((a + 1) % 1000 == 0) std::cout << "  " << (a + 1) << " / " << nAcq << "\r" << std::flush;
  }
  std::cout << "\n";

  // --- Scrittura -----------------------------------------------
  fout.cd();
  tree->Write();
  for (auto* p : prof) p->Write();
  TParameter<double>("dt_ns", haveTime ? dt_ns : 0.).Write();
  TParameter<double>("t0_ns", haveTime ? t0_ns : 0.).Write();
  TParameter<int>("nChannels", nCh).Write();
  TParameter<int>("recordLength", static_cast<int>(recLen)).Write();
  fout.Close();

  std::cout << "Scritto: " << outName << "\n";
}
