# Waveform tools: conversione e visualizzazione

Due macro ROOT per lavorare con le forme d'onda salvate in binario dall'oscilloscopio (export `_Wfm.bin` / `.Wfm.bin`, formato Rohde & Schwarz):

| File | Cosa fa |
|---|---|
| `convertWfm.C` | Converte un file binario `_Wfm.bin` in un file ROOT con un TTree di forme d'onda |
| `plotWaveforms.C` | Legge due o più file ROOT convertiti e sovrappone le forme d'onda di un singolo evento, una canvas per canale |

Requisiti: ROOT 6.

---

## 1. `convertWfm.C`: binario → ROOT

### Uso

```bash
root -l -b -q -e 'gSystem->SetBuildDir("processing", kFALSE)' 'convertWfm.C+("wire14_500mVin_end_Wfm.bin")'
```

Argomenti (tutti tranne il primo sono opzionali):

| Argomento | Default | Significato |
|---|---|---|
| `inFile` | — | File binario di input |
| `outFile` | `""` | Nome del file ROOT di output, salvato accanto all'input. Se vuoto: stesso nome dell'input con estensione `.root` |
| `nCh` | `2` | Numero di canali salvati nel file |
| `dt_ns` | `-1` | Passo di campionamento in ns (usato solo se manca l'header XML) |
| `t0_ns` | `0` | Tempo del primo campione in ns (usato solo se manca l'header XML) |

Esempio con tutti gli argomenti:

```bash
root -l -b -q -e 'gSystem->SetBuildDir("processing", kFALSE)' 'convertWfm.C+("in_Wfm.bin", "out.root", 2, 0.2, -50.)'
```

Gli artefatti di compilazione ACLiC (`.d`, `.so`, `.pcm`) vengono creati in `processing/`. Il file `.root` viene invece creato nella stessa cartella del file binario di input; se `outFile` include un percorso, viene usato solo il suo nome.

### Formato del file binario

Little-endian:

```
uint32   bytesPerSample   (4 = float32; è l'unico formato supportato)
uint32   recordLength     (campioni per acquisizione e per canale)
float32  dati...          (in volt)
```

I canali sono **interlacciati campione per campione**, e le acquisizioni sono una dopo l'altra:

```
acq 0:  s0_ch0  s0_ch1  s1_ch0  s1_ch1  ...  s999_ch0  s999_ch1
acq 1:  s0_ch0  s0_ch1  ...
```

Il numero di acquisizioni si ricava dalla dimensione del file. Se il numero totale di campioni non è divisibile per `nCh × recordLength`, la macro si ferma: di solito vuol dire che `nCh` è sbagliato.

### Asse dei tempi

Il file `_Wfm.bin` contiene **solo i campioni**. Il passo di campionamento e il tempo di inizio stanno nell'header XML che l'oscilloscopio salva insieme ai dati, con lo stesso nome senza `_Wfm` (es. `wire14_500mVin_end.bin`).

Come viene ricavato l'asse dei tempi, in ordine di priorità:
1. se l'header XML è nella stessa cartella, la macro legge da lì `Resolution` (oppure `XStart`/`XStop`) e `XStart`;
2. altrimenti usa `dt_ns` e `t0_ns` passati come argomento;
3. se non c'è nessuno dei due, l'asse x è l'**indice di campione** e la macro stampa un avviso.

> I nomi dei campi XML (`Resolution`, `XStart`, `XStop`) non sono ancora stati verificati su un header reale.

### Contenuto del file ROOT

| Oggetto | Tipo | Contenuto |
|---|---|---|
| `waveforms` | `TTree` | Una entry per acquisizione |
| ↳ `evt` | `Int_t` | Numero dell'acquisizione |
| ↳ `ch0[N]`, `ch1[N]`, … | `Float_t[N]` | Campioni del canale, in volt (N = `recordLength`) |
| `avg_ch0`, `avg_ch1`, … | `TProfile` | Forma d'onda media di ogni canale |
| `dt_ns`, `t0_ns` | `TParameter<double>` | Asse dei tempi (0 se sconosciuto) |
| `nChannels`, `recordLength` | `TParameter<int>` | Struttura dei dati |

`ch0`, `ch1`, … seguono l'ordine in cui i canali compaiono nel file, che non corrisponde necessariamente a CH1, CH2, … dell'oscilloscopio.

Accesso rapido ai dati:

```cpp
root -l wire14_500mVin_end_Wfm.root
waveforms->Draw("ch1:Iteration$", "evt==0", "L")   // un evento
avg_ch1->Draw()                                    // media
```

---

## 2. `plotWaveforms.C`: confronto tra file, evento per evento

### Configurazione

I file da confrontare sono **scritti nel codice**, all'inizio dello script, ciascuno con un'etichetta per la legenda:

```cpp
const std::vector<InputFile> kFiles = {
    {"wire14_500mVin_end_Wfm.root", "wire14 end"},
    {"wire14_500mVin_start_Wfm.root", "wire14 start"},
    // {"altro_file_Wfm.root", "etichetta"},
};
```

### Uso

```bash
root -l 'plotWaveforms.C(42)'              # evento 42, a schermo
root -l 'plotWaveforms.C(42, true)'        # salva anche i PDF
root -l -b -q 'plotWaveforms.C(42, true)'  # solo PDF, senza grafica
root -l 'plotWaveforms.C("se", 42)'        # singleEvent: evento 42
root -l 'plotWaveforms.C("me", 10, 42)'    # multipleEvents: 10 eventi da 42 a 51
root -l 'plotWaveforms.C("me", 10, 42, true)' # salva un PDF per file
root -l 'plotWaveforms.C("me", 10, 42, false, false)' # disattiva noiseReduction
```

| Argomento | Default | Significato |
|---|---|---|
| `mode` | — | `"se"` per `singleEvent`, `"me"` per `multipleEvents` |
| `number` | — | In modalità `se`, numero dell'evento. In modalità `me`, quanti eventi plottare per file |
| `startEvent` | `0` | In modalità `me`, evento iniziale incluso |
| `save` | `false` | Se `true` salva i grafici in PDF: un PDF per canale in `se`, uno per file in `me` |
| `noiseReduction` | `true` | In `me`, calcola per ogni file l'RMS dei massimi di `ch0` nei primi 50 ns e plotta solo gli eventi con massimo `< 4 × RMS`. Passa `false` per disattivare calcolo e filtro |

Le chiamate precedenti `plotWaveforms(event)` e `plotWaveforms(event, true)` continuano a funzionare e selezionano un singolo evento.

### Cosa fa

- Apre ogni file in `kFiles` e legge l'evento richiesto (o l'intervallo di eventi) dal TTree `waveforms`.
- Riconosce da solo i canali presenti (`ch0`, `ch1`, …) e la loro lunghezza.
- In modalità `se`, crea una canvas per canale e sovrappone una curva per file.
- In modalità `me`, usa solo `ch0` e crea una canvas per file con gli eventi selezionati sovrapposti; la legenda identifica ciascun evento.
- In modalità `me`, `noiseReduction` calcola separatamente per ogni file il massimo di `ch0` nei primi 50 ns sui primi `number` eventi candidati, stampa a terminale l'RMS (deviazione standard) della distribuzione e plotta gli eventi con massimo strettamente inferiore a `4 × RMS`. Se alcuni candidati sono esclusi, continua con gli eventi successivi finché ne ha plottati `number`. Se raggiunge la fine del file prima, avvisa e plotta quelli disponibili.
- Se manca `dt_ns`, il filtro non è applicabile: viene mostrato un avviso e si plottano gli eventi in sequenza senza filtraggio.
- I colori distinguono i file in `se` e gli eventi in `me` (8 colori, poi si ripetono).
- L'asse x è in ns se il file contiene `dt_ns`, altrimenti è l'indice di campione.

Le situazioni anomale vengono segnalate senza interrompere lo script:
- file mancante o senza TTree → il file viene saltato;
- evento fuori range in `se` → quel file viene saltato; in `me` viene saltato solo l'evento fuori range;
- file con l'asse dei tempi in ns mescolati a file senza → avviso, perché le curve non sono confrontabili sull'asse x.

---

## Flusso di lavoro tipico

```bash
# 1. Conversione (meglio con l'header XML nella stessa cartella)
root -l -b -q -e 'gSystem->SetBuildDir("processing", kFALSE)' 'convertWfm.C+("wire14_500mVin_end_Wfm.bin")'
root -l -b -q -e 'gSystem->SetBuildDir("processing", kFALSE)' 'convertWfm.C+("wire14_500mVin_start_Wfm.bin")'

# 2. Aggiornare kFiles in plotWaveforms.C con i file .root prodotti accanto agli input

# 3. Confronto di un evento
root -l 'plotWaveforms.C(0)'
```
