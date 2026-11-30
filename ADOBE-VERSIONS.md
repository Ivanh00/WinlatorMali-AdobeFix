# Winlator Mali AdobeFix – verzije i uputstvo za instalaciju

Fork Winlator Mali 1.2.1 (Bionic) prilagođen za **Adobe Photoshop CC 2015** i **Adobe Illustrator CC 2015**
na tabletu **Samsung Galaxy Tab S11 Ultra** (MediaTek Dimensity / Mali GPU).

Isti dokument postoji na sve tri grane. Svaka grana je jedna verzija:

| Verzija | Grana | Photoshop | Illustrator | Za koga |
|---|---|---|---|---|
| 1 | [`bionic-mali-1.2`](https://github.com/Ivanh00/WinlatorMali-AdobeFix/tree/bionic-mali-1.2) | ✅ radi | ❌ interfejs iskošen, praktično neupotrebljiv | stabilna verzija za Photoshop |
| 2 | [`illustrator-fix`](https://github.com/Ivanh00/WinlatorMali-AdobeFix/tree/illustrator-fix) | ✅ radi | ✅ radi uz `aifix` (ručna instalacija) | razvojna verzija sa dijagnostičkim alatima |
| 3 | [`adobefix-final`](https://github.com/Ivanh00/WinlatorMali-AdobeFix/tree/adobefix-final) | ✅ radi | ✅ radi uz `aifix-install.exe` (jedan klik) | **preporučena** |

`aifix` (ispravka za Illustrator) je zaseban Windows DLL koji se instalira **unutar kontejnera** – ne zavisi
od verzije aplikacije, pa se može dodati i verziji 1.

---

## Verzija 1 – `bionic-mali-1.2` (Photoshop)

**Šta sadrži**
- Ispravka rušenja Winlatora pri pokretanju Adobe programa: Wine pravi prozor širine 65535 piksela, što je
  prelazilo 16-bitni opseg i rušilo aplikaciju (`capacity < 0`). Takvi prozori se sada skraćuju umesto da ruše
  aplikaciju.
- Provere ispravnosti X11 zahteva (veličine prozora i pixmapa, GetImage) i dijagnostički log `AdobeFix`.
- Box64 preset *Adobe Compatibility* i flavor `adobefix` (zasebna aplikacija `com.winlator.adobefix`).

**Photoshop CC 2015:** radi.

**Illustrator CC 2015: ne radi kako treba.** Pokreće se, ali su panel sa alatkama, kontrolna traka, dijalozi
(npr. „What's New”) i ikonice **dijagonalno iskošeni**, a meniji i alatke često ne reaguju. Ovako izgleda
(snimak napravljen unutar Wine-a):

![Illustrator „What's New” – iskošen prikaz](docs/images/illustrator-whats-new-skewed.png)

![Illustrator glavni prozor – iskošen panel sa alatkama i kontrolna traka](docs/images/illustrator-main-window-skewed.png)

Uzrok nije u Winlatoru nego u Wine-u (vidi [Tehnički uzrok](#tehnički-uzrok)); ispravlja ga `aifix`
(verzije 2 i 3).

---

## Verzija 2 – `illustrator-fix` (razvojna)

Sve iz verzije 1, plus:
- ispravke iscrtavanja slika u Winlatorovom X serveru (1-bitne slike, dužina reda, sečenje na ivicama,
  ShmPutImage offset, GetImage; GC funkcije osim COPY više ne ruše aplikaciju);
- dijagnostički alati korišćeni pri traženju greške: stavka menija **Dump windows (debug)**, `wincapture.exe`,
  workflow za patchovani `d2d1.dll`;
- `aifix` u dijagnostičkoj varijanti: ispravka radi, a **uvek** upisuje log u `D:\aifix.log`.

Illustrator radi uz ručnu instalaciju `aifix` – vidi [Ručna instalacija aifix](#ručna-instalacija-aifix).

---

## Verzija 3 – `adobefix-final` (preporučena)

Sve iz verzije 2, plus:
- **`aifix-install.exe`** – instalacija ispravke za Illustrator jednim klikom (i uklanjanje);
- `aifix` bez dijagnostike (log samo uz `AIFIX_LOG=1`);
- uklonjeni dijagnostički alati iz verzije 2;
- **stalni ključ za potpisivanje APK-a**: svaki novi APK sa ove grane instalira se preko prethodnog bez gubitka
  kontejnera (ključ je u GitHub Secrets repozitorijuma);
- workflow *Publish draft release* koji APK i `aifix` pakuje u (neobjavljeni) GitHub release.

---

## Korak 1 – Napravi APK

1. Na GitHub-u otvori **Actions** → **Build Winlator Mali APK** → **Run workflow**.
2. Izaberi granu (verziju): `bionic-mali-1.2`, `illustrator-fix` ili `adobefix-final`.
3. **Flavor:** `standard` (aplikacija `com.winlator.mali`, zadržava postojeće kontejnere pri ažuriranju).
   `adobefix` je zasebna aplikacija sa svojim kontejnerima.
4. **Build type:** `debug` ili `release` (oba rade; na `adobefix-final` oba su potpisana stalnim ključem).
5. Kad se build završi (≈ 3 min), na dnu stranice builda u **Artifacts** preuzmi `winlator-mali-standard-…`.
   Artifacts se brišu posle 14 dana – APK sačuvaj kod sebe.

## Korak 2 – Instaliraj APK

> ⚠️ **Potpis APK-a.** Android dozvoljava instalaciju preko postojeće aplikacije samo ako je APK potpisan istim
> ključem. Buildovi sa grana `bionic-mali-1.2` i `illustrator-fix` dobijaju **nasumičan** ključ pri svakom buildu,
> pa se ne mogu instalirati jedan preko drugog („Aplikacija nije instalirana”).
> Deinstalacija aplikacije **briše sve kontejnere** (i instalirane Adobe programe).
>
> Buildovi sa `adobefix-final` imaju **stalni** ključ: prvi put je potrebna deinstalacija stare verzije, a posle toga
> se svaki novi build instalira normalno preko prethodnog.

1. Kopiraj APK na tablet i otvori ga (dozvoli instalaciju iz nepoznatih izvora ako Android pita).
2. Ako stiže poruka „Aplikacija nije instalirana”, potpis se razlikuje (vidi upozorenje iznad).
3. Pri prvom pokretanju sačekaj da Winlator raspakuje sistemske fajlove.

## Korak 3 – Kontejneri

Za svaki program napravi poseban kontejner (**Containers → +**). Provereno sa:

| | Photoshop CC 2015 | Illustrator CC 2015 |
|---|---|---|
| Wine | `9.7-x86_64-2` (Box64) | `11.0-3-arm64ec` (FEXCore) |
| DX wrapper | `dxvk+vkd3d` | `wined3d` |
| Graphics driver | `wrapper` | `wrapper` |

Druge kombinacije Wine/DX wrapper-a sa `aifix`-om nisu proverene (iskošenje se javlja u svim, a `aifix` ne zavisi
od njih, pa bi trebalo da rade).

Instaliraj Adobe programe u kontejner kao na Windowsu (instaler pokreni iz **File Manager**-a kontejnera).

## Korak 4 – Photoshop

1. Pokreni Photoshop.
2. Poruka *„Photoshop has encountered a problem with the display driver…”* je očekivana: Photoshopov test
   grafičke kartice (`sniffer.exe`) ne radi pod Wine-om, pa Photoshop radi bez GPU ubrzanja. Klikni **OK**.
3. Poruka o *3D funkcijama i 512 MB vRAM-a*: označi **Don't show again** → **OK**.
4. Ako se pojavi *„The Libraries extension could not be loaded because it was not properly signed”*
   (nije obavezno): napravi fajl `adobe-cep.reg` sa sadržajem ispod, pa ga uvezi u kontejneru
   (`C:\windows\regedit.exe` → **Registry → Import**):
   ```
   Windows Registry Editor Version 5.00

   [HKEY_CURRENT_USER\Software\Adobe\CSXS.6]
   "PlayerDebugMode"="1"

   [HKEY_CURRENT_USER\Software\Adobe\CSXS.7]
   "PlayerDebugMode"="1"
   ```
5. Ako meniji i ikonice ne reaguju odmah posle pokretanja, verovatno je otvoren dijalog iza glavnog prozora:
   pritisni **Enter** ili **Esc**, ili pokreni Photoshop ponovo.

## Korak 5 – Illustrator (aifix)

### Instalacija jednim klikom (verzija 3)

1. Na GitHub-u: **Actions** → **Build aifix (Illustrator display fix)** → poslednji uspešan build na grani
   `adobefix-final` → **Artifacts** → `aifix` (ili iz draft release-a, ako postoji).
2. Raspakuj i kopiraj **`aifix-install.exe`** u **Download** folder tableta (u Winlatoru disk **D:**).
3. Pokreni Illustrator kontejner, u **File Manager**-u otvori `D:\aifix-install.exe` i potvrdi sa **OK**.
   Program pronalazi `Illustrator.exe` u `C:\Program Files\Adobe\…`, kopira `msimg32.dll` pored njega i
   podešava *native* override za `msimg32` **samo za Illustrator.exe**.
4. Pokreni Illustrator – panel sa alatkama, kontrolna traka i dijalozi se prikazuju ispravno.
5. Ponovno pokretanje `aifix-install.exe` nudi **ažuriranje** ili **uklanjanje** ispravke.

### Ručna instalacija aifix

(Verzija 2, ili ako instaler ne može da se koristi.)

1. Iz artifakta `aifix` uzmi `msimg32.dll`.
2. Kopiraj ga u
   `C:\Program Files\Adobe\Adobe Illustrator CC 2015\Support Files\Contents\Windows\` (pored `Illustrator.exe`).
3. Pokreni `C:\windows\system32\winecfg.exe` → kartica **Libraries** → upiši `msimg32` → **Add** →
   izaberi ga → **Edit** → **Native then Builtin** → **OK**.
4. Pokreni Illustrator.

Uklanjanje: obriši `msimg32.dll` iz Illustrator foldera i `msimg32` iz winecfg → Libraries.

### Napomene za Illustrator

- Pokretanje traje dugo (do par minuta); Wine pri tome čeka na WMI upit – sačekaj pre nego što zaključiš da je
  zaglavljen.
- Log ispravke (verzija 3): u podešavanjima kontejnera dodaj promenljivu okruženja `AIFIX_LOG=1`; log se piše u
  `D:\aifix.log`.
- **Nemoj** zamenjivati `gdiplus.dll` Microsoftovom verzijom – Illustrator se sa njom ne pokreće.

---

## Tehnički uzrok

Illustrator crta panele, kontrolnu traku, dijaloge i ikonice u svoje bafere čiji su redovi poravnati na
16 bajtova i tu dužinu reda navodi (`BITMAP.bmWidthBytes`, stride u `GdipCreateBitmapFromScan0`). Wine-ov
`CreateBitmapIndirect` **ignoriše `bmWidthBytes`** i čita redove dužine tačno `širina × 4` bajta, pa se kod svake
širine koja nije deljiva sa 4 svaki red pomeri za 1–3 piksela – otuda dijagonalno iskošenje
([WineHQ bug 49100](https://bugs.winehq.org/show_bug.cgi?id=49100)).

`aifix` je zamenski `msimg32.dll`: samo u procesu `Illustrator.exe` preusmerava `CreateBitmapIndirect`,
`CreateBitmap`, `SetBitmapBits` i `GdipCreateBitmapFromScan0` Adobe modula i prepakuje bafer na redove tačne
dužine kada je pozivalac naveo duži red. Sve ostalo prolazi nepromenjeno. Izvorni kod: `tools/aifix/`
(na granama `illustrator-fix` i `adobefix-final`).
