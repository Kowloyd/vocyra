# VOCYRA – arhitektura i status implementacije

## 1. Tok signala

```
                ┌─────────────── MIDI in ───────────────┐
                │  MIDI Learn / Program Change           │
                │  Arpeggiator → Phrase Sequencer        │──► MIDI out (VST3/standalone; AU instrumenti ograničeno)
                └──────────────┬─────────────────────────┘
 Audio in ──► mono ──► [Note Editor capture / A-B playback]
                │
                ├─► VoiceProcessor (YIN → korekcija → TD-PSOLA + formant → EQ → dinamika)  ─► Voice ch
                │        └─ deljena PsolaAnalyzer analiza ─► HarmonyEngine (8 PSOLA glasova) ─► Harmony ch (+ send)
                │
                ├─► Vocoder modulator (Parallel: suvi ulaz | Serial/Hybrid: obrađen glas) ─► Vocoder ch
                │        carrier: interni osc (MIDI ili detektovana visina), noise, sidechain, Choir, ceo Vocal Synth
                │
 MIDI ──► SynthEngine (Formant | Choir | Granular | Spectral, Vocal Morph) ─► 4 nezavisne stereo magistrale
                                                                                   │
 Mikser (8 kanala: level, pan, mute, solo, faza, FX send, izlaz Main/Aux1/Aux2) ◄─┘
     └─► FX rack (8 slotova, Serial / Parallel / Hybrid) ─► Dry/Wet ─► Master (gain, širina, limiter, LED meter)
```

* Obrada ide u blokovima od najviše **128 uzoraka**. Na toj brzini radi modulacija, a MIDI se
  deli tačno na uzorak unutar bloka (sample-accurate).
* **Latencija:** TD-PSOLA treba istoriju signala. U Process/Hybrid modu plugin javlja latenciju
  od ≈3,6 perioda najnižeg glasa (≈50 ms na 44,1 kHz) i poravnava sve ostale putanje
  (synth magistrale, suvi ulaz) istim kašnjenjem. Synth (instrument) mod ne pokreće PSOLA
  i javlja latenciju 0. Promena moda menja prijavljenu latenciju, pa neki hostovi traže zaustavljen transport.
* **Spectral vocoder** (STFT 1024) dodaje 1024 uzorka. Kad je uključen, ta latencija se dodaje prijavljenoj,
  a sve ostale putanje miksera (glas, harmony, engine-i, suvi signal) kasne se za isto toliko, pa sve ostaje poravnato.
* Efekti koji su po prirodi spektralni (Spectral Freeze, Spectral Delay) imaju sopstveno STFT kašnjenje
  unutar efekta. To je deo zvuka efekta i ne prijavljuje se hostu. Oversampling distorzije (IIR) dodaje svega nekoliko uzoraka.

## 2. Moduli – šta je urađeno

| Modul | Implementacija |
|---|---|
| Pitch detekcija | YIN sa paraboličnom interpolacijom i zaštitom od oktavnih skokova. U realnom vremenu radi decimirano 2x (4x jeftinije). |
| Korekcija | skala/tonalitet (13 skala + custom 12-bit maska), histereza, brzina (retune), jačina, humanize (sporije na održanim notama), drift korekcija (spora komponenta), prelaz između nota, Natural/Soft/Hard/Robotic/Manual |
| Pitch shift / formant | **TD-PSOLA**: formanti su očuvani po konstrukciji. Formant shift je nezavisan (resampling grain-a). Kontrole Preserve i Size (dužina vokalnog trakta). Kontrolni signali se primenjuju sa istom latencijom kao audio. |
| Karakter glasa | generisani vibrato (rate, depth, delay, variation), breath, brightness, resonance, throat |
| Dinamika glasa | expander/gate, de-esser, kompresor, transient, saturacija |
| Harmony | 8 glasova nad **istom** analizom (bez dupliranja DSP-a). Modovi Fixed / Scale / Chord / MIDI, minimalno pomeranje glasova (voice leading). Po glasu: interval, fine, formant, level, pan, delay, humanize, vibrato, ADSR, send. |
| Vocoder | Classic (16–64 banda, 4. red), Formant (bandovi zgusnuti u 250–3500 Hz), Spectral (STFT cross-synthesis, 1024/75 %), sibilance pass, 8 izvora carrier-a |
| Formant Synth | glotalni izvor (saw/pulse), 5 paralelnih rezonatora (tenor/sopran tabele, Child, Synthetic), morfovanje vokala, custom vokali, tilt, breath |
| Choir | do 12 pod-glasova po noti, male↔female morf, spread, drift, varijacija formanata, gustina |
| Granular | do 48 grain-ova po glasu, sample ili live capture, freeze, reverse, random pozicija/visina, **formant-preserve mod** (pitch-sinhroni grain-ovi), praćenje MIDI visine |
| Spectral / Voice Freeze | harmonijski model + spektralna anvelopa (FFT 4096). Resinteza do 64 parcijala (coupled-form oscilatori), freeze, morph A/B, shift, blur, filtar, harmonic, inharmonic, motion, formant preserve |
| Vocal Morph | equal-power prelaz između 4 engine-a, automatizacija i mod destinacija |
| Alokacija glasova | Poly / Mono / Unison, legato, glide, sustain, krađa glasova (prvo pušteni pa najstariji). **CPU budžet** (Eco/Normal/High) dinamički smanjuje polifoniju kad se slažu skupi engine-i. |
| MIDI / MPE | 16 kanala, pitch bend (1–48), mod wheel, expression, sustain, aftertouch (kanalni i polifoni), MPE per-note bend/pressure/slide, Program Change → factory preset, MIDI Learn i CC mapiranje sačuvano u stanju |
| Arpeggiator | 10 modova, 1/1–1/64 (+ triole), swing, gate, oktave 1–4, dužina, velocity, accent, probability, humanize, 1–32 koraka, hold/latch/retrigger, DAW sync, po koraku 12 traka (on, pitch, gate, vel, accent, vowel, formant, pan, breath, vibrato, send, prob), opcioni MIDI out |
| Phrase sequencer | 32 koraka, promenljiva dužina koraka, note/rest/tie, slide, accent, probability, ratchet 1–4, skip, gate, vel, formant, pan, vokal, **slogovi BA…HO**, transpose, variation, reverse, MIDI trigger, randomize |
| Fonetika | `PhoneticArticulator`: Klatt-ov parametarski model (okluzija, burst na mestu artikulacije, aspiracija, frikacija, nazalni murmur, formantni prelaz od lokusa). **Ovo je sintetička artikulacija, ne sinteza govora.** |
| Efekti | 35 tipova: Compressor, Multiband, Limiter, Gate, De-esser, Param EQ, Resonant Filter, Formant EQ, Chorus, Flanger, Phaser, Ensemble, Tremolo, Auto-Pan, Room/Hall/Plate/Shimmer reverb, Convolution (korisnički IR), Stereo/Ping-Pong/Tape/Multi-Tap delay (sync), Saturation, Distortion, Bit Crusher, Ring Mod, Frequency Shifter (Hilbert), Glitch, Reverse, Granular FX, Spectral Freeze, **Pitch Shifter** (±12 st, dvostruka rotirajuća glava), **Spectral Delay** (kašnjenje po frekvencijskom binu, tilt, feedback, damping), **Texture Generator** (harmonijski grain-ovi iz ulaza + vazdušni šum koji prati anvelopu). Saturation i Distortion rade sa **4x oversampling-om**. Novi tipovi su dodati na kraj liste, pa stari preseti ostaju ispravni. Rutiranje Serial / Parallel / Hybrid (1–4 insert, 5–8 paralelni povrati). Promena tipa nikad ne alocira memoriju. |
| Modulacija | 4 LFO (7 oblika, sync), 2 ENV, Random, Step Seq (16), Arp i Phrase izvori, followers (envelope, pitch, formant), MPE, XY pad, 4 Motion krive. **32 slota** (izvor, destinacija, iznos, polaritet, kriva, on). Prikaz aktivnosti po slotu i prsten oko modulisanog dugmeta. 40 destinacija. |
| Vocal Motion | 4 programabilne krive (do 16 tačaka, DAW sync, 1–16 taktova) mapirane na formant, vibrato, visinu, artikulaciju, stereo, breath i dinamiku |
| Note Editor | Transfer (snimanje sinhronizovano sa hostom) ili import fajla. Offline YIN analiza, segmentacija nota, vibrato, drift i formant statistika. Blob prikaz i kriva visine. Select/move/resize, split, join, delete (mute), kvantizacija visine i vremena, auto-correct, drift/modulation/formant/transition/gain po noti. Undo/redo, A/B, audio→MIDI export. Nedestruktivni offline PSOLA render sa time-map-om (pitch + time stretch) u pozadinskoj niti. Take se čuva kao FLAC, a stanje čuva referencu i edit-e (upozorenje ako fajl nedostaje). |
| Preseti | factory banka + user banka (`Documents/VOCYRA/User Presets`), kategorije, pretraga, favoriti, Save/Save As/Rename/Delete (u kantu), import/export, verzija formata i migracija, reference na sample/IR i upozorenje kad nedostaju. **Preview:** jedan klik privremeno učitava preset (uz opcioni audition akord), a Close ili klik van prozora vraća prethodni zvuk ako preset nije potvrđen sa Load. Preseti čuvaju samo zvuk, bez Note Editor take-a i veličine prozora. |
| GUI | 1200×850 dizajnerska površina, uniformno skaliranje 50–150 % (resizable, fiksni odnos stranica, vektorsko crtanje), 9 tabova, preset bar, LED meterbridge, XY pad, tooltips, MIDI learn meni (desni klik na dugme) |

## 3. Iskrena ograničenja i otvorene stavke

1. **Build:** Linux prolazi (GCC 13, Clang 18). macOS i Windows su pripremljeni (skripte, CI), ali još nisu izgrađeni na tim sistemima. Plugin još nije testiran u hostu (`pluginval`, `auval`, DAW).
2. **Factory preseti:** isporučeno je **64** pažljivo podešena preseta u 8 kategorija iz specifikacije.
   Format i browser podnose ~500. Ostatak je posao zvučnog dizajna; spec izričito zabranjuje
   prazne ili duplirane presete radi broja.
3. **Polifona analiza** (razdvajanje preklopljenih nota, Melodyne DNA nivo) nije implementirana.
   Analiza je monofona, što spec i traži kao primarni tok. Polifoni podsistem je posebna faza:
   multi-pitch estimacija (npr. NMF/HPSS + harmonijsko grupisanje ili naučeni model), maskiranje izvora,
   resinteza po noti i poseban test-korpus.
4. **ARA** nije integrisan. ARA 2 postoji samo u VST3/AU u određenim DAW-ovima (Studio One, Cubase, Logic,
   Reaper, Cakewalk...). Interni Transfer tok radi bez ARA u svakom hostu. Integracija ide kroz
   `juce_add_plugin(... IS_ARA_EFFECT TRUE)` + ARA SDK, kao zaseban plugin variant.
5. **Modulacija je globalna** (blok od 128 uzoraka). Per-voice izvori su: velocity, MPE pressure/slide/bend i extras po noti iz sekvencera.
   Potpuno polifona matrica (po glasu) je sledeći korak.
6. **Fonetika:** Klatt-ov model daje prepoznatljive napade slogova, ali ne razumljiv govor.
   Za realne suglasnike preporučeni su snimljeni fonemi preko Granular engine-a (asset paket).
7. **MIDI out:** radi u VST3 i Standalone. AU instrumenti i neki hostovi ne prosleđuju MIDI iz plugina.
8. Dokument specifikacije se prekida u sekciji 16 („Factory presets…“). Ako postoje sekcije posle toga, nisu obrađene.
9. **Logo** nije isporučen. Dok se ne postavi `Resources/logo.svg` (ili `.png`), GUI prikazuje tekstualni znak.
10. **Dopune iz poslednje runde** (Pitch Shifter, Spectral Delay, Texture Generator, oversampling, kompenzacija latencije
    vocodera, preview preseta, testovi) **nisu kompajlirane**. Prvi build ih mora proveriti.

## 4. Thread-safety pravila

* Audio nit nikad ne alocira i ne zaključava. Obrasci i krive idu kroz `PatternStore` (try-lock kopija).
  Sample-ovi, IR-ovi i renderovani take-ovi idu kroz atomski pointer sa odloženim brisanjem (`SampleSlot`, `PublishedSlot`).
* Analiza i renderovanje Note Editor-a rade u `juce::ThreadPool` niti. Rezultati se preuzimaju na message niti (timer).
* GUI čita samo atomike: metre, aktivnost modulacije, live pitch, trenutni korak.

## 5. Sledeći koraci (predlog)

1. Build na sve tri platforme (CI workflow, ručno pokretanje), ispravke kompajlera, `pluginval` i `auval`.
2. Pokretanje unit testova (`Tests/VocyraTests.cpp`, opcija `VOCYRA_BUILD_TESTS`). Pokrivaju ID-jeve parametara i preseta,
   skale, YIN, PSOLA odnos visine, svih 35 efekata (stabilnost), sva 4 engine-a, 3 moda vocodera, arp, phrase,
   mod matricu i Note Editor (segmentacija + render). Round-trip stanja procesora još nije pokriven.
3. Profilisanje CPU budžeta i kalibracija cena engine-a.
4. Zvučni dizajn ostatka factory banke i fonemski asset paket.
5. ARA i polifona analiza kao zasebne faze.
