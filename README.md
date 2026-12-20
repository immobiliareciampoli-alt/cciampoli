# Ciapò Studio 0.9.10 — Multitrack Export Edition

Prototipo macOS per composizione MIDI, piano roll, Score, MusicXML e PDF, accordi e testo, mixer multitraccia e Audio Units. Progetti .ciapo con MIDI originale e modificato, mixer, stato AU quando disponibile e supporti audio incorporati.

0.5: importazione WAV/AIFF/MP3/M4A mono o stereo, player per traccia con waveform, mix e offset in secondi, registrazione del microfono e bounce WAV 24 bit in tempo reale. Audio non time-stretched, max 200 MB e 16 tracce audio, 32 tracce complessive. Il tempo MIDI e l'audio usano una mappa temporale comune con possibile latenza di dispositivo. Trascrizione OpenAI facoltativa con conferma e API key; testo temporizzato LRC/SRT. Nessun materiale personale viene caricato sul repository.

Build universale Intel e Apple Silicon. Il DMG sperimentale si trova in GitHub Actions dopo la compilazione. Non notarizzato; Kontakt ed effetti vanno installati e verificati sul Mac. VST3 diretto non supportato. Le partiture e gli accordi sono trascrizioni automatiche da revisionare.

0.7 — Arrangement & Score Edition: menu contestuali, zoom verticale
per traccia ed orizzontale, selezione di intervalli, split, cut/copy/paste,
duplicate, move e trim, undo. Audio editabile non distruttivamente tramite
regioni, con clipboard per traccia sorgente. MIDI edits sulle note, non
sull'automazione dei controller. Layout score spazioso adattivo, beaming
e quantizzazione visiva del ritmo facoltativa.

0.7: mixer and FX stability, stereo channel routing, live solo/mute, signal-based regression tests.

0.8: per-track mixer controls, serial AU chains, automatic play restoration after graph changes, stereo recording, audio drag-and-drop and undo selection.

0.9: optional multichannel mixer with live meters, shared region editor, track order and icons, timestamped vocal lyrics alignment.

0.9.1: adjustable track, arrangement and inspector pane widths using native draggable dividers; reset from Vista.

0.9.2: approved Ciapò logo in the top-right toolbar, custom app/Dock and mounted installer volume icon.

0.9.3: direct piano roll note drawing, note-on/off preview through the selected Audio Unit, drag pitch/time, resize, deletion, optional snap, pitch scrolling and undo/project persistence.

0.9.4: separate left/right waveform lanes derived from source-channel peaks; mono clips clearly labelled with identical dual-mono waveforms.

0.9.5: comandi di traccia compatti con rotativi Volume e Pan, M/S, FX; metronomo sincronizzato al tempo del progetto, escluso dall’esportazione WAV; clic sul BPM per stimare il tempo della regione audio selezionata e cambiare la griglia e la velocità MIDI. La stima è indicativa, può confondere tempo doppio/metà; non modifica la velocità dei file audio.


0.9.6: righe di traccia sincronizzate con l’arrangiamento e selezione grafite; riconoscimento vocale a intervalli brevi, con alternativa Apple online esplicita e annullamento. I servizi effettivi richiedono test sul Mac dell’utente.

0.9.7: Piano roll a selezione libera, modifica multipla, velocity grafica e numerica, quantizzazione con forza/swing/terzine/durata, e render offline del master con WAV 16/24 bit, AIFF 24 bit, M4A AAC e MIDI. I plugin di terze parti devono supportare il rendering offline.

0.9.8: ascolto della nota reale cliccando la velocity, modifica verticale e disegno continuo della dinamica lungo la corsia, forbici a trascinamento con anteprima e un solo annulla per gesto.

0.9.9: sincronizzazione tempo in entrambe le direzioni, time stretch audio con AVAudioUnitTimePitch e punti manuali per variazioni di BPM. Il render genera nuove copie audio interne (l’originale non cambia); annullabile. I punti si indicano in secondi assoluti e beat, con stima BPM come punto di partenza.
Mixer 0.9.9: righe compatte, fader volume e pan orizzontali, master orizzontale, meter stereo orizzontali, palette grafite e salvia. La stessa mappa audio si può applicare agli stem simultanei.

0.9.10: selezione libera di più corsie nell’arrangiamento (rettangolo, Cmd/Ctrl-clic, Shift e Cmd-A), export in tutti i formati per master, traccia attiva, selezione o stem separati. Gli stem condividono inizio e durata; la selezione esporta anche tracce momentaneamente mute senza cambiare il mixer. Per spostare audio in Arrangiamento: Option-trascina.
