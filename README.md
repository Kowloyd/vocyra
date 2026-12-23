# VOCYRA – Advanced Vocal Processor & Polyphonic Vocal Synthesizer

Cross-platform JUCE 8 / C++20 projekat (jedan izvorni kod za macOS, Windows i Linux).

| Platforma | Formati |
|-----------|---------|
| macOS (Universal: arm64 + x86_64) | VST3, AU, Standalone |
| Windows (x64) | VST3, Standalone |
| Linux (x64) | VST3, LV2, Standalone |
| AAX (opciono) | `-DVOCYRA_BUILD_AAX=ON -DVOCYRA_AAX_SDK_PATH=...` (traži Avid SDK i potpisivanje) |

Jedan binarni plugin pokriva sva tri moda (**Process / Synth / Hybrid**). Plugin je instrument
sa audio ulazom i opcionim sidechain-om. Na AU je registrovan kao *Music Effect* (`aumf`),
pa host šalje i audio i MIDI.

> **Status build-a**
> - **Linux:** build prolazi (GCC 13 i Clang 18, bez grešaka). Izgrađeni su VST3, LV2 i Standalone.
> - **macOS / Windows:** pripremljeno, ali još nije izgrađeno na tim sistemima. Clang provera
>   (isti kompajler koji koristi Xcode) prolazi, ali nije rađena sa Apple SDK-om i libc++.
>   Prvi Xcode build može tražiti sitne ispravke.
> - Plugin još nije testiran u DAW-u, `pluginval` i `auval` nisu pokretani.
> - Poslednje dopune (3 nova efekta, oversampling, kompenzacija latencije vocodera, preview preseta,
>   unit testovi) **nisu kompajlirane ni na jednoj platformi**.

---

## macOS build

Potrebno: **Xcode 14+** (sa Command Line Tools: `xcode-select --install`), **CMake ≥ 3.22**
(`brew install cmake`), git. JUCE 8.0.4 se automatski preuzima pri prvoj konfiguraciji.

```bash
./scripts/build_macos.sh             # Universal (arm64 + x86_64) Release: AU, VST3, Standalone
./scripts/build_macos.sh --install   # + ad-hoc potpis, kopiranje u ~/Library/Audio/Plug-Ins, auval test
./scripts/build_macos.sh --native    # samo arhitektura ovog Mac-a (brže tokom razvoja)
```

Ručno, bez skripte:

```bash
cmake -B build-mac -G Xcode
cmake --build build-mac --config Release
```

Rezultat: `build-mac/Vocyra_artefacts/Release/{AU/VOCYRA.component, VST3/VOCYRA.vst3, Standalone/VOCYRA.app}`.
Skripta proverava (`lipo`) da je svaki binarni fajl Universal.

**AU identitet** (za `auval` i Logic): tip `aumf` (Music Effect), subtype `Vcy1`, manufacturer `Vcyr`.
Ručna provera: `auval -v aumf Vcy1 Vcyr`.

### Distribucija (potpis + notarizacija)
Za deljenje sa drugima macOS traži potpis Developer ID sertifikatom i Apple notarizaciju.
Treba vam Apple Developer nalog. Hardened Runtime je već uključen, a entitlement za mikrofon je u
`scripts/entitlements.plist`.

```bash
xcrun notarytool store-credentials vocyra-notary --apple-id you@example.com --team-id TEAMID   # jednom
DEV_ID_APP="Developer ID Application: Ime (TEAMID)" \
DEV_ID_INSTALLER="Developer ID Installer: Ime (TEAMID)" \
NOTARY_PROFILE=vocyra-notary ./scripts/sign_notarize_macos.sh
```

Rezultat je potpisan i notarizovan `dist/VOCYRA-<verzija>-macOS.pkg` (AU + VST3 + aplikacija).

### Build bez sopstvenog Mac-a
`.github/workflows/build.yml` gradi macOS (Universal), Windows i Linux na GitHub Actions mašinama,
pokreće unit testove, `auval` i `pluginval` i čuva gotove plugine kao artefakte.
Workflow se pokreće **samo ručno**: GitHub → **Actions** → **Build VOCYRA** → **Run workflow**.

---

## Windows / Linux build

```bash
# Windows
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release

# Linux (zavisnosti: libasound2-dev libjack-jackd2-dev libfreetype6-dev libx11-dev
#        libxrandr-dev libxinerama-dev libxcursor-dev libxcomposite-dev libgl1-mesa-dev)
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Artefakti: `build/Vocyra_artefacts/<Config>/{VST3,LV2,Standalone}`.

**Opcije za ograničena okruženja (samo Linux):** `-DVOCYRA_LINUX_X11_COMPAT=ON` koristi priložene
X11 headere kada `-dev` paketi nisu instalirani, a `-DVOCYRA_LINUX_NO_ALSA=ON` gradi bez ALSA-e.
Za build koji ide korisnicima instalirajte pakete i ne koristite ove opcije.

**Ostale opcije:** `-DVOCYRA_ENABLE_LTO=OFF` (brži razvojni build), `-DVOCYRA_COPY_PLUGINS=ON`
(kopira plugine u korisničke foldere posle build-a).

### Unit testovi

```bash
cmake -B build -DVOCYRA_BUILD_TESTS=ON
cmake --build build --target VocyraTests
./build/VocyraTests_artefacts/Release/VocyraTests     # (Xcode: build-mac/VocyraTests_artefacts/Release/VocyraTests)
```

### Logo
Logo nije bio u prilogu (oba priložena fajla su isti GUI koncept). Svoj originalni logo
stavite kao **`Resources/logo.svg`** (preporučeno, oštar na svakoj skali) ili `Resources/logo.png`.
CMake ga automatski ugrađuje, a GUI ga crta bez izobličenja, sa očuvanim proporcijama.
Dok ga nema, prikazuje se privremeni tekstualni znak „VOCYRA“.

---

## Struktura

```
Source/
  Core/        Params (≈675 parametara, mod-matrix destinacije), MidiLearn, zajednički tipovi
  DSP/         PitchDetector (YIN), Psola (deljena analiza + shifteri), VoiceProcessor,
               HarmonyEngine (8 glasova), Vocoder (Classic/Spectral/Formant), Effects (35 tipova, 8 slotova)
  Synth/       SynthEngine (4 engine-a, alokacija glasova, MPE), Formants, PhoneticArticulator,
               SharedSources (sample, live capture, spektralni snapshot)
  Sequencing/  Arpeggiator, PhraseSequencer, Modulation (LFO/ENV/Random/Step/Motion + 32-slot matrica)
  Editor/      NoteEditorModel (undo/redo, capture, A/B), AudioAnalysis, OfflineRenderer (PSOLA + time map)
  Presets/     PresetManager (factory + user bank, favoriti, pretraga, import/export, migracija verzija)
  GUI/         LookAndFeel, Widgets, PitchEditor, Pages (9 tabova), PluginEditor (skaliranje 50–150 %)
  PluginProcessor.*   routing, mikser, latencija, master, stanje
scripts/              build_macos.sh, sign_notarize_macos.sh, entitlements.plist
.github/workflows/    CI build za macOS / Windows / Linux + auval / pluginval
build-support/        X11 headeri za Linux okruženja bez -dev paketa
Tests/                unit testovi (VocyraTests)
docs/ARCHITECTURE.md  tehnička arhitektura, ograničenja i roadmap
```

Detalji implementacije, odluke i otvorene stavke su u **`docs/ARCHITECTURE.md`**.
