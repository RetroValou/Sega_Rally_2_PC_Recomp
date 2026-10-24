# SEGA Rally Championship 2 (PC, 1999) — fiche de recompilation statique

Ce document rassemble tout ce qui est utile pour une **recompilation statique** de *SEGA RALLY 2* PC. Il est tiré de l'archive `sr2-patcher-main` (« SR2 Patcher », licence MIT, `pairomaniac/sr2-patcher`), qui fait tourner le jeu sur un PC moderne en **patchant les binaires d'origine** : l'exe, les DLL et quelques fichiers de données. Le patcher n'est pas une réimplémentation. Il a en revanche demandé de rétro-ingénierer une grande partie du jeu, et c'est cette connaissance qui est résumée ici.

**Fiabilité des informations.** Sauf mention contraire, les adresses, offsets, structures et comportements viennent de la documentation du dépôt (`docs/GAME.md`, `MAP.md`, `NOTES.md`, `WIDESCREEN.md`, `GAMEPAD.md`, `NETWORK.md`, `asm/README.md`, `net/README.md`) et des tables de `sr2-patcher.py`. Ils ont été lus par l'auteur avec pefile/capstone/unshield et vérifiés sur le jeu en cours d'exécution (Wine, Proton, Windows 10/11). Je ne les ai pas revérifiés sur les binaires, que l'archive ne contient pas. Les passages marqués **[Suggestion]** sont mon analyse, pas une information du dépôt.

> Les adresses sont celles du **build européen Pentium III** (image base `0x400000` pour l'exe, `0x10000000` pour les DLL). La section 3 donne la correspondance avec les trois autres builds.

---

## Sommaire

1. [Vue d'ensemble de l'architecture](#1-vue-densemble-de-larchitecture)
2. [Builds, hashes et lignées de l'exe](#2-builds-hashes-et-lignées-de-lexe)
3. [Correspondance des adresses entre builds](#3-correspondance-des-adresses-entre-builds)
4. [Disposition de l'exe](#4-disposition-de-lexe)
5. [Les DLL : écrans et Musashi](#5-les-dll--écrans-et-musashi)
6. [Démarrage, fichiers et configuration](#6-démarrage-fichiers-et-configuration)
7. [Boucle de jeu et timing](#7-boucle-de-jeu-et-timing)
8. [Rendu (MGameD3D / MGameGL)](#8-rendu-mgamed3d--mgamegl)
9. [Entrées (MGInput)](#9-entrées-mginput)
10. [Audio (MGSound / MGAudio)](#10-audio-mgsound--mgaudio)
11. [Réseau (MGNetWk)](#11-réseau-mgnetwk)
12. [Formats de fichiers et assets](#12-formats-de-fichiers-et-assets)
13. [Carte des adresses de l'exe](#13-carte-des-adresses-de-lexe)
14. [Bugs et particularités du binaire d'origine](#14-bugs-et-particularités-du-binaire-dorigine)
15. [Inventaire des patchs](#15-inventaire-des-patchs)
16. [Implications pour une recompilation statique](#16-implications-pour-une-recompilation-statique)
17. [Ce qui reste inconnu](#17-ce-qui-reste-inconnu)
18. [Outils et méthodes réutilisables du dépôt](#18-outils-et-méthodes-réutilisables-du-dépôt)
19. [Où lire quoi dans l'archive](#19-où-lire-quoi-dans-larchive)

---

## 1. Vue d'ensemble de l'architecture

Le jeu est écrit sur **MUSASHI**, un middleware de Sega fait de **serveurs COM in-process**. Il est lié avec VC6 (linker 6.0) et fait du x86 32 bits pur.

```
SEGA RALLY 2.exe        coquille : boucle principale, loader de fichiers, glue Musashi,
        │               lobby réseau, écrans de résultats et de records
        │
        ├── DLL d'écran (chargées par nom, 4 exports _XxxInit/Exec/Draw/End@4)
        │     SegaLogo, VendorLogo, Title, MSelect, MainMode (la course), Options,
        │     Record, ReplayGallery, AdvTelop, Champagn (podium), PASSWORD ...
        │
        ├── MUSASHI\*.dll   serveurs COM (CoCreateInstance par CLSID)
        │     MGameD3D   DirectDraw 4 / Direct3D 3  (DX6)
        │     MGameGL    « MUSASHI Graphic Library » : le renderer 3D (pas de l'OpenGL)
        │     MGLBackground  ciel et mer
        │     MGInput    DirectInput (DINPUT.dll)
        │     MGSound    DirectSound (DSOUND.dll)
        │     MGAudio    audio CD via MCI (WINMM)
        │     MGNetWk    DirectPlay (DPLAYX.dll)
        │     MGameReg, MEvent, MStream   registre / internes
        │
        └── DLL utilitaires : SR2_MSG.dll (textes), miscdll.dll (CheckKatmai...),
              spcArcdll.dll (archives Sega), PASSWORD.dll, cabinet.dll (FDI, par nom)
```

Points structurants :

- **Ni l'exe ni les DLL d'écran n'importent DirectX.** Tout le graphisme, le son, les entrées et le réseau passent par les DLL Musashi, via des **vtables COM**. C'est la couture naturelle pour une recompilation (voir §16).
- Les imports de l'exe sont du Win32 classique, plus `ole32` (`CoInitialize`, `CoCreateInstance`) et `WINMM` (`timeGetTime`).
- **L'exe n'est jamais relocalisé** (adresses absolues fixes à `0x400000`). Les DLL, elles, sont relocalisées au chargement.
- `MainMode.dll` (la course) **ne touche jamais le réseau** : c'est l'exe qui appelle son Exec et fait lui-même les envois et réceptions autour de cet appel (`0x417d87`).
- Le jeu simule à **60 Hz fixe**, sans `Sleep` ni `timeBeginPeriod`. Il attend en spin sur `QueryPerformanceCounter` (§7).
- Les trois builds CPU (x87 / SSE / 3DNow!) **calculent la physique différemment**. Replays et netplay ne sont pas compatibles entre eux. Le patcher ne traite que le build **Pentium III (SSE)**.

---

## 2. Builds, hashes et lignées de l'exe

`data1.cab` (InstallShield 5) contient le build de base (x87) et deux groupes de remplacement : *PentiumIII Modules* (SSE) et *AMD Modules* (3DNow!). Chaque groupe remplace les mêmes six fichiers : `SEGA RALLY 2.exe`, `AdvTelop.dll`, `Champagn.dll`, `MSelect.dll`, `MUSASHI\MGameGL.dll` et `MUSASHI\MGLBackground.dll`. Le build de base a une disposition différente (`.rdata` de `0x93590`, pas de section `MGAMEMAT`), et ses adresses ne sont pas cartographiées.

### Les quatre exes (ceux que le patcher reconnaît)

Le patcher fait correspondre chaque exe par son MD5 ; les trois builds non australiens sont la variante Pentium III. Pour l'australien, le dépôt ne précise pas explicitement quelle variante CPU correspond au fichier de 1 754 624 octets.

| Build | Disque (Redump) | Taille | MD5 | Linké | `.text` | Version cab |
| --- | --- | --- | --- | --- | --- | --- |
| **Européen** | EI-1183-1 | 1 469 952 | `51b3da97c3c73611d3516b65bb684cb5` | 21 oct 1999 | `0x936ca` | `0x01000004` |
| **Américain** | 40924-0919 | 1 472 000 | `90d1f25110781707a888475ca37e9240` | 3 oct 2000 | `0x9367a` | `0x01005100` |
| **Australien** (= Japonais Sega HCJ-0145) | MK-85078-40 | 1 754 624 | `84c95aed1b8cd8402fcff98f1687df7b` | 3 juin 1999 | `0xd2c9a` | `0x01005100` |
| **Japonais DigiCube / MediaKite** | DWRPD-00081 | 1 469 952 | `5c0242443ea289d3d461b15eddb63388` | 29 nov 1999 | `0x936ba` | `0x01000004` |

- **Européen** : référence de tout le dépôt. C'est exactement l'exe de la mise à jour japonaise UPDATE250 (v2.0.0.8).
- **Américain** : un relink de l'européen. `.data1` ajouté, `.data` plus long de `0x100`, et un mode 1024x768 derrière le flag `0x4efa1c`.
- **Australien** : la première version (2.0.0.2), plus ancienne que toutes les mises à jour. Elle contient **259 Ko de code en plus**, un test Windows 9x, pas de `LAUNCH.EXE`, et seulement l'anglais et le japonais. Elle a ses propres versions de `AdvTelop`, `Champagn`, `MSelect`, `MainMode`, `Options`, `Record`, `ReplayGallery`, `SegaLogo`, `Title`, `miscdll`, `MGAudio` et `MGInput`.
- **DigiCube / MediaKite** : l'exe européen recompilé cinq semaines plus tard (2.0.0.9). Deux fonctions sont recompilées : `0x442180` grandit de `0x20`, `0x443de0` rétrécit de `0x30`, et tout ce qui suit `0x444130` est décalé de **−0x10**, pointeurs `.rdata` compris. Une valeur par défaut de `MYDATA` (`0x5b4d48`) passe de 1 à 3. Il n'y a pas de `VendorLogo.dll` sur le disque, et le loader en `0x4533e8` laisse alors les cinq points d'entrée à zéro, ce qui saute l'écran.

Versions de l'exe, dans l'ordre : 2.0.0.2 (australien, HCJ-0145), 2.0.0.6, 2.0.0.7, 2.0.0.8 (européen, UPDATE250), 2.0.0.9 (DigiCube), 2.0.1.1 (américain). La version 2.0.1.0 n'a jamais été vue.

> **[Suggestion]** Pour une première cible de recompilation, prenez l'**exe européen P3** : c'est le plus documenté, il est identique à UPDATE250, et toutes les autres versions s'y rattachent par de petits écarts. L'américain est un relink, l'européen est donc une bonne base de comparaison.

### DLL (identiques dans les quatre builds sauf mention)

| Fichier | Taille | MD5 (européen) | Remarque |
| --- | --- | --- | --- |
| `MUSASHI\MGameD3D.dll` | 86 016 | `201a9cc68096231eebcd602a65b7af6e` | identique partout |
| `MUSASHI\MGameGL.dll` | 601 600 | `3d095385ece996088381dd77a0f5f954` | |
| `MUSASHI\MGLBackground.dll` | 579 584 | `e7cc2a9f084a39c6f119fa1a1d769e30` | |
| `MUSASHI\MGAudio.dll` | 57 344 | `b05b9c8e84e8a5b051045e48ea9d6bab` | l'australien a un build différent |
| `MUSASHI\MGSound.dll` | 86 016 | `a9698c1d866a34cd632c8d6e7e8f5fbb` | identique partout |
| `MUSASHI\MGInput.dll` | 90 112 | `7aa0b3aede10fd247835ad346c2ecee8` | l'australien : `594a3435…`, plus ancien |
| `MUSASHI\MGNetWk.dll` | 121 344 | `0a9f86f51aa5b864bb56340cacd2b4a5` | identique partout |
| `Options.dll` | 767 488 | `25c523277608e7cf2491ee8c67dd7fce` | l'australien a son propre build |
| `Title.dll` | 637 952 | `b1c6ea70b15cc41752c630ae0fb0cf0c` | idem |
| `ReplayGallery.dll` | 792 576 | `f0db027aa72f43d146859eaef51d74f0` | idem |
| `Record.dll` | 1 146 880 | `55c64552367b99ad246b7b3b3dbd5fa1` | |
| `AdvTelop.dll` | 636 928 | `977dd8801a281e987c4503c9fb2f8778` | |
| `Champagn.dll` | 699 392 | `b8dbfe718eef561f12c99223ba7b9ec4` | |
| `MSelect.dll` | 1 137 152 | `1e6f713c39efb1558c79b795754d6e3a` | |

`MainMode.dll` (la course) n'est pas dans la table de fingerprints du patcher. Il n'est jamais patché.

Les tables complètes des quatre builds, avec leurs MD5, tailles et sites, sont dans `BUILDS` (`sr2-patcher.py`, lignes 59 à 256).

### Mises à jour officielles de Sega Japon

UPDATE231 (exe 2.0.0.6), UPDATE232 (`MGAudio` seul), UPDATE240 (exe 2.0.0.7), UPDATE250 (exe 2.0.0.8). Aucune n'est sortie pour les versions anglaises. Leur `PATCH.exe` choisit l'exe par `supcpu.txt` (1, 4, 2 ou 7) et le tag CPU de `FileDescription`. Les exes 2.31 et 2.40 sont de la lignée australienne (1,75 Mo). C'est UPDATE250 qui introduit le code plus compact de l'européen. Détails dans `docs/GAME.md`, *Sega's updates*.

---

## 3. Correspondance des adresses entre builds

Chaque ligne de `BUILDS` contient les empreintes de 15 fichiers, les sites de patch (offsets fichier), les slots d'import et les adresses lues par les stubs. **Toute instruction patchée a les mêmes octets dans les quatre exes, aux opérandes près.**

Adresses utiles (VA ou offset fichier selon la colonne) :

| Élément | Européen | Américain | Australien | DigiCube |
| --- | --- | --- | --- | --- |
| Test du disque (offset fichier) | `0x267c0` | `0x26a80` | `0x4b420` | `0x267c0` |
| Scan des lecteurs du loader (offset fichier) | `0x7572e` | `0x75b5e` | `0xb4dbe` | `0x7571e` |
| `HANDLER` (gestionnaire de saisie texte) | `0x41fe20` | `0x41feb0` | `0x43fb50` | `0x41fe20` |
| `RESUME` (reprise du son) | `0x46e260` | `0x46e480` | `0x4ad790` | `0x46e250` |
| `GAMED3D` (interface MGameD3D) | `0x50b118` | `0x50b218` | `0x575ae8` | `0x50b118` |
| `HWND` | `0x5088ac` | `0x5089ac` | `0x57327c` | `0x5088ac` |
| `WIDTH` (`HEIGHT` = +4) | `0x4d5e1c` | `0x4d5f0c` | `0x52dc1c` | `0x4d5e1c` |
| `LOCKDESC` (`dwRGBBitCount` en `+0x54`) | `0x4e6878` | `0x4e6968` | `0x53fd88` | `0x4e6878` |
| `MODE` (mode de résolution courant) | `0x4d5e54` | `0x4d5f44` | `0x52dc50` | `0x4d5e54` |
| `SETTINGS` (objet de jeu) | `0x50afdc` | `0x50b0dc` | `0x5759ac` | `0x50afdc` |
| `HIRES` (flag 1024x768) | — | `0x4efa1c` | — | — |

Règles de conversion :

- **DigiCube** : adresse européenne **moins `0x10`** pour tout le code après `0x444130`. Pour les adresses de code avant `0x442180`, c'est l'européenne. Toutes les adresses de données sont les européennes.
- **Américain** : l'adresse du jeu est décalée, mais son contenu est identique. La table d'imports diffère d'un seul slot (`GetLogicalDriveStringsA`).
- **Australien** : table d'imports entièrement réorganisée. Les huit slots lus par les patchs bougent tous.
- **Offset fichier ↔ VA dans `.text`** : `offset = VA − 0x401000 + 0x400` (américain : `−0x600`).
- **DLL Musashi** : sections brute et virtuelle coïncident, donc `offset = VA − 0x10000000`.
- **`MGameGL`, `Title`, `Options`, `ReplayGallery`** : `.text` en RVA `0x1000` pour l'offset brut `0x400`, donc `offset = VA − 0x10000c00`.

---

## 4. Disposition de l'exe

Exe européen P3, image base `0x400000`, **point d'entrée `0x488b46`**.

| Section | VA | Taille virtuelle | Offset brut | Taille brute |
| --- | --- | --- | --- | --- |
| `.text` | `0x401000` | `0x936ca` | `0x400` | `0x93800` |
| `.rdata` | `0x495000` | `0x12df0` | `0x93c00` | `0x12e00` |
| `.data` | `0x4a8000` | `0xf91bc` | `0xa6a00` | `0x29400` |
| `STATUSDA` | `0x5a2000` | `0xaad` | `0xcfe00` | `0xc00` |
| `METERDAT` | `0x5a3000` | `0x10323` | `0xd0a00` | `0x10400` |
| `MYDATA` | `0x5b4000` | `0x3faf` | `0xe0e00` | `0x4000` |
| `ALIGN16D` | `0x5b8000` | `0x15a6` | `0xe4e00` | `0x1600` |
| `MGAMEMAT` | `0x5ba000` | `0x80000` | `0xe6400` | `0x80000` |
| `.rsrc` | `0x63a000` | `0x980` | `0x166400` | `0xa00` |

- `MGAMEMAT` (512 Ko, accessible en écriture) est le **buffer de travail SSE**. Elle n'existe que dans le build P3.
- `.rsrc` : icône, accélérateurs, version. **Pas de manifest** : le patcher en écrit un externe (voir §5).
- `.rdata` : les IAT, la table dxguid (217 GUID, partagée avec toutes les DLL d'écran), les CLSID Musashi en `0x49e078`–`0x49ed78`.
- Les patchs ajoutent une section `.sr2` (« l'annexe », `0x63b000`) : c'est l'endroit où vivent tous les stubs. Il n'y en a pas dans l'exe d'origine.

---

## 5. Les DLL : écrans et Musashi

### 5.1 DLL d'écran

Chacune exporte `_XxxInit@4`, `_XxxExec@4`, `_XxxDraw@4`, `_XxxEnd@4` (le podium utilise `Init/Exec/Draw/Quit/CreateCamera`).

| DLL | Écran |
| --- | --- |
| `SegaLogo.dll`, `VendorLogo.dll` | logos |
| `Title.dll` | titre |
| `MSelect.dll` | sélection de mode, de voiture, etc. |
| `MainMode.dll` | **la course** |
| `Options.dll` | options |
| `Record.dll`, `ReplayGallery.dll` | records, replays |
| `AdvTelop.dll` | bandeau du mode attract |
| `Champagn.dll` | podium |
| `SR2_MSG.dll` | chaînes (une par langue : `MSG_E/F/G/I/J/S.dll`, copiée en `SR2_MSG.dll`) |
| `miscdll.dll` | `CheckKatmai`, `CheckCab`, `CheckUK` |
| `spcArcdll.dll` | lecteur d'archives Sega (`ReadArchiveFile`, `GetCmpFileList`) |
| `PASSWORD.dll` | `WritePassword`, écran du mot de passe marketing |

Les DLL d'écran embarquent **leur propre copie** du code client du loader, de la table dxguid et du client de MGSound. C'est pourquoi un correctif du son des menus doit vivre dans `MGSound.dll` et non dans l'exe.

### 5.2 Serveurs COM Musashi

| CLSID | DLL | Importe | Rôle |
| --- | --- | --- | --- |
| `{1A413041-D93C-11D1-8F44-00A0C9697E45}` | `MGameD3D.dll` | `DDRAW.dll` | DirectDraw/Direct3D (DX6 : `IDirect3D3`, `IDirectDrawSurface4`, « Direct3D HAL ») |
| `{27AFF141-DA17-11D1-8F44-00A0C9697E45}` | `MGameGL.dll` | — | renderer 3D (« MUSASHI Graphic Library ») |
| `{452593F0-F878-11D2-ADB9-00A0C9A0FB23}` | `MGLBackground.dll` | — | ciel et mer |
| `{5784B940-F4BC-11D1-A496-0000C02DB0F3}` | `MGInput.dll` | `DINPUT.dll` | entrées |
| `{6177AF40-D601-11D1-A496-0000C02DB0F3}` | `MGSound.dll` | `DSOUND.dll` | son (créé aussi par chaque écran) |
| `{ACEF8F00-D517-11D1-A496-0000C02DB0F3}` | `MGAudio.dll` | `WINMM.dll` | CD audio via MCI, volume via le mixer |
| `{0D5837F0-3E3C-11D2-924E-00A0C9697E45}` | `MGNetWk.dll` | `DPLAYX.dll` | réseau DirectPlay (IID de l'objet réseau : `{0D5837F1-…}`) |
| `{EE799FC0-D56F-11D2-8D16-00105A6B7166}` | `MGameReg.dll` | `ADVAPI32` | registre (`Software\%s\%s`) |
| `{F8743DC0-627C-11D2-BD4E-0000C02DB0F3}` | `MEvent.dll` | — | interne |
| `{08A33BE0-61C6-11D2-BD4E-0000C02DB0F3}` | `MStream.dll` | — | interne |

L'exe crée huit de ces serveurs par CLSID. Les deux derniers sont créés en interne. Les neuf sites `CoCreateInstance` de l'exe vont de `0x421399` à `0x484b84`.

`MUSASHI\SR2.dll` est la page de réglages du lanceur (COMCTL32). Le jeu ne l'utilise pas.

### 5.3 Enregistrement COM et chargement

- Sans enregistrement, **tous les `CoCreateInstance` échouent**. L'installateur d'origine lançait `LAUNCH.exe -musashi`. Le patcher le remplace par un **manifest d'application externe** (`SEGA RALLY 2.exe.manifest`, l'exe n'en embarquant pas) qui dépend de l'assembly `MUSASHI`, plus `MUSASHI\MUSASHI.manifest` avec un `comClass` par DLL. Cela fonctionne sous Wine, Proton et Windows 10. Le même manifest déclare le processus `dpiAware`.
- COM charge les DLL Musashi avec `LOAD_WITH_ALTERED_SEARCH_PATH` : elles cherchent leurs dépendances dans **leur propre répertoire**, jamais celui de l'exe. Un `ddraw.dll` de remplacement va donc dans `MUSASHI\`, et un `D3DImm.dll` à côté de l'exe.
- **MGameReg** : l'ouverture (`0x10001420`) est un `RegCreateKeyExA(HKLM, "Software\%s\%s")`. L'exe l'appelle en `0x47ef5e` avec `"SEGA"` et `"SEGA RALLY 2"`, et passe l'objet à l'init de MGInput (`0x47ef9e`). Cette clé ne sert qu'à la configuration des contrôleurs. Le jeu la lit seulement, et écrit les valeurs du joueur 1 au premier lancement.

---

## 6. Démarrage, fichiers et configuration

### 6.1 Contrat d'installation

Au démarrage, l'exe fait trois choses :

1. **`0x427450`** : ouvre `SR2.CFG` à côté de l'exe (`GetModuleFileNameA`). **Le fichier doit exister.**
2. **`0x4274e0`** : `GetLogicalDrives`, puis pour chaque lecteur `GetDriveTypeA == DRIVE_CDROM`, `GetVolumeInformationA` donnant le label **`SEGARALLY2`**, puis ouverture de `X:\DISKID.2`. Retourne l'indice du lecteur ou −1.
3. **`0x4273c0`** : enrobe l'étape 2. Sur −1, `MessageBox` « insérez le disque » (chaîne 2 ou 3 de `SR2_MSG.dll` selon la présence de `SR2.CFG`). Retourne 0 si trouvé.

**Le test de processeur** (`0x444be0`) fait `LoadLibrary("MISCDLL.DLL")` et `GetProcAddress("CheckKatmai")`, et attend 1. `CheckKatmai` (`miscdll.dll` `0x10001020`) vérifie que CPUID existe, que `CPUID(1).EDX & 0x02808001 == 0x02808001` (FPU, MMX, FXSR, SSE) et qu'une instruction SSE s'exécute sous SEH. Pas de test de vendeur ni de famille. Tout x86 depuis 1999 passe, donc aucun patch.

**Le test de carte** (`0x426ea0` puis `0x427240`) parcourt les entrées énumérées par MGameD3D (`0x2c0` octets chacune) et choisit celle dont le nom correspond à la chaîne `display` de `SR2.CFG`. Il avertit si la mémoire vidéo libre est inférieure à 4 000 000 d'octets ou si les bits `0x1800` de `+0x34` sont absents. Si le bit 0 est absent, il retourne −1 (« No 3D capability »).

**Le test Windows 9x** (australien seulement, `0x44bfb0`) affiche « Please run on Windows 9x. » sauf si `GetVersionExA` donne `dwPlatformId == 1`.

### 6.2 `SR2.CFG` (100 octets, bloc d'origine)

Lu en bloc dans le bloc de réglages en `[0x50afe0]` (`0x427740`) et réécrit à l'arrêt (`0x427880`).

| Offset | Champ |
| --- | --- |
| `0x00` | nom du périphérique DirectDraw (`display`). `0x426ec0` le cherche dans la liste énumérée et met le bloc à zéro s'il est introuvable |
| `0x20` | cinq DWORD. `+0x28`, `+0x2c` et les bits 1-2 de `+0x30` sont des flags de capacité recalculés à chaque démarrage depuis la mémoire vidéo (seuils `0x426fb8`–`0x4270ac`). Le reste vient de `LAUNCH.EXE` |
| `0x40` | (via `settings+0x40`) 1 ou 2, utilisé comme multiplicateur de budget de frame (`[0x4b2354]`, lu en `0x41754b`) |
| `0x50` | choix 640x480 / 800x600. Le loader bascule sur `BINDATA\800x600\` quand `[[0x50afdc]+0x50] == 1` (`0x476512`) |
| `0x58` | copie du `+0x54` du bloc vivant |
| `0x5c` | **flag disque** (grise les menus quand il vaut 0) |
| `0x60` | langue d'après `GetUserDefaultLangID` (`0x4272b0`) : 0 japonais, 1 anglais UK/NZ/IE, 2 autre anglais, 3 français, 4 espagnol, 5 allemand, 6 autre |

Les réglages en jeu sont dans **`SR2_SAVE.DAT`**, un fichier obfusqué (routine en `0x44f710`). Sa structure au-delà de la table des enregistrements n'est pas documentée.

Avec le patch `noregistry`, le bloc d'origine va dans `SR2.DSP` et `SR2.CFG` devient un fichier texte (sections `[Display]`, `[Network]`, contrôles).

### 6.3 Le loader de fichiers

`0x476260` construit l'objet loader (`+0x108` : dossier de l'exe ; `+0x4` : racine du disque de jeu, vide si absent). `0x476a50` ouvre un fichier en trois essais, dans l'ordre :

1. fichier loose : `<dossier exe>BINDATA\<dir>\<fichier>` (chemin construit en `0x4764e0`)
2. cabinet local : `<dossier exe>BINDATA\<dir>.CAB` (`0x476780`)
3. cabinet du disque 2 : `<disque>BINDATA\<dir>.CAB`

Les cabinets sont lus avec `cabinet.dll` (FDI). **Un fichier loose l'emporte toujours** : on peut donc surcharger n'importe quel asset en le posant sur le disque. Une installation complète n'ouvre jamais le CD pour les données.

Formats de chemin (`0x4cf1f8`–`0x4cf304`) : `%sDISKID.2`, `%sBINDATA\%s\%s\%s`, `BINDATA\%s%s`, `.CAB`. Fonctions : `0x476b50` (fichier loose), `0x476bb0` (via cabinet). `0x476ef0` retourne le premier octet de la racine du disque. `0x476f00` retourne le dossier de l'exe.

### 6.4 `RallyDebug.ini`

Lu en `0x427c01`. Section `[DebugSettings]`, clés `DebugInfo`, `CourseCollision`, `CarCollision`, `CPUCar`, `Course`. `DebugInfo` va en `0x5a2688`, que rien ne lit. L'overlay `Total:%5dKB Used:%5dKB Free:%5dKB Quality:%s FPS:%2d TPF:%5d` (`0x428140`) ne se dessine que si un `DebugDLL.DLL` exportant `NagaSp` est chargé, et son seul site d'appel (`0x428107`) est sur la branche prise quand le flag est **à zéro**. Il est **inatteignable en retail** : reste des builds de debug.

### 6.5 Configuration de contrôles

Dans `SR2.CFG` texte, par action et par joueur, avec les deux zones mortes et `Vibration = 70` (voir `docs/GAMEPAD.md`, *The store*).

---

## 7. Boucle de jeu et timing

**Le jeu simule à 60 Hz** et se cadence lui-même dans `0x4287f0` (la « porte de frame »), appelée chaque frame par `0x4280a0` entre le pas de simulation et le dessin.

- Init (`0x427eef`) prend `QueryPerformanceFrequency / 60` comme budget, stocké en `+0x24` de l'objet timer. `+0x28` dit si QPC est disponible. `0x4287a0` lit le compteur, avec `timeGetTime` en repli. **Pas de `Sleep`, pas de `timeBeginPeriod`.**
- Chaque frame :
  1. présente (`MGameD3D +0x80`) ;
  2. si plus de *n* budgets se sont écoulés depuis la dernière sortie, exécute des pas de simulation supplémentaires **sans dessin**, jusqu'à quatre (`0x428897`) ;
  3. tourne en **spin** sur le compteur jusqu'à `écoulé > n × budget` (`0x4288f0`) ;
  4. pose `last = now`, de sorte que le dépassement n'est pas reporté.
- *n* vaut `[0x4b2354]`, c'est-à-dire 1 ou 2, d'après `settings+0x40` de `SR2.CFG`.
- Le test de rattrapage est strict : `écoulé > pas × budget`. **Tout ce qui retient un `Present` ne serait-ce qu'une fraction de frame coûte un pas de simulation de plus** et un budget de spin supplémentaire. La présentation ne doit donc pas attendre le vblank.
- Dans le jeu d'origine, en exclusif 640x480@60, le `Flip(DDFLIP_WAIT)` bloquait sur le vblank, et le spin ne servait que de secours.

Les quatre flags qui conditionnent la porte :

| Flag | Sens |
| --- | --- |
| `0x4d6a3c` | en cours |
| `0x4d6a6c` | en pause (menu du bouton Start, `0x41932d` ; le Present est sauté aussi) |
| `0x5a2660` | DLL de debug |
| `0x4d6930` | rattrapage permis. L'objet de transition à deux frames de classe `0x49b138` (`0x41a9e0`) l'efface à son premier tick et le remet à son second, qui construit la scène suivante |

Sites : le Present est en `0x428835` (`push eax; call [ecx+0x80]`), le test de rattrapage en `0x4288a6`, la sortie en `0x42890b`.

**Mesures notées par l'auteur** (diagnostic `frametrace`, sous Windows) : le travail du jeu prend 1 à 2 ms par frame, le blit 0,2 ms, et le spin tout le reste. Un seul rattrapage par run, au départ de la course. Avec des textures *managed*, cent rattrapages par run et des chargements de 200 à 500 ms : c'est pourquoi les textures managed ne sont pas utilisées.

### Boucle d'une frame (résumé)

```
0x4280a0 :  step()  →  0x428000  →  gate 0x4287f0 ( present, catch-up steps, spin à 1/60 s )  →  draw
```

---

## 8. Rendu (MGameD3D / MGameGL)

### 8.1 Séparation 2D / 3D

- **2D** : tous les sprites, textes et HUD sont de la **géométrie pré-transformée, FVF `0x1c4`, en pixels 640x480**, envoyée directement à `DrawPrimitive` par six méthodes de `MGameD3D` :

| Entrée vtable | Adresse | Dessin |
| --- | --- | --- |
| `+0xb4` | `0x10005120` | quad |
| `+0xb0` | `0x100050d0` | triangle |
| `+0xb8` | `0x10004fe0` | liste |
| `+0xc4` | `0x10005170` | liste indexée (texte du HUD de course depuis `0x429f11`) |
| `+0xbc` | `0x10005030` | strip |
| `+0xc0` | `0x10005080` | fan |

- **3D** : `MGameGL` envoie de la géométrie **non transformée** (FVF `0x1e2` ou `0x112`, `0x1000d970`). C'est le device qui transforme, avec les matrices posées par MGameGL. Tout dessin FVF `0x1c4` est donc de la 2D, quelle que soit l'entrée.

### 8.2 Initialisation de MGameD3D

`Init(struct)` en `0x10002090`. L'exe construit la structure en `0x4214f0` (à `0x4d5e18`) : hwnd, 640, 480, 16 bpp, 120 textures, format −1, « Direct3D HAL », flag plein écran en `+0x2c`. La suite des étapes (chacune stocke son HRESULT en `0x10011fc4` et sort sur échec) :

1. `0x10002df0` / `0x10002d80` : `DirectDrawCreate` puis `IDirectDraw4`
2. `0x100024b0` : `IDirect3D3` (avec `+0x30` comme nombre de textures)
3. `0x10002eb0` : vérification de mode (`EnumDisplayModes` pour largeur, hauteur et profondeur, `E_FAIL` en `0x10002ef7` si absent)
4. `0x100025d0` : niveau coopératif et mode ou fenêtre
5. `0x10003520` : surface primaire, back buffer (`0x100036c0` pour la version fenêtrée) et clipper
6. `0x10003840` : viewport et caps. `0x100022e0` : Z-buffer (`0x10002ab0`) et device (`0x10003080`)
7. `0x100071e0` : table de textures ; `0x10005fe0` : viewport (rappelé à chaque frame) ; `0x10003320`

Côté exe, la mise en route du D3D est en `0x421330` (`0x421380` crée MGameD3D, `0x421450` efface et présente trois fois, `0x4215a0` crée MGameGL).

Chemins plein écran et fenêtré :

- **Plein écran** : `SetCooperativeLevel(EXCLUSIVE|FULLSCREEN|ALLOWREBOOT|FPUSETUP)`, `SetDisplayMode(640, 480, 16)`, présentation par **`Flip`**.
- **Fenêtré** (flag `+0x2c` à 0) : `AdjustWindowRectEx` et `MoveWindow`, `SetCooperativeLevel(NORMAL|FPUSETUP)`, primaire au format du bureau avec clipper, back buffer 3D hors écran ; présentation par **`Blt`** du back buffer vers le client rect (`0x10004d50`, depuis `0x10004d7b`). La classe de fenêtre est `WS_POPUP` (`0x426b25`).

### 8.3 Textures

- Chaque texture est une surface **en mémoire système** (`0x10004530`, caps `0x1800`) plus une jumelle **en mémoire vidéo** (`0x10003ff2` ; descripteur depuis `0x10003e70`, caps `ALLOCONLOAD|TEXTURE|VIDEOMEMORY`, plus `NONLOCALVIDMEM` en AGP quand le flag matériel `0x1001253c` le dit), remplie par `IDirect3DTexture2::Load` (`0x100043f0`), avec libération de la copie système en cas de succès (`0x10004385`).
- Formats énumérés en `0x10003cf0` dans des slots de 32 octets à `0x10012594` : 0 P8, 1 X1R5G5B5, 2 R5G6B5, 3 A1R5G5B5, 4 A4R4G4B4, 5 P4, 6-10 DXT, 11 X8R8G8B8, 12 RGB 16 bits. Défaut choisi dans la liste `0x1000f79c`, index retenu en `0x10012740`, flag « not 565 » en `0x1001273c`.
- **Les données de texture sont en 1555 avec le bit 15 à 1 pour les pixels opaques.** Copie telle quelle pour une cible 555 (`0x10004af0`), expansion pour une cible 565 avec bit 15 supprimé (`0x10004bb0`).
- **Color key `{0,0}`** sur chaque texture (`SetColorKey(DDCKEY_SRCBLT)`, `0x100046ce` et `0x100043d1`).
- Un recompilateur qui réimplémente ceci doit se rappeler que le noir opaque est `0x8000` en X1R5G5B5. Voir §14.

### 8.4 Modèles et ordre de dessin

- Les `.mdl` sont décrits en §12.3. Les noeuds de transformation ne sont appliqués **que par l'exe** (roues `0x47e450`, carrosserie `0x44bba0` avec la table de LOD en `0x4bc398`, phares `0x44c320`).
- `Draw` de la voiture : `0x44b0c0` (voiture du joueur), `0x442b30` (adversaire). Il dessine roues, lueurs, kit, puis carrosserie, tous sous un seul push de la matrice de la voiture (`+0x128`).
- Le ciel et la mer de la course sont dessinés en `0x448c70` (ciel sur (0, 0, 640, 256), mer sur (0, 256, 640, 480)). Fichiers `.SKY` et `.SEA` chargés en `0x462b80`, objets `MGLBackground` créés en `0x462e10`. Classe de la mer en `0x49dca4`, update `0x4633b0`, draw `0x463500`. Le plan du sol est construit par `MGLBackground` en `0x100030a0` à partir de la focale et du centre du renderer, et dessiné en strips 2D en `0x10003de0`.
- État de dessin de la course : `0x4187b0` (passe de scène `0x418b00`, viewport complet par `0x46bfd0`, HUD `0x429d70` appelé en `0x418ab1`), puis le dessin de l'arbre racine `0x470ff0` en `0x4280f2`, qui porte le lac et le noeud de fondu (`0x426930` → `0x46bd80`, le quad de fondu du renderer).
- Fin de course : sous-état 8 de l'état de course (`0x419af0`, scène `0x418f30`, générique en `0x48656c`).

### 8.5 API de MGameGL utile à connaître

Entrées de vtable ou méthodes identifiées :

| Méthode | Adresse | Rôle |
| --- | --- | --- |
| `SetViewport` | `0x100037c0` | rectangle et centre de projection |
| `SetPerspective` | `0x10003870` | focale = largeur / (2·tan(fov/2)), angle horizontal. L'angle de la course est 84,375°, posé en `0x421819` comme 15360 en 65536èmes de tour |
| `SetCentre` (`+0x38`) | `0x100039e0` | centre seul |
| Rect seul (`+0x34`) | `0x10003370` | aucun appelant vu |
| Getter de paramètres (`+0x48`) | `0x100033f0` | ids 4, 7, 8 (focale, centre) |
| Projection écran (`+0x78`) | `0x10003a80` | projette un point |
| Projection inverse (`+0x7c`) | `0x10003ae0` | |
| Champ de vision (`+0x114`) | — | appelé par le wrapper `0x46bf90` de l'exe |

Les rects que le jeu pose sont tous exprimés en 640x480 (table `0x4b12f0` : plein, haut 0-224, bas 256-480). `MSelect` pose le viewport et la perspective du choix de voiture directement sur le renderer, et `Champagn` pose sa propre perspective.

MGameGL a ses propres flottants de taille (`0x100128d8`, `0x100128d4`), initialisés une seule fois à 640x480. La taille réelle est celle de MGameD3D (`0x100123fc`/`0x10012400`).

### 8.6 Résolution et mode

- Réglage stock : un DWORD de l'objet de jeu, `settings+0x50`, valant 0 ou 1. Une douzaine de sites de l'exe le lisent comme un booléen. Les DLL d'écran aussi.
- Le **setter de mode** `0x4219f0(mode)` stocke le mode en `0x4d5e54`, écrit 640x480 ou 800x600 dans la structure d'init (le build américain a aussi 1024x768 derrière `0x4efa1c`), puis ré-initialise le renderer, les textures (`0x421450`), le viewport et la projection (`0x4216a0`). `0x451e8f` force le mode 0 pour les écrans de course (4 à 0xe) : **la course est toujours en 640x480 dans le jeu d'origine**.
- L'écran de changement d'écran est en `0x451e8a`.

### 8.7 Ce que le patcher a dû faire pour du 16:9 / 32:9

Intéressant comme liste des hypothèses « 640x480 » du moteur (détail dans `docs/WIDESCREEN.md`) :

- La 2D est mise à l'échelle **par la hauteur** dans une boîte 4:3 centrée, avec trois exceptions : les fonds tuilés (quads de 128 px ou moins qui touchent un bord) sont prolongés jusqu'aux bords, les écrans-images (`.bg`) reçoivent des bandes latérales faites de l'image elle-même, et le HUD de course est ancré à un cadre 16:9.
- Les six méthodes de dessin 2D copient leurs sommets dans un tampon de 2048 sommets avant de les mettre à l'échelle.
- Pour la 3D, l'angle devient `2·atan(tan(a/2) · (W/H) / (4/3))` : le FOV vertical reste celui du 4:3 et la largeur en plus montre davantage de scène.
- **Windows (DirectDraw natif)** : `IDirect3D3::CreateDevice` échoue avec `DDERR_INVALIDOBJECT` (`0x88760082`) dès qu'un back buffer dépasse **2048** de côté. Wine et dgVoodoo n'ont pas cette limite.
- Le lac de la course *Mountain* est construit par `MGLBackground` à partir de la focale et du centre fournis par le getter. Sur une image large, `y − cy` devenait négatif et tous les z dépassaient 1 (1,10 à 1,18 à 5120x1440, contre 0,97 à 1,00 en 640x480), ce que wined3d rejette.

---

## 9. Entrées (MGInput)

### 9.1 Modèle

L'init de l'exe (`0x47eff0`) crée une config par joueur, nommée `"0"` ou `"1"` (`+0xc`), attache le clavier et la charge par `Persist` (vtable `+0x30`, `0x10007510` ; flags : bit 0 sauvegarde, bit 1 conserve l'existant).

Une **action** est un enregistrement de `0x34` octets : un id, un délai et une cadence de répétition en frames, une zone morte et une saturation (0..10000) et jusqu'à huit ids de sources qui sont combinées par ET (la première porte la valeur). L'objet d'action fait `0x15c` octets :

| Offset | Champ |
| --- | --- |
| `+0x10c` | id |
| `+0x110`, `+0x114` | zone morte, saturation |
| `+0x118`, `+0x11c` | délai, cadence |
| `+0x120` | valeur mise à l'échelle |
| `+0x124` | frames maintenues |
| `+0x128` | événement d'appui |
| `+0x12c`, `+0x130` | valeur brute et plage |
| `+0x134`, `+0x138` | sources vues, leur nombre |
| `+0x13c` | les ids |

**Ids d'action** : 0 accélérateur, 1 frein, 2-5 haut/bas/gauche/droite (menus avec répétition ; 4 et 5 servent aussi à la direction), 6 monter un rapport, 7 rétrograder, 8 frein à main, 9 vue, 10 entrée, 11 échap, 12 start.

**Ids de source** : `1-0xff` scancodes clavier, `0x101-0x168` joystick, `0x201-0x20b` souris. (Le patch XInput ajoute `0x300 + joueur*0x40 + entrée`.)

Fonctions : `0x10007100` (update de la config), `0x100078b0` (`GetActionState(id, &state, mode)` : prend la plus grande magnitude parmi les enregistrements de l'id, ce qui permet à un enregistrement clavier et un enregistrement manette de cohabiter), `0x100056c0` (poll du périphérique `(this, source, &value, &range)`, aiguillé par l'octet de type `+0x260` : clavier `0x10005390`, joystick `0x100054b0`, souris `0x100053e0`), `0x10008630` (update d'un enregistrement), `0x10008890`/`0x10008910` (import/export, disposition de `0x34` octets).

### 9.2 Wrapper d'entrées de l'exe

`0x47f2d0` (slot `+8` de la vtable `0x4a158c`) construit le masque de boutons (`+0x34`) depuis `GetActionState` sur les actions 10, 11, 12 et 2-5, qui tombent sur les bits 0, 1, 6 et 9-12 (seuil ±5000). `0x43f8e0` empaquette ce masque dans les flags de menu de la manette (`0x4ef7e4`). `0x4edcb4` contient les flags de menu de la frame, `0x4d5e08` ceux du clavier (remplis par `0x41fe20`). `0x47f5c0` est le clavier du wrapper (un scancode par bit à `0x4cfe90`).

### 9.3 DirectInput

`MGInput` utilise **DirectInput 2A** : `DirectInputCreateA` en `0x1000294d` et `QueryInterface(IID_IDirectInput2A)` en `0x10002963` (conservé en `+0x10`). L'énumération (`EnumDevices` en `0x100025e1`, callback `0x10002300`) remplit un vecteur de `DIDEVICEINSTANCE`. L'initialisation d'un périphérique est en `0x10003910` (`GetDeviceInfo` vers `+0x14`, `GetCapabilities` vers `+0x258`, octet de type en `+0x260`). Le patch `nogeneric` traite les périphériques de type nul (la boucle lit tous les périphériques USB de la machine, d'où la fenêtre blanche au démarrage).

### 9.4 Rumble

Aucun support dans le jeu d'origine. Le patcher le calcule en lisant la voiture : deux compteurs de frames par voiture pilotée, `car+0x6d8` (depuis le dernier choc voiture ou objet, incrémenté en `0x443e0b`) et `car+0x6dc` (depuis le dernier choc mur) ; l'australien a `+0x6d0` et `+0x6d4`. L'état de la voiture en l'air est `car+0x270`.

---

## 10. Audio (MGSound / MGAudio)

### 10.1 MGAudio : le CD audio

`MGAudio.dll` est le **seul utilisateur de `winmm`**. Il utilise `mciSendCommandA` pour le CD et `mixer*` pour son volume.

- Ouverture par type d'ID (`MCI_OPEN_TYPE|MCI_OPEN_TYPE_ID`, `MCI_DEVTYPE_CD_AUDIO`, `0x10003100`), format de temps TMSF.
- Lecture avec `MCI_FROM` (piste N+1 dans l'octet de poids faible, `0x10003160`), positionnement en TMSF calculé depuis des millisecondes (`0x100032f0`), pause (`0x100031c0`), reprise (`0x100031e0`), stop (`0x10003200`), statut (`0x10003220`–`0x100032df` : position, nombre de pistes, longueur de chaque piste).
- Le flag `MCI_NOTIFY` posé à la lecture ne va nulle part : **rien dans le jeu ne traite `MM_MCINOTIFY`**. La position est interrogée par polling, vraisemblablement pour boucler les pistes (autour de `0x100023cf`).
- Les commandes sont émises depuis des threads créés par action (`CreateThread` / `TerminateThread`).
- Au « Go! », l'exe repositionne la piste de la course à 0:00 avec un numéro **inférieur de un** à celui de sa lecture et n'envoie pas de lecture ensuite.
- Appels CD de l'exe : `0x46e160` est le `SetVolume(pourcent, flags)` du wrapper CD. Appelants : `0x473c5c` (niveau du menu, pas de 11,11), `0x473f11` (niveau de course, pas de 9, bit 31 posé), `0x474210` (coupure au départ de course, bit 31) et `0x4741bc` (fondu). `0x46e210`/`0x46e260` : pause et reprise de l'objet son (`0x50b12c`).
- Les onze `call [__imp__mciSendCommandA]` sont en `0x10002415`, `0x100030ee`, `0x1000318f`, `0x100031ac`, `0x100031ce`, `0x100031ee`, `0x1000320e`, `0x1000323f`, `0x1000327f`, `0x100032c8`, `0x1000336e`. Le `mov esi, [__imp__mciSendCommandA]` de `0x10003108` en ajoute un douzième (appelé deux fois par `esi`). Les méthodes de volume CD sont en `0x1db0` et `0x1e40` (offsets fichier).

**Disque de jeu (disque 2)** : label `SEGARALLY2`, **pistes audio 2 à 14** (treize pistes), identiques sur tous les pressages (à quelques échantillons de silence près). Dans le dump Redump, chaque piste est un `.bin` séparé avec 150 secteurs de pregap en `INDEX 00`.

Le patch `music` fait **imiter le lecteur CD** par un hook : les pistes sont lues depuis `music\trackNN.wav` (`track02.wav` et suivants) par un buffer DirectSound du hook, avec son propre thread pour les appels MCI. Pour une recompilation, cela indique que **les 13 pistes sont la seule dépendance audio externe au CD**.

### 10.2 MGSound : les effets et les flux

`MGSound.dll` est le moteur de sons et de flux par-dessus DirectSound. Fonctions repérées :

- `0x10006940` : `SetVolume` du buffer de flux, `min + (max−min) × valeur / 10000` en dB (`min` en `+0xdc`, `max` en `+0xe0`)
- `0x10004380` : `SetRange(min, max)` du buffer
- `0x100041c0` : `SetVolume` des effets et de l'annonceur (le niveau de l'accélérateur du moteur y arrive en pourcentage)
- `0x10005d36` : `SetParameters` du flux (bit 2 de `+4` pour le volume, valeur en `+0xc`)
- `0x1001138e` : chaîne `CMGameSoundBuffer::SetVolume... volume overflow!` (contrôle de plage)

Les effets sonores sont dans `BINDATA\...\SEDATA`. **Les appels du copilote sont en anglais sur tous les disques.** Les narrations des profils de voitures sont dans `BGM\cp_*.wav`.

Réglages par défaut : trois curseurs de volume qui valaient 9 (plein) passent à 6 avec `voldefault` (12 octets en `0x5a23a8`).

---

## 11. Réseau (MGNetWk)

### 11.1 Architecture du jeu d'origine

1. **L'exe** possède les écrans du lobby, la salle d'équipe, le chat et son propre protocole de messages au-dessus du transport (`0x435000`–`0x440400`), ainsi que l'échange des états de voiture en course (`0x437ed0`–`0x4383d0`, `0x417bd0`).
2. **`MGNetWk.dll`** (« MGameNetwork », Musashi SDK 0.9) est un serveur COM (CLSID `{0D5837F0-3E3C-11D2-924E-00A0C9697E45}`, export supplémentaire `_CreateGameNetwork@4`) qui enrobe DirectPlay en trois objets utilisés par vtables. **La DLL n'a ni thread, ni timer, ni section critique** : tout tourne dans le `Poll` par frame de l'exe.
3. **DirectPlay 3/4** (`DPLAYX.dll`). Fournisseurs : TCP/IP, IPX, modem, série. Sessions créées avec `DPSESSION_MIGRATEHOST | KEEPALIVE`.

L'exe importe aussi quatre fonctions WSOCK32, uniquement pour afficher sa propre adresse sur la ligne d'état de la salle d'équipe (`0x436038`).

### 11.2 Les trois objets (vtables)

**Objet réseau** (créé en `0x43ff70`, conservé en `0x4eac0c`, vtable `0x10015270`) :

| Slot | Adresse | Appel |
| --- | --- | --- |
| `+0x0c` | `0x10002550` | `SetAppGuid` (struct en `0x4b5338` : GUID `6A470280-0790-11D3-9E1B-00A0C9A0F04F`, latence 5000, « 157.109.86.141 ») |
| `+0x10` | `0x10002600` | `EnumModems` |
| `+0x14` | `0x10002770` | `EnumConnections` (jamais appelé par l'exe) |
| `+0x18` | `0x10002a50` | `OpenConnection({kind, arg1, arg2})` ; kind 1 TCP/IP (arg1 = IP, vide = broadcast), 2 IPX, 3 modem, 4 série, 5 adresse brute |
| `+0x1c` | `0x10002af0` | `SelectConnection` (jamais appelé) |
| `+0x20` | `0x10002950` | `ConnectViaLobby` (pour HEAT, échoue partout aujourd'hui) |
| `+0x24` | `0x10002b70` | `EnumSessions(cb, ctx)` ; enregistrement de `0x60` octets : `+4` max joueurs, `+8` joueurs, `+0xc` jonction désactivée, `+0x10` GUID d'instance, `+0x20` nom[64] |
| `+0x28` | `0x10002db0` | `JoinSession` |
| `+0x2c` | `0x10002ee0` | `CreateSession` (flags `0x44`) |
| `+0x30` | `0x10003020` | `GetCaps` (`dwLatency` en `0x4b5348`) |

**Objet session** (`0x1260` octets, vtable `0x10015320`, conservé en `0x4eac10`) : `+8` objet DirectPlay, `+0x14` ID du joueur hôte, `+0x18` « je suis hôte », `+0x24`/`+0x28` liste des joueurs et son compte, `+0x2c` FIFO d'événements de 16 octets, `+0x54` table des slots réservés, `+0x60` description de session, `+0x26c` tampon de réception de 4 Ko. Slots : `+0x14 SetOpen`, `+0x18 CreatePlayer`, `+0x24 FindPlayerByIndex`, `+0x28 GetPlayerCounts`, `+0x2c Poll`, `+0x30 PopEvent`, `+0x38 IsSlotReserved`, `+0x3c SetSlotReserved`, `+0x08 Release`.

**Objet joueur** (`0x80` octets, vtable `0x100152e0`, enregistrement de `0x60` octets : `+4` ID DirectPlay, `+8` index 0-3 ou −1, `+0x10` flags (bit 0 hôte, bit 1 local, bit 2 prêt, bit 31 détruit), `+0x20` nom[64]) : `+0x14 GetName`, `+0x18 GetInfo`, `+0x20 GetFlags`, `+0x28 SendTo(cible, données, longueur, garanti)`, `+0x2c PopUnsequenced(&tag, buf, &len)`.

Événements vus par l'exe (`0x438c68`) : 0 hôte identifié, 1 joueur créé, 2 joueur détruit, 3 session perdue. Les types 4 à 7 sont ignorés.

### 11.3 Le protocole de l'exe (octet 0 = type)

| Type | Taille | Garanti | Sens |
| --- | --- | --- | --- |
| `0x1b` | 5+texte | oui | ligne de chat |
| `0x28` | 4 | oui / non | mon état : 0 parti, 1 salle d'équipe, 0xa début de préparation, 0x10 préparation finie, 0x81 scène de course chargée |
| `0x27` | 4 | non | « dans quel état es-tu » |
| `0x29` | 2 | non | envoyé à l'entrée dans la salle |
| `0x2a` | 0x48 | oui | mon entrée : statut, voiture, variante, nom, réglages, spectateur, courses/victoires/abandons |
| `0x31` / `0x2d` | 0x134 | oui | bloc de réglages de l'hôte (`0x2d` envoyé au START) |
| `0x2c` | 2 | non | « ton bloc ne correspond pas à mon entrée » |
| `0x2e` / `0x2f` | 2 | oui | un invité quitte pour un écran de sélection / accusé de l'hôte |
| `0x30` | 2 | oui | slot ouvert ou fermé |
| `0x20` / `0x21` | 2 / 12 | non | synchro d'horloge (RTT/2) |
| `0x25` / `0x26` | 8 / 2 | le premier oui | heure de départ de course (horloge hôte + 2 s) / demande |
| **`0x23`** | `0x24` | non | **état de voiture** : index, avance en frames, position, trois mots remplis par la physique de MainMode, compteur de frames de l'émetteur |
| `0x24` | 8 | oui | temps final |
| `0x2b` | 8 | non | temps intermédiaire |

Réception : la boucle `0x438720` appelle `Poll`, traite les événements, puis `PopUnsequenced` jusqu'à `NOMESSAGES`, **à chaque frame** dans la salle, les écrans MSelect et la course. Dispatch par type en `0x438922` via la table `0x438c78`.

**La course n'est pas en lockstep.** Chaque machine simule sa voiture et envoie `0x23` non garanti selon un cycle `[2,3,5,7,…][joueurs]+1` frames, échelonné par index (soit toutes les 6 frames à 2 joueurs, 10 Hz, et toutes les 11 à 4). Un état reçu est appliqué à la voiture distante (`0x4261e0`) en **re-simulant l'écart de frames**, plafonné à 24, avec un fondu sur jusqu'à 32 frames. Une machine en retard de 3,5 frames fait un pas de simulation en plus (`0x4eaca8`, consommé en `0x42887c`). Un joueur déconnecté devient une voiture de base passive (`0x417c16`). La préparation de course (`0x438dc0`) bloque jusqu'à 15 s en attendant tous les pilotes, sans dessiner. Écran de départ en `0x41c8d0`.

Pour une recompilation, c'est une bonne nouvelle : **le netplay ne dépend pas du déterminisme** de la simulation.

### 11.4 Persistance et écrans

Seul `MPDATA.DAT` persiste : un en-tête de `0x80` octets (type de connexion, réglages COM, chaîne IP, nom du modem) puis les profils de pilote (`0x44` octets : nom, courses, victoires, abandons, derniers réglages). `MPDATA.TMP` est la sauvegarde de surface du lobby pour ALT+TAB.

Le multijoueur est le mode principal `0xa`. L'objet lobby (`0x439230`) exécute une liste de tâches. Enchaînement : nom ou profils → **écran de connexion** (`0x43c160`, `CONNECT.BMP`) → **liste de sessions** (`0x43f380`) → fenêtre d'**entrée d'IP** (`0x43cd30`) → sélection voiture (MSelect) → **salle d'équipe** (`0x435b90`).

### 11.5 Remplacement fourni (`net/`)

Une DLL de remplacement **de même CLSID et mêmes trois vtables**, en UDP simple, écrite en C (`net/sr2net.c` sans code Windows, `net/sock.h` pour Winsock/BSD, `net/com.c` pour la coquille COM). Les octets du jeu sont transportés **sans interprétation** (sauf rejet d'un message dont le second octet dépasse la table des joueurs). Topologie en **étoile** : les invités parlent à l'hôte qui retransmet. Classes de messages fiable (numéroté, acquitté, renvoyé toutes les 250 ms, livré dans l'ordre sur une fenêtre de 64) et non fiable. Keep-alive à 500 ms, rupture de lien après 45 s.

Trois façons d'entrer : **INTERNET** (annuaire UDP 47627 sur trois serveurs, perçage de NAT puis relais), **DIRECT IP** (UDP 47626, redirection de port par l'hôte), **LAN** (broadcast). Format de datagramme : en-tête de 16 octets (`SR2N`, type, flags, de, vers, numéro de séquence fiable, dernier numéro reçu dans l'ordre).

C'est un **point de départ immédiat** pour le réseau d'une recompilation : l'interface exigée par le jeu est entièrement implémentée et testée (`tools/nettest.c`). Non reproduits : migration d'hôte, méthodes lockstep (`SendSequenced`, `SetReady`, `ReadCurrent`), modem et série.

---

## 12. Formats de fichiers et assets

### 12.1 `data1.cab` (InstallShield 5, 370 Mo)

Little-endian. L'en-tête commun est à 0 : signature `0x28635349`, version (`0x01000004` européen ou `0x01005100` américain et australien), descripteur de cabinet à `0x200`. Dans le descripteur : offset de la table de fichiers en `+0x0c`, sa taille en `+0x14`, nombre de répertoires en `+0x1c`, nombre de fichiers en `+0x28`, 71 têtes de groupes en `+0x3e`. La table de fichiers contient `répertoires + fichiers` offsets DWORD. Un descripteur de fichier : offset du nom, index de répertoire, flags u16 (1 réparti sur plusieurs volumes, 4 compressé, 8 invalide), taille décompressée, taille compressée, 20 octets, offset des données.

- Version `0x01000004` : un fichier compressé est **un flux deflate brut**, sans en-tête zlib ni marqueur de fin ; on lit jusqu'à la taille attendue.
- Version `0x01005100` : fichiers stockés en **blocs**, chacun un u16 de longueur suivi d'un flux deflate brut complet produisant 10240 octets.

Lecteur complet : classe `Cabinet` de `sr2-patcher.py`. Contrôlé contre `unshield` (5 725 fichiers en 25 groupes).

| Groupe | Fichiers | Mo | Contenu |
| --- | --- | --- | --- |
| Program Executable Files | 38 | 12,2 | exe de base, DLL d'écran, `MUSASHI\`, `LAUNCH.EXE`, `SR2.CFG`, `SR2_SAVE.DAT`, `MPDATA.*` |
| PentiumIII Modules / AMD Modules | 6 chacun | 5,1 | les six fichiers spécifiques au CPU |
| English, French, German, Italian, Spanish, Japanese | ~337 | 5,2 | `SR2_MSG.dll`, `README.txt`, `PICS\`, `HELP\` |
| BINDATA 0 | 207 | 41,7 | `SEDATA` (effets), `BGM` |
| BINDATA 1 | 2354 | 27,9 | petits modèles, textures de pneus, `TENYEAR`, `ARCADE`, effets, objets d'interface |
| BINDATA 2 | 471 | 74,3 | textures de carrosserie, échantillons de moteur, `800x600`, fichiers `.bg`, `.txr` et `sky*.mdl` à la racine |
| BINDATA 3 | 512 | 348,0 | données de parcours, `TENYEAR`, `CAR`, `CHAMPAGN`, `connect`, `chat` |
| English/UK Binary, Japanese Binary | 24 / 18 | 25,2 / 23,3 | `MISC`, `chat`, `meterNNus.txr` |
| Carprofile English / Japanese | 18 / 19 | 42 / 59 | narrations `BGM\cp_*.wav` |

**Les quatre niveaux `BINDATA` forment un seul jeu d'assets**, découpé par taille pour les installations compacte, moyenne et complète. Aucun chemin n'apparaît dans deux niveaux avec un contenu différent. Une installation complète est donc l'ensemble des fichiers, pas un niveau de détail supérieur.

### 12.2 Disque de jeu : cabinets MSZIP

`bindata\<dir>.cab` (un par répertoire de niveau), `bindata\tenyear\N_M.cab` pour les 41 parcours Ten-Year, `bindata\root.cab` pour les fichiers racine. 230 Mo, MSZIP (deflate standard), lus par `cabinet.dll` FDI. `diskid.2` contient « Please enjoy SEGA RALLY 2. ».

### 12.3 Modèles `.mdl`

Un `.mdl` est **un seul bloc d'offsets de fichier** que le chargement (`0x474e80`) transforme en pointeurs. DWORD 0 : taille. DWORD 2 : lien du noeud racine, situé à `taille − 0x80`.

Un **noeud** fait `0x80` octets :

| Offset | Champ |
| --- | --- |
| `+0` | maillage |
| `+4` | son bloc de flags |
| `+8` | index |
| `+0xc` | type : 0 carrosserie, 1 roue ou intérieur, 2 vitre, −1 phare ou lumière |
| `+0x10`, `+0x1c` | centre et rayon de la sphère englobante |
| `+0x20`, `+0x2c`, `+0x40` | position, rotation, échelle |
| `+0x60`, `+0x64` | enfant, suivant |

Un **descripteur de maillage** fait `0x20` octets : sommets (32 octets chacun : position, normale, u, v), indices, matériau, compteurs, et en `+0x18` la valeur 10 pour le chemin ordinaire. Le bloc de flags suit le descripteur : `0x903` carrosserie, `0x103` roue, `0x113` vitre, `0x1003` verre de phare, `3` quad de lueur. Un noeud dont le bloc de flags est nul porte une lumière (`tenkougen.mdl`, les deux cônes de phares d'une carrosserie).

Chaque voiture a son jeu dans `CAR\<nom>\` (table de noms en `0x4cc400`, chargement en `0x469b69`) :

- `s_`, `m_`, `l_`, `r_<voiture>.mdl` : carrosserie à chaque niveau de détail (corps, quatre roues, plus de pièces à mesure que le détail monte, une ou deux vitres et deux phares), mappée dans `body.txr` et ses variantes sales ;
- `normal.mdl`, `snowy.mdl` + `sn_light.mdl`, `desert.mdl` + `de_light.mdl` : kit d'éclairage selon le type de parcours (`0x4ccf44` : 0 désert, 2 neige, sinon normal), mappé dans `option.txr` ;
- `ft_light`, `bk_light`, `hazard`, `bkfire`, `tenkougen`, `brake`, `small`, `close` : les lueurs, un quad à la place de la lampe, +z vers l'avant.

Un objet de voiture de course (`0x469f12`) reçoit un objet de lueur de `0x68` octets (`0x485250`) par modèle de lueur, qui clone le noeud racine. `0x4855f0` dessine la lueur translatée, avec taille et luminosité tirées de l'angle de vue et de la distance.

> **Piège** : à la création, avec le kit désert, `0x4cd2cc[voiture]` (0,125 pour la moitié des voitures) est ajouté au z du noeud racine de `de_light.mdl` (`0x46a609`). Les modèles restent chargés entre deux courses de la même voiture, donc **la lueur avance d'un pas à chaque course**. Un recompilateur qui recharge les modèles proprement corrigera ce bug sans le vouloir.

### 12.4 Textures `.TXR`

Archive RTEX : signature `RTEX`, un compte, entrées de 16 octets `(format, largeur, octets, 0)`, pixels à partir de `0x1000`, bout à bout. Format 0 = 565, 2 = 1555, 8 = 4444. Hauteur = `octets / (largeur × 2)`. Dumpeur : `tools/txrdump.py` (PNG par texture plus montage). Les feuilles ont aussi des tables d'entrées UV (v0, v1…) dans les `.data` des DLL d'écran qui les référencent.

### 12.5 Images `.bg`

Images plein écran 16 bits 565 (titre, chargement, game over, cartes de parcours). Le loader en `0x415110` les lit, `0x415180` fait la conversion 565→555 en place selon le masque vert du verrou de surface (un masque 32 bits la déclenche aussi), `0x415210` copie l'image dans le back buffer verrouillé (copie de ligne en `0x415271`). `Title.dll` a sa propre copie (`0x100014ba`) pour `TITLE640.BG`. La variante avec luminosité ou contraste passe par `0x46c900` et n'est pas traitée.

### 12.6 Autres formats rencontrés

- **`.SKY` / `.SEA`** : données de ciel et de mer de chaque parcours, chargées en `0x462b80`. Format non détaillé.
- **`MPDATA.DAT`**, **`SR2.CFG`** : voir §6.2 et §11.4.
- **`SR2_SAVE.DAT`** : obfusqué, routine en `0x44f710`.
- **Chaînes** : `SR2_MSG.dll` (une DLL par langue).

---

## 13. Carte des adresses de l'exe

Exe européen P3. Table condensée de `docs/MAP.md`, section 3.

### Fenêtre, init, fichiers

| Adresse | Rôle |
| --- | --- |
| `0x488b46` | point d'entrée |
| `0x426af0` | `RegisterClassA` ; `0x426b80` procédure de fenêtre ; `0x426bc5` cas `WM_ACTIVATEAPP` ; `0x426bf7` appel de reprise ; `0x426cbc` appel du gestionnaire de saisie `0x41fe20` (défaut de tout message sans cas) |
| `0x427600` | init principale ; `0x427657` construit le loader ; `0x427b10` le reste ; `jl` en `0x427e05` vers la boîte d'erreur `0x4404b0` (« Failed to initialize. Error code %X ») |
| `0x427450`, `0x4274e0`, `0x4273c0` | `SR2.CFG` présent, scan du lecteur, **test du disque** |
| `0x427740` / `0x427880` | lecture / écriture de `SR2.CFG` dans le bloc de réglages |
| `0x4272b0` | langue depuis `GetUserDefaultLangID` |
| `0x426ea0` / `0x427240` | sélection du périphérique par `display` ; avertissement de carte |
| `0x444be0` | test du processeur |
| `0x421330` | mise en route D3D ; `0x4214f0` structure d'init ; `0x4219f0` setter de mode ; `0x421450` rechargement des textures ; `0x4216a0` viewport (`0x46bfd0`) et FOV (`0x46bf90`) |
| `0x476260`, `0x476a50`, `0x476b50`, `0x476bb0`, `0x4764e0`, `0x476780`, `0x476ef0`, `0x476f00` | loader et ses sous-routines |
| `0x474e80` | chargement des `.mdl` |

### Frame et course

| Adresse | Rôle |
| --- | --- |
| `0x4280a0` | une frame |
| `0x428000` | appelée entre le pas et la porte |
| `0x4287f0` | porte de frame (Present, rattrapage, spin) ; `0x428835` appel du Present ; `0x4288a6` test de rattrapage ; `0x42890b` sortie ; `0x4287a0` lecture du compteur ; `0x427eef` init du timer |
| `0x4187b0` | dessin de l'état de course ; `0x418b00` passe de scène ; `0x429d70` HUD ; `0x46cec0` reset ; `0x470ff0` dessin de l'arbre racine ; `0x426930` noeud de fondu |
| `0x419af0` | fin de course (sous-état 8) ; `0x418f30` sa passe de scène |
| `0x41c8d0` | ligne de départ |
| `0x417bd0`, `0x417d87` | échange réseau de la course et l'appel de MainMode |
| `0x419306`, `0x41932d` | pause de la course (Start) |
| `0x41a9e0` | objet de transition à deux frames (classe `0x49b138`) |
| `0x448c70` | couches de fond de la course (ciel, mer) |
| `0x4261e0` | application de l'état d'une voiture distante |
| `0x44b0c0` / `0x442b30` | `Draw` de la voiture du joueur / d'un adversaire |
| `0x47e450`, `0x44bba0`, `0x44c320`, `0x4855f0`, `0x485250`, `0x469b69`, `0x469f12`, `0x46a609` | roues, carrosserie, phares, lueurs, création d'une voiture |
| `0x454cf0`, `0x407840` | sprites en points 3D, traînée en strip |
| `0x432ca0`, `0x433fe0`, `0x433389`, `0x434040`–`0x43493d` | saisie du nom après un contre-la-montre (init, démarrage, tâche, lettres 3D) |
| `0x48656c` | vide la liste de modèles propre à l'exe ; sert aussi au dessin du générique de fin |
| `0x462b80`, `0x462e10`, `0x4633b0`, `0x463500` | `.SKY`/`.SEA`, objets de fond, update et draw de la mer |

### Entrées, son

| Adresse | Rôle |
| --- | --- |
| `0x47eff0` | init des entrées (une config par joueur) ; `0x47ef5e` ouverture de MGameReg ; `0x47ef9e` passe l'objet à MGInput |
| `0x47f2d0`, `0x47f5c0`, `0x43f8e0` | update du wrapper, clavier, empaquetage du masque de menu |
| `0x46e160`, `0x46e210`, `0x46e260` | volume CD, pause et reprise du son |
| `0x473c5c`, `0x473f11`, `0x474210`, `0x4741bc` | appelants du volume CD |

### Réseau et lobby

| Adresse | Rôle |
| --- | --- |
| `0x438dc0` | préparation de course en ligne ; appelée en `0x4373c8` (START de l'hôte) et `0x4365bf` (invité) |
| `0x438720` | boucle de réception ; `0x438922` dispatch ; `0x438c78` table ; `0x438c68` événements |
| `0x4350e0`, `0x4386d0`, `0x436833`, `0x438c1e` | ligne de chat : stockage, envoi, appels |
| `0x435fe0`, `0x436038` | init de la salle d'équipe ; ligne d'état `IP Address : %d.%d.%d.%d` |
| `0x43bd30`, `0x43bef0`, `0x43fff0`, `0x43efd8` | dessin de l'écran de connexion, entrée, ouverture de la connexion, table SHOW TEAMS |
| `0x43c160`, `0x43f380`, `0x439230`, `0x435b90` | écran de connexion, liste de sessions, objet lobby, salle d'équipe |
| `0x420f10`, `0x41fe20`, `0x420fa0` | saisie de texte du lobby (init, gestionnaire de caractères, dessin avec `TextOutA`) |
| `0x43ca20`, `0x43cd30` | popup d'entrée d'IP (état, init) |
| `0x4402a0` | boucle de l'invité (attente de l'index, **sans timeout**) |
| `0x406fa0` | chargeur de surface du lobby |

### Données

| Adresse | Rôle |
| --- | --- |
| `0x495000`–`0x4a8000` | `.rdata` : IAT, table dxguid (217 GUID), CLSID Musashi en `0x49e078`–`0x49ed78` |
| `0x4cf1f8`–`0x4cf304` | chaînes de format du loader |
| `0x5a2978`–`0x5a29c0` | `SEGARALLY2`, `DISKID.2`, `%c:\`, `SR2.CFG`, `%c:\AUTORUN.EXE` |
| `0x4b69b8` | `CPU Version error`, `CheckKatmai`, `MISCDLL.DLL` |
| `0x50afdc` / `0x50afe0` | pointeur vers le bloc de réglages / le bloc lui-même |
| `0x50b118` / `0x50b110` / `0x50b12c` | interface MGameD3D / renderer / objet son |
| `0x54d188` | objet loader |
| `0x50b108` | bloc de course courant (`+0x38` mode : 5 écran partagé, 6 course réseau ; `+0x44` flags, bit 2 = replay ; `+0x54`/`+0x58` indices de parcours) |
| `0x4d64bc` | table des voitures (un pointeur par slot) ; `0x4d6e08` slot de cette machine en réseau. Voiture pilotée : `+0x24c` bloc de physique, `+0x270` en l'air, `+0x6d8`/`+0x6dc` frames depuis le dernier choc |
| `0x4b12f0` | table des rects de viewport (640x480) |
| `0x4cfe90` | un scancode par bit de menu (le bit 3 en `0x4cfe9c`) |
| `0x4a158c` | vtable du wrapper d'entrées |
| `0x4ef7c4`/`0x4ef7d4`/`0x4ef7e4` | niveau, précédent et front de la manette |
| `0x4edcb4` / `0x4d5e08` | flags de menu de la frame / du clavier |
| `0x4eac0c`, `0x4eac10`, `0x4eac14`, `0x4eac20` | objet réseau, session, joueur, « je suis hôte » |
| `0x4eace6`, `0x4edcc0`, `0x4eacec` | type de connexion, curseur, texte d'IP (16 octets) |
| `0x4d3d1c` | tampon du texte en cours de saisie (cap de `0x800`) |
| `0x4b4274`, `0x4b42d8` | table des lignes de l'écran de connexion (les lignes ON2 démarrent en `0x4b42d8`) |
| `0x4ccf44`, `0x4cc400`, `0x4cd2cc`, `0x4bc398` | type d'éclairage, table de noms de voitures, décalage de lueur désert, table de LOD |
| `0x4eacd8`, `0x4ea8c8`, `0x4e84c4` | les trois polices Courier New du lobby |
| `0x4b2354` | multiplicateur de budget de frame (1 ou 2) |
| `0x4e68f8` / `0x5a2660` / `0x5a2688` | flags et valeurs du mode debug (jamais atteints en retail) |

### MGameD3D.dll (extraits)

| Adresse | Rôle |
| --- | --- |
| `0x10002090` | `Init(struct)` ; `0x10001fd0` → `0x10002160` liste d'étapes |
| `0x100025d0` | niveau coopératif et mode ; `0x1000271e` test de profondeur du bureau ; `0x100026be` dimensionnement de la fenêtre |
| `0x10003e70`, `0x10003ff2`, `0x1000411c`, `0x100043f0`, `0x10004385`, `0x10004430`, `0x10004530` | descripteur de texture, création vidéo, appel de création, `Load`, libération système, **release de texture N**, création système |
| `0x10003cf0` | callback `EnumTextureFormats` |
| `0x10004d50` | Present (`+0x80`) ; `0x10004cb0` flags de flip (`+0x58`) ; `0x10004d30` attente de vblank (`+0x54`, jamais appelé) |
| `0x10007b30` | création de surface hors écran (caps par type `+0x14` : 0 et 1 `0x840` mémoire système, 2 `0x4040` vidéo, 3 `0x20004040` non local, 4 et 5 primaire et back buffer, 6 texture) |
| `0x10007710` | restauration des surfaces (slot 16, `+0x40`) |
| `0x1001254c`, `0x10012560`, `0x10012564`, `0x10012554`, `0x1001255c`, `0x10012580`, `0x1001253c`, `0x1001240c`, `0x100123f8`–`0x10012408` | `IDirectDraw4`, `IDirect3D3`, device, back buffer, Z-buffer, table des textures, flag matériel, flag plein écran, hwnd/largeur/hauteur/bpp/rafraîchissement |
| `0x10002920`, `0x10002970`, `0x10002ae0`–`0x10002d6e`, `0x100037df` | Z-buffer (libération, choix de format parmi quatre préférés en `0x100111dc`, deux chemins de création) et démontage |

Tableaux détaillés pour `Title.dll`, `MGAudio.dll`, `MGInput.dll`, `MGSound.dll` et `Options.dll` : `docs/MAP.md`, sections 5 à 9.

---

## 14. Bugs et particularités du binaire d'origine

À connaître pour décider quoi reproduire et quoi corriger dans une version recompilée. Chaque point a un correctif dans le patcher (clé `--patch` entre parenthèses).

| Particularité | Détail |
| --- | --- |
| **`DeleteAttachedSurface(0, NULL)`** | MGameD3D appelle le back buffer avec un NULL littéral et ignore le résultat, en quatre endroits (`0x10002b25`, `0x10002d05`, `0x10002920`, `0x100037df`). DirectX 6 et Wine renvoient une erreur. **Proton déréférence le NULL** et le processus meurt avant d'afficher sa fenêtre. (`zdetach`) |
| **Release de texture sans contrôle de plage** | `0x10004430` ne compare pas N au nombre de textures (`0x10012590`) alors que la création le fait. `VendorLogo.dll` libère la texture **−128**, soit 512 octets avant la table, et l'appel passe par ce qui s'y trouve. (`texrange`) |
| **Replay libéré deux fois** | La fin de la galerie (`0x100046c0`) libère le replay `+0x50`. Venant d'une course, c'est le buffer **statique** de MainMode. Windows 9x refusait le `HeapFree` et continuait. Le tas moderne termine le processus. (`replayfree`) |
| **Aucune restauration des surfaces** | `WM_ACTIVATEAPP` (`0x426bc5`) ne fait que reprendre ou suspendre le son. Rien n'appelle la méthode de restauration de MGameD3D (slot 16). Après un ALT+TAB, tous les flips échouent et l'écran reste noir. (`altab`, `restoreall`) |
| **Noir opaque = `0x8000` en X1R5G5B5** | Avec la color key `{0,0}`, les pilotes de l'époque comparaient le texel brut. Les DirectX et wined3d modernes masquent le bit X, le texel vaut alors 0 et est **supprimé** : le texte noir des écrans de sélection disparaît. (`texfmt` : préférence `3,1,2`, A1R5G5B5 en premier) |
| **`SetTextColor` avec −1** | Le lobby passe une couleur −1 qui ne signifiait « blanc » que sur d'anciens pilotes. Texte, nom saisi, liste d'équipes et chat sont invisibles. Dix sites. (`textcolor`) |
| **Mode 640x480x16 exigé** | `EnumDisplayModes` ne liste plus ce mode sur certaines machines Windows 11 → `E_FAIL`. (`anymode`) Le chemin fenêtré refuse aussi un bureau non 16 bits (`0x1000271e`). (`anydepth`) |
| **Copie `.bg` ligne à ligne en `rep movsd`** | Sur un bureau 32 bits, chaque ligne reçoit deux pixels par pixel, et l'image sort à demi-largeur. (`bgrow`, `titlebg`) |
| **Scan des périphériques DirectInput** | Un périphérique de type nul (GUID nul) est traité comme les autres, d'où une fenêtre blanche au démarrage avec tous les périphériques USB. (`nogeneric`) |
| **Test de carte vidéo** | Mémoire libre < 4 Mo ou bits `0x1800` de `+0x34` absents → avertissement à chaque lancement sur du matériel moderne (Radeon R9 380 sous Windows). (`nocardwarn`) |
| **Test de disque** | Deux endroits indépendants : la vérification de démarrage (`0x4273c0`) et le scan du loader (`0x47632e`), qui décide du flag disque et donc du grisage des menus. (`nodisc`) |
| **Texture managed lente** | Les textures `DDSCAPS2_TEXTUREMANAGE` donnent des chargements de 200 à 500 ms et une centaine de rattrapages sous la couche DirectDraw de Windows. |
| **`FindPlayerByIndex`** | Doit renvoyer un objet joueur **même pour un slot vide** : le dessin de la salle d'équipe (`0x4358ce`) écrit le pointeur de nom seulement en cas de succès mais le **lit toujours**, et la boucle de messages (`0x4388db`) teste le pointeur sans regarder le résultat. |
| **Boucle d'invité sans timeout** | `0x4402a0` boucle jusqu'à ce que l'index soit connu. |
| **Lueur du kit désert** | Avance d'un pas à chaque course (voir §12.3). |
| **Aiguille du compte-tours** | Parfois dessinée hors de son pivot pendant le compte à rebours (problème connu non résolu). |
| **Ordre de dessin HUD / lac** | Le HUD est dessiné avant l'arbre racine qui porte le lac et le noeud de fondu. Sur *Mountain*, le compte-tours effaçait le lac derrière lui. (`hudlast`) |
| **Plantage au démarrage jamais reproduit** | Un démarrage Windows en borderless a échoué avec `E_FAIL` via `0x4404b0`, depuis le `jl` de `0x427e05`. WinDbg a montré tous les retours de `0x421330` à 0. Non déterministe, vu une fois. |
| **Pile d'affichage Windows bloquée** | Après un démarrage mort sur un ré-init refusé, la pile d'affichage restait en panne jusqu'au redémarrage ou `Win+Ctrl+Shift+B` (3 fps et plus de 640x480x16 listé). |

---

## 15. Inventaire des patchs

Le patcher applique **tous** les patchs listés ci-dessous (clé de `--patch` entre parenthèses). Il part toujours de `.bak` (copie intacte de chaque fichier modifié) : appliquer deux fois revient à appliquer une fois.

### Fichiers modifiés

Douze fichiers sont patchés dans chaque build : `SEGA RALLY 2.exe`, `MUSASHI\MGameD3D.dll`, `MGameGL.dll`, `MGAudio.dll`, `MGSound.dll`, `MGInput.dll`, `MGNetWk.dll` (remplacée en entier), `Title.dll`, `Options.dll`, `ReplayGallery.dll`, `Record.dll`, `AdvTelop.dll`. S'y ajoutent onze feuilles de `BINDATA\MISC` (`OPTIONS.TXR`, `Record.txr`, `TITLE.TXR`, `ADV_TXT.TXR`, `Rank*.txr`, `RG_*.txr`), les images du lobby et `MPDATA.DAT`. Quatre nouveaux fichiers : `BINDATA\chat\TAB_MENU_*.BMP`.

### Démarrage et plantages

| Clé | Cible | Effet |
| --- | --- | --- |
| `nodisc` | exe (2 sites) | le test de démarrage retourne « trouvé » ; le scan du loader copie le dossier de l'exe dans la racine du disque |
| `nocardwarn` | exe | saute l'avertissement de carte |
| `win9x` | exe australien | le test retourne 0 |
| `noregistry` | exe | `SR2.CFG` devient `SR2.DSP` ; l'ouverture de MGameReg (21 octets en `0x47ef59`) devient `xor esi,esi` |
| `replayfree` | `ReplayGallery.dll` | libère uniquement le bloc alloué par la galerie |
| `texrange` | `MGameD3D.dll` | ajoute le contrôle de plage au release de texture |
| `altab`, `restoreall` | exe et `MGameD3D.dll` | restauration des surfaces à la reprise ; la méthode devient `RestoreAllSurfaces` |
| `zdetach` | `MGameD3D.dll` | les quatre `DeleteAttachedSurface` deviennent `add esp, 0xc` |

### Image et fenêtre

| Clé | Effet |
| --- | --- |
| `texfmt` | ordre des formats `3,1,2` (octets en `0xf79c`) |
| `textcolor` | `SetTextColor` masqué en RGB (10 sites) |
| `surfmem` | caps de surface hors écran `0x4040` → `0x840` (mémoire système) |
| `windowed` | flag plein écran de `0x427fe5` à 0 |
| `borderless`, `altenter` | fenêtre plein bureau sans bord et bascule ALT+ENTER |
| `depth32`, `anydepth`, `anymode` | profondeur et mode d'affichage |
| `bgrow`, `titlebg` | copie `.bg` correcte à tout niveau de profondeur |
| `hudlast` | HUD dessiné après l'eau |
| `loadhold` | carte de parcours tenue 3 s |
| `clearsize` | australien seulement |
| `widescreen`, `widescreen3d`, `widescreen2d`, `resolution` | du 4:3 jusqu'à 7680x2160 ; liste de résolutions dans Options |

### Son

`mixerless` (australien), `mix`, `sfxlevel`/`sfxoptions` (australien), `music`, `voldefault`, `cdlevel`.

### Contrôles

`xinput`, `dinput8`, `nogeneric`, `devices` (page *Device Settings* dans Options), `padmenu`, `pagepad`, `erasekey`, `replaypad`, `sortpad`, `padprompts`, `padtitle`, `padattract`, `padgallery`, `padoptions`, `tabmenu`.

### En ligne

`lobby` (écran de connexion à trois lignes INTERNET / DIRECT IP / LAN, 19 sites), `starting` (boîte « la course démarre »), `netplay` (DLL de remplacement).

### Diagnostics (activés par leur nom seulement)

`frametrace`, `voltrace`, `gltrace`, `d3dtrace`, `d3dtrace2d`, `d3dinit`. Utiles pour comparer le comportement d'une version recompilée avec l'original.

Le tableau avec tous les sites, par patch et par build, est dans `docs/NOTES.md` (début) et `docs/MAP.md` section 10.

---

## 16. Implications pour une recompilation statique

> Toute cette section est **mon analyse** à partir des informations ci-dessus, pas une information du dépôt.

### Ce qui joue en faveur du projet

- **L'exe n'est jamais relocalisé.** Les adresses sont fixes (`0x400000`), ce qui simplifie une traduction statique et le suivi des globales.
- **La couture matérielle est étroite et connue.** Graphisme, entrées, son, CD et réseau passent par cinq serveurs COM seulement (`MGameD3D`, `MGameGL`+`MGLBackground`, `MGInput`, `MGSound`+`MGAudio`, `MGNetWk`). On peut les **réimplémenter nativement** en conservant leurs vtables, plutôt que de les recompiler. Les offsets de plusieurs méthodes sont déjà notés (§8, §9, §11).
- **Le rendu est séparable en deux flux simples** : une 2D pré-transformée (six entrées de dessin, FVF `0x1c4`, 640x480) et une 3D non transformée (FVF `0x1e2`/`0x112`, matrices posées par MGameGL). Pas de shaders, pas de DirectX côté jeu.
- **Le jeu n'utilise DirectX qu'à la version 6** (`IDirect3D3`, `IDirectDrawSurface4`). Les fonctions utilisées sont peu nombreuses.
- **Le réseau est déjà réécrit** en C portable sans code Windows dans son cœur (`net/sr2net.c`), avec la même interface COM, et un test de charge sur loopback avec 1/3 de paquets perdus.
- **Le netplay ne demande pas de déterminisme** (la course n'est pas en lockstep).
- **Le jeu ne dépend du CD que pour l'audio** (pistes 2-14), déjà remplacé par des WAV.
- **Les formats d'assets sont simples** : CAB IS5 (lecteur Python complet), MSZIP, `.TXR` (RTEX), `.mdl` (offsets→pointeurs), `.bg` (565). Les fichiers loose passent avant les cabinets, ce qui permet de tester un asset de remplacement sans rien repacker.
- **Une toolchain de tests d'émulation existe** : les stubs sont testés sous Unicorn avec les routines de l'exe simulées (`tools/uctest.py`). La même approche donne un test de non-régression par fonction.

### Ce qui complique

- **Le code d'écran est dans des DLL séparées**, chacune relocalisée et avec **sa propre copie** du loader, de la table dxguid et du client de MGSound. Il y a donc au moins 13 modules x86 à traiter, plus `MainMode.dll` (la course, et la physique), qu'aucune doc du dépôt ne cartographie.
- **Quatre exes** au moins, dont l'australien a 259 Ko de code en plus et ses propres DLL d'écran. Choisir une cible, et garder les autres comme tests de non-régression.
- **Trois jeux de code CPU différents**, dont le P3 utilise un buffer SSE (`MGAMEMAT`, 512 Ko). **Les résultats flottants ne sont pas identiques entre builds.** La fidélité des replays exigerait de conserver exactement l'ordre des opérations SSE et le mode d'arrondi (`FPUSETUP` apparaît dans les niveaux coopératifs).
- **Hypothèses 640x480 partout** : la 2D est calée sur 640x480, `settings+0x50` est un booléen lu à une douzaine d'endroits, la course est forcée en mode 0. Le patcher a déjà payé le prix de les lever (§8.7), mais dans une recompilation propre, il vaut mieux faire de la **2D un espace logique 640x480 mis à l'échelle** par le backend, comme le fait `wide2d`.
- **Tables de pointeurs et vtables** (par exemple la table de dispatch `0x438c78`, la table SHOW TEAMS `0x43efd8`, les classes autour de `0x49b138`, `0x49dca4`, les onze pointeurs `.rdata` de l'exe DigiCube) : à résoudre explicitement pour les appels indirects.
- **Threads de MGAudio** : un par action (`CreateThread`/`TerminateThread`). À remplacer par un seul gestionnaire de lecture.
- **Dépendances implicites** : le jeu lit `SR2.CFG` et exige son existence, détecte la langue via `GetUserDefaultLangID`, charge `cabinet.dll` par nom, utilise `GetPrivateProfileStringA`/`GetModuleFileNameA`, `QueryPerformanceCounter`, `timeGetTime`. Ces appels sont à fournir par la couche de portage.

### Pistes d'ordre de travail

1. Fixer la cible : exe européen P3, avec `MD5 51b3da97…`, et ses 14 DLL de référence (tableau du §2).
2. Reproduire le **contrat de fichiers** (§6) avec un loader natif qui lit `BINDATA\<dir>\<fichier>` loose, puis éventuellement les cabinets (lecteur IS5 portable à écrire ; l'algorithme est complet dans `class Cabinet`).
3. Implémenter le **backend de MGameD3D** (une 2D pré-transformée et une 3D) sur un API moderne, en gardant la sémantique des textures 1555 + color key (§8.3, §14).
4. Implémenter MGInput, MGSound et MGAudio sur des bibliothèques de portage, en s'inspirant des stubs du patcher (modèle d'actions et ids de sources, §9 ; mélange et courbe de volume, §10).
5. Reprendre `net/` tel quel pour MGNetWk.
6. Traduire l'exe, puis les DLL d'écran, en commençant par celles dont les imports sont les plus courts, et valider chaque écran sous les diagnostics `frametrace`, `d3dtrace`, `gltrace`, qui journalisent le comportement de l'original.
7. Garder la boucle de 60 Hz **fixe** avec accumulateur, et ne pas reproduire le spin sur QPC.

---

## 17. Ce qui reste inconnu

D'après `docs/NOTES.md`, *What is not done*, et des remarques éparses :

- Ce que font `LAUNCH.EXE` et `MUSASHI\SR2.dll`, et la disposition de `SR2_SAVE.DAT` au-delà de la table des enregistrements.
- Le format des fichiers `.SKY` et `.SEA`, et celui des données de parcours et de collision de `BINDATA 3`.
- **`MainMode.dll`** (la course, physique comprise) n'est pas cartographié dans les documents. Seuls les mots que la physique remplit dans l'état de voiture réseau (`0x23`) sont notés.
- Le rendu dans le chemin `.bg` avec luminosité ou contraste (`0x46c900`), le carrousel de choix de voiture, la place exacte du texte de la résolution en widescreen.
- Plusieurs sites de sprites 3D (`0x45510f`, `0x407965`) n'ont jamais été vus en train de s'exécuter en course.
- Le pacing sur Wine : le jeu tourne libre à 60,000 Hz, sans synchronisation avec l'affichage.
- Le plantage non déterministe au démarrage (§14).
- Le build de base x87 et le build AMD 3DNow! ne sont pas cartographiés.
- Le pressage bundle I-O DATA (GA-TNT2) n'a jamais été vu.
- Les mesures de performance sont des remarques ponctuelles et ne sont pas systématiques.

---

## 18. Outils et méthodes réutilisables du dépôt

L'auteur a lu les binaires avec **pefile**, **capstone**, **unshield**, **Unicorn**, les canaux de debug de Wine et WinDbg. Le dépôt contient du code réutilisable tel quel :

| Besoin | Où |
| --- | --- |
| Lire les images disque (`.cue`, `.iso`, `.bin`, dossier, `data1.cab`) | `sr2-patcher.py` : `parse_cue`, `data_track`, `class DataTrack`, `iso_entries`, `iso_root`, `class DiscFile`, `open_source` |
| Lire le cabinet InstallShield 5 (deux formats) | `class Cabinet` |
| Copier les pistes audio du disque 2 en WAV | `WavWriter`, `audio_spans`, `rip` (sortie : `music\trackNN.wav`) |
| Dumper une feuille `.TXR` en PNG | `tools/txrdump.py` |
| Comparer des disques et lister les fichiers qui diffèrent | `tools/discsurvey.py` |
| Faire tourner un morceau de code x86 sous émulation avec une PE mappée et relocalisée | `tools/uctest.py` et les `tools/*test.py` |
| Afficher à quel drapeau de menu chaque action de manette tombe | `tools/padbits.py` (exécute le wrapper d'entrées de l'exe sous Unicorn) |
| Lire un journal de frames | `tools/frames.py` (fréquence, intervalles, rattrapages, pires écarts) |
| Interroger un hôte réseau sur UDP 47626 | `tools/query.py` |
| Serveur d'annuaire et relais | `net/directory.py` |
| Compiler la DLL réseau | `net/build.py` (mingw i686) |
| Générer les assets de prompts et de libellés | `tools/prompts.py`, `tools/labels.py` (Pillow, polices libres) |

Techniques de patch à connaître si vous voulez les comparer à une recompilation :

- **L'annexe** : une section `.sr2` ajoutée à chaque fichier, qui contient les stubs.
- **Aucune source n'écrit d'adresse de l'exe** : les adresses sont des placeholders (`*_MAGICS`) remplis depuis la ligne `BUILDS` du build. `asm/build.py` refuse une source qui contient une adresse littérale `0x4xxxxx`–`0x6xxxxx` hors commentaire.
- **Les stubs de DLL sont position-indépendants** (`call`/`pop`) et **suppriment les entrées de relocation** des octets qu'ils remplacent, sans quoi le chargeur ajouterait le delta de relocation dans du code neuf.
- **Le patcher vérifie chaque fichier connu avant d'écrire** (taille et MD5), et refuse tout fichier qui n'est pas un build sain.
- Les sources assembleur sont dans `asm/` (une trentaine de fichiers, `bgrow.asm` est le plus long avec 812 lignes). Elles sont assemblées avec nasm, et le code machine est écrit dans `sr2-patcher.py` (11 837 lignes) entre des marqueurs GENERATED.

---

## 19. Où lire quoi dans l'archive

| Besoin | Fichier |
| --- | --- |
| Le jeu tel que livré : builds, Musashi, démarrage, fichiers, deux disques | `docs/GAME.md` |
| Où est quoi : dépôt, régions du script, adresses de l'exe et des DLL, sites par patch | `docs/MAP.md` |
| Ce que fait chaque patch, au niveau de l'octet | `docs/NOTES.md` |
| Pourquoi tout ce travail pour le widescreen, et les exceptions du moteur 2D | `docs/WIDESCREEN.md` |
| Modèle d'entrées, XInput, DirectInput 8, menus, prompts, page Device Settings | `docs/GAMEPAD.md` |
| Le protocole réseau de l'exe, la DLL de remplacement, ports et serveurs | `docs/NETWORK.md`, `net/README.md` |
| Comment construire, tester et publier le patcher | `docs/DEVELOPING.md` |
| Le source de chaque morceau de code machine installé | `asm/*.asm`, `asm/README.md` |
| Tables de fingerprints, sites et adresses des quatre builds | `sr2-patcher.py`, `BUILDS` |

Le dépôt est sous **licence MIT**, qui couvre le patcher, ses outils et sa documentation, **pas le jeu ni les octets cités**. Le jeu appartient à SEGA. Le projet est le successeur de `v-on-patcher`, avec le support DigiCube/MediaKite de chmcl95.

L'auteur précise qu'un LLM a servi à écrire une grande partie de l'assembleur et de la documentation, et que **la rétro-ingénierie** (les adresses et les comportements) vient du traçage et du débogage du jeu en cours d'exécution.
