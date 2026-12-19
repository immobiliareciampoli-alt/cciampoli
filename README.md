# Ciapò Studio 0.4

Prototipo macOS per composizione e umanizzazione MIDI; mixer multitraccia, strumenti ed effetti Audio Units, EQ e compressore, Score a pentagramma con MusicXML e PDF, leggio con accordi suggeriti e testo editabile. Trascrizione vocale opzionale tramite API OpenAI (chiave dell'utente, conferma esplicita, fatturazione separata; nessun brano viene caricato sul repository).

Novità: creazione di progetti e tracce MIDI vuote, modifica diretta delle note dello score tramite doppio clic, aggiunta/eliminazione di note e annullamento, trasposizione delle tracce melodiche, salvataggio/riapertura del progetto .ciapo con mixer e stato AU quando disponibile. Importazione LRC/SRT con offset e assegnazione alle battute secondo la mappa del tempo MIDI.

Build universale Intel e Apple Silicon. Il DMG sperimentale si trova in GitHub Actions dopo la compilazione. Non notarizzato; Kontakt ed effetti vanno installati e verificati sul Mac. VST3 diretto e tracce audio non supportati. Le partiture e gli accordi sono trascrizioni automatiche da revisionare. Non sono incluse le librerie esterne degli strumenti.
