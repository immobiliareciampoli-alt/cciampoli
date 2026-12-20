# Ciapò Drums 0.2 – Acoustic
Batteria virtuale a due stili: **Bedroom** (cassa profonda, rullante smorzato, ripresa ravvicinata) e **Pop** (kit da studio più incisivo).

69 registrazioni stereo elaborate, 3 livelli di velocity per tutti gli strumenti, due riprese distinte per rullante, rim click, hi-hat, tom e crash del Bedroom; cassa Bedroom e kit Pop hanno un campione per livello. Nessun suono sintetizzato. Il kit Pop usa il mix approvato; la cassa Bedroom è rielaborata da una registrazione acustica DRS.

## Uso
- Suonare via MIDI: C1 (36) kick, D1 (38) snare, C#1 (37) rim click, F#1 (42) closed hat, A#1 (46) half hat, A1 (45) low tom, D2 (50) high tom, C#2 (49) crash. I nomi delle ottave possono differire tra DAW: usare i numeri MIDI.
- Click sui nomi per ascoltare i singoli strumenti.
- Click sulle celle per attivare/disattivare i 16 step. Ogni stile conserva il proprio pattern; Reset ripristina il groove iniziale, Clear lo svuota.
- DAW Sync: il sequencer segue play e tempo della DAW. Preview: ascolto a DAW ferma usando il valore BPM del plugin. Se si suona un MIDI già programmato, lasciare DAW Sync disattivato.
- Mixer individuale, Volume, Room, Human, Swing. I pattern, lo stile e i parametri sono salvati nel progetto della DAW.

## Installazione Mac Intel / Apple Silicon
Chiudere le DAW prima di installare. Aprire il pacchetto .pkg per installare VST3 e AU nelle cartelle di sistema; in alternativa copiare manualmente:
- Ciapo Drums.vst3 in ~/Library/Audio/Plug-Ins/VST3
- Ciapo Drums.component in ~/Library/Audio/Plug-Ins/Components
- Ciapo Drums.app (opzionale) in Applicazioni.
Avviare la DAW e fare una nuova scansione. Logic usa AU; Ciapò Studio può usare VST3. Se macOS segnala uno sviluppatore non identificato, si tratta di una build di prova con firma ad hoc, non notarizzata. Non disabilitare le protezioni di sistema. Se necessario, usare Privacy e Sicurezza per autorizzare il solo file dopo averlo verificato.

## Compilazione
Python 3.12 con numpy, scipy e soundfile; CMake >= 3.22; Xcode / Command Line Tools.
```sh
python3 Assets/prepare_bank.py
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="x86_64;arm64" -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15
cmake --build build --config Release -j 3
ctest --test-dir build -C Release --output-on-failure
```
Il programma di preparazione scarica i campioni dai siti pubblici e verifica i blob originali e l'hash SHA-256 del pacchetto DRS prima di elaborare i file. Il banco viene incorporato nel binario: non occorrono download né percorsi di campioni extra quando si usa il plugin.

## Crediti dei campioni
- Virtuosity Drums — Versilian Studios e Karoryfer Samples, Austin McMahon, CC0 1.0; https://github.com/sfzinstruments/virtuosity_drums 
- DRSKit — DrumGizmo team (Lars Muldjord, Bent Bisballe Nyeng), kit di Jes Eiler / DRSDrums, port SFZ di kinwie, CC BY 4.0; stereo one-shots preparati da Intuzu per Audizer. https://audizer.com/free-drum-kits/drs-kit/ — https://drumgizmo.org/wiki/doku.php?id=kits:drskit
- Quando si pubblica un brano con questi campioni, indicare nei crediti: **Drum samples provided by DrumGizmo.org**.
- Modifiche Ciapò: selezione delle registrazioni, trimming, bilanciamento delle dinamiche, EQ, miscela dei microfoni per Bedroom, variazione di accordatura del campione medio della cassa Bedroom, conversione PCM 16-bit. Licenze complete nella cartella Licenses del pacchetto. Il riferimento audio privato non è incorporato né pubblicato.
- Framework JUCE 7.0.12. Build sperimentale per test personale; prima di una distribuzione commerciale verificare la licenza JUCE applicabile e firma/notarizzazione.
