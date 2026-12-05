# Sega Rally 2 (PC, 1999) : dossier de recherche pour une recompilation statique

Document de référence pour la partie « recherche » du projet : faits établis sur les binaires, formats, adresses, outils et questions ouvertes. Dernière mise à jour : 22/10/2026.

**Légende**
- ✅ vérifié (code lu, mesure ou test) ;
- 🔶 déduit, très probable mais non prouvé ;
- ❓ ouvert.

**Conventions**
- Toutes les adresses désignent les binaires **d'origine** de la version **européenne** (`*.bak`), sauf mention contraire.
- `FUN_xxxxxxxx`, `DAT_xxxxxxxx` et `LAB_xxxxxxxx` sont les noms automatiques de Ghidra 11.0.3.
- ⚠️ `Jeux/MUSASHI/*.dll` et plusieurs DLL de `Jeux/` sont **patchées**. Pour toute analyse statique, utiliser les `.bak`.

---

## 1. Objectif et décisions

- **Objectif** : porter le jeu sur Switch (libnx) et PS Vita (VitaSDK, vitaGL) par **recompilation statique** x86 → C, avec le moins possible de compréhension manuelle du code de Sega.
- **Décision (couche plateforme)** : recompiler **tout** le code x86, y compris les DLL MUSASHI, et réimplémenter seulement les **API système** : ~90 méthodes DirectX 6 et les fonctions Win32 importées. On ne réimplémente pas l'interface COM de MUSASHI (150 à 300 méthodes propres à Sega, qu'il faudrait comprendre).
- **Le nommage n'est pas nécessaire** : le recompilateur travaille sur les adresses (`MEM32(0x4d6a3c)`). On ne comprend que les adresses où le portage doit intervenir (résolution, chemins, sauvegardes, entrées).
- **Oracle de vérification** : les replays du jeu, qui enregistrent les entrées et sont donc déterministes (section 8).
- Pistes écartées ou secondaires :
  - **décompilation manuelle** : 6 à 12 mois de plus, mais code lisible ; les statistiques restent utiles (section 3.4) ;
  - **émulation** (Box86 ou Wine sur ARM) : trop lente sur Vita.

---

## 2. Sources et environnement

| Élément | Emplacement / valeur |
|---|---|
| Jeu installé (patché) | `Jeux/` ; binaires d'origine en `*.bak` (exe, DLL de menus, `MUSASHI/*.dll.bak`) |
| Version | européenne : MD5 de `SEGA RALLY 2.exe.bak` = `51b3da97c3c73611d3516b65bb684cb5` |
| Patcher | `patch/sr2-patcher-0.9.1.py` (https://github.com/pairomaniac/sr2-patcher) ; `patch/net/MGNetWk.dll` de remplacement |
| CD d'origine | `CD/SegaR2-1.iso`, `CD/SegaR2-2.bin/.cue` |
| Données | `Jeux/BINDATA/` (553 Mo, 3 583 fichiers), `Jeux/music/` (394 Mo de WAV extraits du CD 2) |
| Lancement | Proton, via un raccourci Steam non-Steam ; préfixe `~/.steam/debian-installation/steamapps/compatdata/3526892719/` |
| Journal Proton (`PROTON_LOG=1`) | `~/steam-15147888884639072256.log` (identifiant 64 bits du raccourci, **pas** l'identifiant du préfixe) |
| COM | **sans registre** : `Jeux/MUSASHI/MUSASHI.manifest` (ajouté par le patcher) associe chaque CLSID à sa DLL |
| Configuration | `SR2.CFG` (le patcher remplace le registre par ce fichier : « noregistry »), `SR2_SAVE.DAT` (sauvegarde) |

### Outils du dépôt
| Outil | Usage |
|---|---|
| `tools/sr2replay.py` | décode les replays `.SR2` et `.REP` (en-tête, temps, 5 canaux image par image) |
| `tools/wine_trace_summary.py` | résume une trace Wine (`WINEDEBUG=+ddraw,+dsound,+dinput,+dplay`) : méthodes DirectX appelées et nombre d'appels |
| `tools/ghidra/run.sh` | lance un script Ghidra en mode headless sur un binaire (variables `GHIDRA_HOME`, `JAVA_HOME`, `GHIDRA_PROJ`) |
| `tools/ghidra/DumpAll.py` | décompile toutes les fonctions dans un fichier `.c` (base des analyses ci-dessous) |
| `tools/ghidra/FindRefs.py`, `Dec.py`, `Range.py` | décompile les fonctions qui référencent des chaînes, des adresses données, ou une plage d'adresses |
| `tools/ghidra/Stats.py`, `Fails.py`, `HashFuncs.py` | statistiques de décompilation, échecs, empreintes de fonctions (détection de doublons) |
| `tools/analysis/missing_entries.py` | pointeurs vers du code non reconnus comme fonctions par Ghidra (section 9.1) |
| `tools/analysis/vtables.py` | recensement approximatif des vtables |
| `tools/analysis/dx_guid_refs.py` (+ `dx_iids.txt`) | GUID DirectX réellement référencés par le code |
| `tools/analysis/com_calls.py` | appels COM `(*obj->vtbl[i])(obj, …)` regroupés par objet |

Ghidra 11.0.3 et le JDK 17 avaient été installés dans un dossier temporaire, qui a disparu depuis : **il faut les réinstaller**. Les sorties de `DumpAll.py` ne sont pas conservées et se régénèrent en quelques minutes par binaire.

---

## 3. Binaires

### 3.1 Compilation ✅
- **MSVC 6** (linker 6.0), exe daté du 21/10/1999. **Aucun symbole** ; seul indice : `D:\PROJECT\V005\MGNPC\Release\MGNetwk.pdb`.
- C++ avec RTTI minimal (seulement `.?AVtype_info@@` : **aucun nom de classe**). Pas de protection ni d'obfuscation.
- Aucune instruction exotique dans le jeu : pas de `cpuid`, `rdtsc`, `in`/`out` ni `int`.

### 3.2 Modules ✅
| Module | Rôle | Remarques |
|---|---|---|
| `SEGA RALLY 2.exe` | cœur du jeu : course, physique, HUD, lobby | `.text` ~604 Ko, base 0x400000, **sans relocations** |
| `MSelect`, `Record`, `Champagn`, `ReplayGallery`, `Options`, `MainMode`, `Title`, `AdvTelop`, `SegaLogo`, `VendorLogo`, `spcArcdll`, `PASSWORD`, `miscdll` (.dll) | menus et modes | chargées avec `LoadLibrary` et `GetProcAddress` sur des **noms fixes** (`_ModeSelectInit@4`, `_ModeSelectExec@4`, `_ModeSelectDraw@4`, `CreateCamera`, `WritePassword`, `NagaSp`…) |
| `MSG_E/F/G/I/J/S.dll`, `SR2_MSG.dll` | textes (ressources) | |
| `MUSASHI/*.dll` | moteur maison, **serveurs COM** (n'exportent que `DllGetClassObject`, `DllCanUnloadNow`, `DllRegisterServer`) | voir 3.3 |

- Toutes les DLL ont la base **0x10000000** (sauf `MGNetWk` : 0x6c560000) et **toutes ont une section `.reloc`**. Pour un binaire unique, on leur attribue des bases distinctes et on applique les relocations à la recompilation.
- Au total, environ 2 Mo de code x86.

### 3.3 MUSASHI : CLSID, rôles, dépendances ✅
| DLL | CLSID (manifeste) | Rôle | Dépendances système (`.bak`) |
|---|---|---|---|
| `MGameD3D` | `1A413041-D93C-11D1-8F44-00A0C9697E45` | périphérique d'affichage | **DDRAW** (`DirectDrawCreate`, `DirectDrawEnumerateA`) |
| `MGameGL` | `27AFF141-DA17-11D1-8F44-00A0C9697E45` | « Game Library » graphique (géométrie, au-dessus de MGameD3D) ; **ce n'est pas OpenGL** | KERNEL32, USER32, ADVAPI32 |
| `MGLBackground` | `452593F0-F878-11D2-ADB9-00A0C9A0FB23` | arrière-plans | KERNEL32, ADVAPI32 |
| `MGInput` | `5784B940-F4BC-11D1-A496-0000C02DB0F3` | entrées | **DINPUT** (`DirectInputCreateA`) |
| `MGSound` | `6177AF40-D601-11D1-A496-0000C02DB0F3` | effets sonores | **DSOUND** (ordinal 1) |
| `MGAudio` | `ACEF8F00-D517-11D1-A496-0000C02DB0F3` | musique (CD audio, remplacé par des WAV avec le patch) | WINMM |
| `MGNetWk` | `0D5837F0-3E3C-11D2-924E-00A0C9697E45` | réseau | **DPLAYX** |
| `MGameReg` | `EE799FC0-D56F-11D2-8D16-00105A6B7166` | registre et configuration | ADVAPI32 |
| `MEvent` | `F8743DC0-627C-11D2-BD4E-0000C02DB0F3` | événements | — |
| `MStream`, `SR2.dll` | — | flux, configuration (`SR2.dll` : COMCTL32, SHELL32) | — |

Seules **`MGameD3D`, `MGSound`, `MGInput` et `MGNetWk`** touchent DirectX. Les autres se recompilent telles quelles.

### 3.4 Analyse Ghidra (versions d'origine) ✅
| Binaire | Fonctions | Bibliothèque reconnue | Échecs de décompilation | Instructions | Instr. x87 |
|---|---|---|---|---|---|
| `SEGA RALLY 2.exe` | 2 252 | 413 | 0 | 114 531 | 8 763 |
| `MSelect.dll` | 790 | 235 | 2 | 54 358 | 2 081 |
| `Champagn.dll` | 526 | 44 | 2 | 28 541 | 2 611 |
| `Record.dll` | 474 | 83 | 0 | 29 024 | 1 090 |
| `Options.dll` | 401 | 47 | 1 | 25 069 | 884 |
| `MainMode.dll` | 391 | 42 | 2 | 20 400 | 570 |
| `Title.dll` | 370 | 40 | 2 | 19 769 | 464 |
| `MGameD3D.dll` | 273 | 29 | 0 | 13 327 | 44 |
| `MGSound.dll` | 268 | 42 | 0 | 13 288 | 21 |
| `MGInput.dll` | 280 | 55 | 0 | 11 479 | 0 |
| `MUSASHI/SR2.dll` | 267 | 54 | 0 | 16 844 | 0 |

- Les **9 échecs** ne correspondent qu'à 2 routines du runtime MSVC (le dispatcher x87 de `pow`/`exp`/`log`, qui commence par `FSTCW` / `CMP word ptr [ESP],0x27f`, et un gestionnaire de cas limites `FTST`/`FCHS`), recopiées dans chaque DLL. Ce n'est pas un problème pour un recompilateur, qui traduit instruction par instruction.
- **Doublons** : l'exe et 6 DLL de menus totalisent 5 204 fonctions, dont **2 121 uniques** (174 913 instructions). Les DLL de menus embarquent une bibliothèque commune. Code propre à chaque module : `Title` 17, `Options` 31, `MainMode` 32, `Record` 70, `Champagn` 116, `MSelect` 205, exe 1 216.
- Le pseudo-C est lisible, par exemple `FUN_00491f00`, une spline cubique en `float`.
- ⚠️ **La liste des fonctions de Ghidra est incomplète d'environ 20 %** (section 9.1).

---

## 4. Interface exe ↔ MUSASHI ✅

`CoCreateInstance` est appelé 9 fois dans l'exe : `FUN_00421380` (MGameD3D), `FUN_004215a0` (MGameGL), `FUN_0043ff70` (MGNetWk), `FUN_0046dde0` (MGAudio), `FUN_0046e750` (MGSound), `FUN_0047ee20` et `FUN_0047ef30` ×2 (MGInput, MGameReg), `FUN_00484b20` (MGLBackground). Pointeurs globaux d'interface :

| Global | Objet | Indices de vtable appelés directement (minimum) |
|---|---|---|
| `0x50b118` | MGameD3D | 44 distincts, jusqu'à l'indice 91 |
| `0x50b114` | MGameGL | 39 distincts, jusqu'à l'indice 67 |
| `0x4eac0c` | MGNetWk (CLSID `0D5837F0…`) | 7 |
| `0x50b11c`, `0x50b124` | non identifiés | 3 et 4 |

- MGameGL n'utilise qu'environ 7 méthodes de MGameD3D (indices 47 à 86 sur `DAT_1001274c`).
- Tailles approximatives des vtables côté DLL (`vtables.py`, bornes hautes) : MGameD3D ~230, MGInput ~170, MGNetWk ~120, MGSound ~90, MGAudio ~50.
- Grâce au manifeste COM sans registre, on peut remplacer **une DLL MUSASHI à la fois** (par exemple une version instrumentée) en modifiant `MUSASHI.manifest`, sans toucher à l'exe.

---

## 5. Dépendances système

### 5.1 Win32 ✅
**241 fonctions importées par nom** (tous modules d'origine) : KERNEL32 138, USER32 47, GDI32 18, WINMM 10, ADVAPI32 10, ole32 6 (`CoCreateInstance`, `CoInitialize`, `CoUninitialize`…), IMM32 6, DDRAW 2, COMCTL32 2, SHELL32 1, DINPUT 1. S'y ajoutent les imports par ordinal (DSOUND, WSOCK32 côté exe), DPLAYX (`MGNetWk`) et des chargements dynamiques (`cabinet.dll`, DLL de menus). La liste se régénère avec `objdump -p`.

### 5.2 DirectX : interfaces demandées ✅
GUID réellement référencés par le code (`dx_guid_refs.py`) :
- `MGameD3D` : IDirectDraw4, IDirect3D3 (DirectX 6) ;
- `MGSound` : IDirectSound3DBuffer et IDirectSound3DListener (référencés, mais **jamais appelés**, cf. 5.3) ;
- `MGInput` : IDirectInput2A, GUID_ConstantForce ;
- `MGNetWk` : IDirectPlay4A, IDirectPlayLobby3A.

### 5.3 DirectX : méthodes réellement appelées (trace Wine) ✅
Session de ~3 min 20 (menus et course, clavier, mode fenêtré) sur les **DLL patchées**. **90 méthodes** au total, hors AddRef/Release/QueryInterface.

| Interface | N | Méthodes (par fréquence) |
|---|---|---|
| IDirect3DDevice3 | 16 | SetTransform, DrawIndexedPrimitive, SetRenderState, SetTexture, DrawPrimitive, GetCurrentViewport, SetLightState, SetCurrentViewport, GetRenderState, BeginScene, EndScene, GetTransform, GetCaps, AddViewport, DeleteViewport, EnumTextureFormats |
| IDirect3D3 | 6 | CreateDevice, CreateViewport, CreateLight, CreateMaterial, EnumDevices, EnumZBufferFormats |
| IDirect3DViewport3 / Light / Material3 / Texture2 | 3/1/2/1 | SetViewport2, Clear2, AddLight / SetLight / SetMaterial, GetHandle / Load |
| IDirectDraw, IDirectDraw4 | 8 | CreateSurface, EnumDisplayModes, SetCooperativeLevel (avec **DDSCL_FPUSETUP**), GetDisplayMode, CreateClipper, GetCaps, GetAvailableVidMem, Initialize |
| IDirectDrawSurface4 | 7 | Blt, Lock, Unlock, GetSurfaceDesc, SetColorKey, SetClipper, AddAttachedSurface |
| IDirectDrawClipper | 3 | SetHWnd, GetHWnd, GetClipList |
| IDirectSound | 7 | CreateSoundBuffer, SetCooperativeLevel, GetCaps, Initialize, Get/SetSpeakerConfig, Compact |
| IDirectSoundBuffer | 14 + 6 | secondaires : Play, Stop, Lock, Unlock, Get/SetCurrentPosition, Get/SetFrequency, Get/SetVolume, SetPan, GetStatus, GetCaps, GetFormat ; primaire : SetFormat, Play, Stop, GetCaps, GetFormat, GetVolume |
| IKsPropertySet | 1 | QuerySupport |
| IDirectInput / IDirectInputDevice | 1 + 8 | CreateDeviceEx ; GetDeviceState, Acquire, SetDataFormat, SetCooperativeLevel, SetProperty, EnumObjects, GetCapabilities, GetDeviceInfo |
| Exports | ~4 | DirectDrawCreate, DirectDrawEnumerateA, DirectSoundCreate, DirectInputCreate |

Ce qu'on en retient :
- **Rendu** : pipeline « transformé et éclairé » de Direct3D 6 (matrices, anciennes lumières et matériaux), surtout avec `DrawIndexedPrimitive`. C'est compatible avec un OpenGL à fonctions fixes, ou avec vitaGL sur Vita.
- **Par image** : ~125 `DrawIndexedPrimitive`, ~12 `DrawPrimitive`, ~145 `SetTransform`, ~70 `SetRenderState`, 1 `Blt` (présentation).
- **`Lock`/`Unlock`** ne servent qu'au chargement des textures (933 appels). Il n'y a **pas** d'écriture CPU dans l'image à chaque frame.
- **Pas de son 3D** : seulement du volume, du panoramique, de la fréquence et du streaming.
- **Non couverts par la trace** ❓ : manettes (XInput avec le patch), plein écran (`Flip`), écran partagé, championnat, réseau (DirectPlay), retour de force.

---

## 6. Comportement à l'exécution ✅

| Sujet | Fait | Adresses |
|---|---|---|
| Boucle principale | **pas fixe**. L'horloge ne fixe que le **nombre de pas** de jeu (jusqu'à 5 par image affichée) et l'attente active ; elle n'entre jamais dans la physique | `FUN_004287f0` (tick), `FUN_004287a0` (QPC ou `timeGetTime`), `FUN_00470fd0` (pas de jeu), appelant `FUN_004280a0` |
| Générateur aléatoire | **un seul**, linéaire congruentiel `x = x*0x41C64E6D + 0x3039`, état à `0x4cdc20` **jamais réinitialisé** (valeur initiale dans `.data`) | `FUN_0046b5f0` (entier 15 bits), `FUN_0046b610` (flottant 0..1) ; 22 appelants, surtout dans 0x453000–0x457000 (effets 🔶) |
| Threads de l'exe | un seul, de priorité basse : dégradé de couleurs (interpolation RGB sur 3 palettes à `0x5a2698`) ; il n'appelle pas le générateur aléatoire | `FUN_00428420` → `LAB_00428510`, `FUN_004709d0` (`CreateThread`) |
| Threads des DLL | `MGAudio` (musique), `MStream`, `MGNetWk` | |
| Mémoire | `VirtualProtect` : un seul appelant (`FUN_004699e0`, chargement des voitures, protections de données). **Pas de code généré à l'exécution** | `FUN_0046ccc0`, `FUN_0046cc80` (VirtualAlloc) |
| Démarrage | mutex `SEGA RALLY 2`, `CoInitialize`, bloc de travail de 128 Ko | `FUN_00440370` |
| Exceptions | `RaiseException` seulement dans le runtime C ; `__CxxThrowException@8` n'a **aucun appelant**. Les cadres `ExceptionList` ne servent qu'au nettoyage | on peut ignorer le SEH |
| `setjmp`/`longjmp` | absents | |
| `cabinet.dll` (FDI) | chargé dynamiquement par le chargeur de ressources (`FUN_00476f40` → `FUN_00491a10`), mais aucun fichier `MSCF` dans `BINDATA` | probablement inutilisé 🔶 |
| Autres usages du temps | `timeGetTime`/`GetTickCount` dans 0x431000–0x438000 (lobby) et `FUN_0041f9e0` (affichage des temps) | |

---

## 7. Flottants x87 ✅

| | Code du jeu (0x401000–0x47ffff) | Runtime C (0x480000+) |
|---|---|---|
| `fld`/`fstp DWORD` | ~5 300 | — |
| `QWORD` (double) / `TBYTE` (80 bits) | **0 / 0** | 159 / 85 |
| `fldcw` | **0** | 31 |
| `fsin`, `fcos`, `fsincos`, `fsqrt`, `fpatan` | 9 (0x46b568, 0x479670–0x47a303) | quelques-unes |

- Le jeu **ne stocke que des `float`**. Les seuls écarts possibles viennent des résultats intermédiaires gardés dans les registres x87, et de 9 instructions transcendantes.
- Le jeu demande **`DDSCL_FPUSETUP`**. Sous Windows, le FPU passe alors en précision 24 bits, proche d'un ARM en `float`. **Wine ignore ce drapeau** (« Unhandled flag DDSCL_FPUSETUP, harmless ») et calcule en 53 bits.
- **Test des démos (22/10/2026)** : les démos `.REP`, enregistrées sous Windows en 24 bits, se déroulent normalement sous Proton en 53 bits. **La physique tolère un écart de précision** (observation visuelle) ✅. Le risque x87 est donc faible.
- Recompilateur : un mode `float` reproduit Windows, un mode `double` arrondi au stockage reproduit Wine. Les rendre sélectionnables. Sur ARM :
  - `-ffp-contract=off` (pas de FMA) ;
  - surveiller le flush-to-zero (NEON) ;
  - calculer `sin`/`cos`/`atan2` en `double` puis arrondir en `float`.

---

## 8. Replays (oracle de vérification) ✅

### 8.1 Principe
- `FUN_00444860` enregistre **5 canaux** branchés sur les champs de l'objet manette (remplis par `FUN_00444500`, lecture DirectInput). `FUN_00444a50` les **réinjecte aux mêmes endroits** à la lecture.
- **Un replay ne contient que les entrées** : la physique est recalculée, ce qui montre qu'elle est déterministe.

| Canal | Type | Champ | Contenu |
|---|---|---|---|
| 0 | 3 | `+0x54` | direction s8, −127..127 |
| 1 | 3 | `+0x55` | frein, 0..127 |
| 2 | 3 | `+0x56` | accélérateur, 0..127 (identifié par sa fréquence d'activation) |
| 3 | 1 | `+0x44` | masque de boutons (état) |
| 4 | 1 | `+0x45` | second masque de boutons ❓ rôle des bits |

- Une image par pas de jeu, ~60 Hz. Les 5 canaux décodent **toujours** au même nombre d'images, vérifié sur 32 fichiers.

### 8.2 Codecs
- **Conteneur** (`FUN_00483570` en écriture, `FUN_00483630` en lecture) : `u32 0, u32 n, n × {u32 type, u32 taille}`, puis les données des canaux.
- **Type 3, delta par plages** (`FUN_00483100`/`FUN_00483240`, vtable `0x4a1718`), en partant de 0 :
  - `0xC0 v` : valeur absolue `v` ;
  - `b` avec le bit 7 à 1, suivi de `n` : écart `sext6(b)` pendant `n` images ;
  - `b` avec le bit 7 à 0 : écart `sext6(b)` pour 1 image.
- **Type 1, plages** (`FUN_00482e10`/`FUN_00482eb0`, vtable `0x4a16f8`) : paires `(valeur, nombre)`, nombre de 1 à 255.
- Allocation par blocs de 0x200 octets (0x1FC utiles, `FUN_00482c50`).

### 8.3 Fichiers
**Bloc replay** (`FUN_0044f530`) :
```
+0x00  u32   taille (taille du conteneur + 6 ❓)
+0x04  0x30  réglages de course (copie de [0x50b108]+0x100 ; 1er champ = voiture)
+0x34  0x9C  réglages de partie (copie de [0x50b108]+0x5c)
+0xD0        conteneur
```

**`.SR2`** (sauvegarde utilisateur, `Record.dll!FUN_10008700`, nom `REP_%03d.SR2`, taille `*(buf+0x48) + 0x104`) : un en-tête de 0x100 octets, puis le bloc replay.
- `0x00` : ❓ (8871 pour SALU ; ce n'est pas un nombre d'images) ;
- `0x48` : taille des données ;
- `0x88` : 3 temps de tour (ms) ;
- `0x9C` : 3 × 8 temps intermédiaires (ms, chaque groupe a pour somme le temps du tour) ;
- `0xFC` : meilleur tour.

**`.REP`** (démos, `FUN_0041b720`, `FUN_00417990`, nom `%s.rep`) : réglages à `+0x10`, conteneur à `+0x40`. Il y en a 31 : 19 dans `BINDATA/CAR` (une par voiture) et 12 dans `BINDATA/ADV`.

**Référence** : `Jeux/SALU.SR2`, MUDDY SS1, voiture 28, 3 tours (59 892 / 54 509 / 55 326 ms), 10 335 images, enregistré sous Proton (53 bits).

### 8.4 Usages pour la vérification
1. **Temps** : rejouer un `.SR2` et comparer les 24 temps intermédiaires à ceux de l'en-tête. Aucune instrumentation nécessaire.
2. **Trace d'état** : une DLL injectée écrit l'état des voitures (`CARS` à `0x4d64bc`) à chaque image ; on cherche la première image qui diverge.
3. **Replays synthétiques** : générer des entrées pour couvrir des cas extrêmes.
4. **Couverture** : rejouer les 32 replays avec la table de repli active (section 9.1).

---

## 9. Points d'attention pour le recompilateur

### 9.1 Points d'entrée manquants ⚠️ ✅
`missing_entries.py` : dans l'exe, **1 231 pointeurs vers `.text`** stockés dans `.rdata`/`.data`, dont **566 ne sont pas des entrées de fonction connues de Ghidra**. Pour **510** d'entre eux, l'octet précédent est un remplissage ou un `ret` : ce sont presque sûrement des fonctions (méthodes de vtables, callbacks).
- Exemple : `0x483100` et `0x483240`, les méthodes du codec de replay.
- Dans les DLL : MGameD3D 151, MGInput 106, MGSound 78, MGameGL 63 candidats.
- **À faire** : ajouter ces adresses comme points d'entrée (et les faire analyser par Ghidra), puis garder à l'exécution une **table de repli** qui journalise toute adresse inconnue.

### 9.2 Autres points
- **Appels indirects** : ~440 dans l'exe (vtables, pointeurs de fonction, COM). Ils se traitent avec une table « adresse d'origine → fonction recompilée ».
- **Tables de `switch`** : 0,7 % non résolues, presque toutes dans le runtime C.
- **Flags du CPU** : ne les calculer que là où ils servent, sinon le code est 2 à 5 fois plus lent.
- **Pointeurs 32 bits** :
  - Vita : espace d'adresses à l'identique ;
  - Switch : base ajoutée à chaque accès.
- **Liaison** : bases distinctes et relocations appliquées pour chaque DLL ; `GetProcAddress` et `LoadLibrary` résolus par une table de noms ; activation COM (`CoCreateInstance`) résolue par une table CLSID → fabrique.

---

## 10. Adresses connues (exe européen)

D'après le patcher (non revérifiées individuellement) :
- variables :
  - écran : `WIDTH` 0x4d5e1c, `HEIGHT` 0x4d5e20, `HWND` 0x5088ac ;
  - état du jeu : `RENDERER` 0x50b110, `SETTINGS` 0x50afdc, `RUNNING` 0x4d6a3c, `PAUSED` 0x4d6a6c, `CARS` 0x4d64bc ;
- fonctions : `SETVIEWPORT` 0x46bfd0, `HUDDRAW` 0x429d70, `TREEDRAW` 0x470ff0, `FADEDRAW` 0x46bd80, `PADPOLL` 0x5a1ff0, `SETTER` 0x4219f0. Le patcher contient environ 100 adresses pour 4 versions du jeu (européenne, américaine, DigiCube, Pentium III).

Trouvées dans cette analyse :

| Adresse | Rôle |
|---|---|
| `0x50b108` | structure de la partie en cours (mode à +0x38, réglages à +0x100…) |
| `0x50b114` / `0x50b118` | interfaces MGameGL / MGameD3D |
| `0x50b120` | 🔶 configuration et gestionnaire des entrées (utilisé par `FUN_00444500`) |
| `0x4cdc20` | état du générateur aléatoire |
| `FUN_004287f0` / `FUN_004287a0` / `FUN_00470fd0` | tick d'image / horloge / pas de jeu |
| `FUN_0046b5f0` / `FUN_0046b610` | générateur aléatoire (entier / flottant) |
| `FUN_00444500` | lecture DirectInput → objet manette |
| `FUN_00444860` / `FUN_00444a50` | début d'enregistrement / de lecture d'un replay |
| `FUN_0044f530`, `FUN_0044f6a0` | copie et restauration d'un bloc replay |
| `FUN_0041b720`, `FUN_00417990` | chargement des démos `.REP` |
| `FUN_00483570` / `FUN_00483630` | sérialisation / désérialisation du conteneur de replay |
| `FUN_00421380`, `FUN_004215a0` | création de MGameD3D et de MGameGL |
| `FUN_00440370` | 🔶 `WinMain` ou équivalent (mutex, `CoInitialize`, initialisation, boucle) |
| `FUN_00476f40` | chargeur de ressources (avec chemin FDI) |
| `FUN_00491f00` | spline cubique (exemple de code flottant) |
| `Record.dll!FUN_10008700` | écriture de `REP_%03d.SR2` |

---

## 11. Méthodes de vérification

Du moins cher au plus complet :
1. **Temps des replays** (8.4) : un test de bout en bout qui ne demande rien.
2. **Trace d'état image par image** sous Wine : DLL injectée via une DLL proxy (par exemple `dinput.dll` avec `WINEDLLOVERRIDES="dinput=n,b"`) qui écrit l'état des voitures.
3. **Test par fonction (Unicorn)** : on capture les arguments et la mémoire lue pendant une partie, puis on compare le code x86 d'origine (émulé) et sa traduction C. C'est rapide et automatisable par une IA.
4. **Bout en bout sur PC en SSE** : une version recompilée pour x86-64 a la même sémantique flottante qu'un ARM. On rejoue les 32 replays.
5. **Sur console**, avec les mêmes replays.

Pour automatiser l'exécution du jeu : lancer Wine directement (ou `proton run`) en mode headless (`gamescope --headless` ou `Xvfb`), et passer les menus grâce à la DLL injectée (par exemple `SR2_AUTOREPLAY=n`).

---

## 12. Questions ouvertes et prochaines étapes

| # | Question / tâche | Comment | Priorité |
|---|---|---|---|
| 1 | Confirmer que les replays recalculent la physique | modifier un flottant de physique dans l'exe, rejouer `SALU.SR2` et voir la trajectoire changer (manuel, 15 min) | haute |
| 2 | L'IA des adversaires utilise-t-elle le générateur aléatoire ? | revoir un replay arcade ou championnat avec adversaires et vérifier qu'ils refont la même course ; lire `FUN_00404120`, `FUN_004063b0`, `FUN_00414990` | haute |
| 3 | Coût CPU de la logique (budget Vita) | `perf record` sur le processus Wine pendant une course, puis répartir les échantillons par plage d'adresses (exe, MUSASHI, pilote) | haute |
| 4 | **Prototype** : recompiler une fonction, la substituer dans le jeu sous Wine, vérifier qu'un replay reste synchronisé | valide toute la chaîne | haute |
| 5 | Traces Wine des modes non couverts | manette, plein écran, écran partagé, championnat, réseau | moyenne |
| 6 | Mesure exacte de la sensibilité x87 | forcer `fldcw 0x007F` à chaque image et comparer les 24 temps de `SALU.SR2` | basse |
| 7 | Champs inconnus | en-tête `.SR2` à 0x00, écart de +6 sur la taille du bloc, bits des masques de boutons, globals `0x50b11c`/`0x50b124` | basse |
| 8 | Différences entre les DLL patchées et d'origine | lire le patcher, pour choisir ce qu'on recompile (XInput, affichage) | basse |

---

## 13. Difficulté et estimation

**Difficulté : moyenne (≈ 5–6/10), sans obstacle bloquant identifié.**

| Risque | État |
|---|---|
| Vérification automatique | ✅ replays (entrées seules, pas fixe, 32 parcours) |
| Déterminisme | ✅ pas fixe, un seul générateur aléatoire, pas de thread dans la logique |
| Couche plateforme | ✅ ~90 méthodes DirectX 6 mesurées, plus ~240 fonctions Win32 |
| Code généré ou modifié à l'exécution, exceptions, `setjmp` | ✅ aucun |
| x87 | ✅ risque faible (démos OK sous Wine) |
| Points d'entrée manquants | ⚠️ ~20 % ; se traite automatiquement |
| Performances sur Vita | ❓ non mesurées |

Estimation à plein temps, avec une IA qui écrit l'essentiel du code :
- prototype : 2–4 semaines ;
- recompilateur : 4–8 semaines ;
- Win32 : 2–4 semaines ;
- DirectX → SDL2/GL : 4–8 semaines ;
- débogage jusqu'à une course sur PC : 3–6 semaines ;
- Switch : 2–4 semaines.

**Soit environ 4 à 7 mois jusqu'à la Switch, plus 1 à 3 mois pour la Vita.** À temps partiel, c'est environ le double. Ces chiffres sont des ordres de grandeur : la durée réelle du prototype servira à les recalibrer.
