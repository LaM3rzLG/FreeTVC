# freeTVC — tervek és a GitHub-hibajegyek állapota

Közös (Windows + Mac), nem platformfüggő fejlesztések. A Mac-es fordítás/futtatás: `MAC_ALLAPOT.md`.

## Issue #1 „Missing features need to be implemented” (belaszalontai) — állapot 2026-11-02
- 1. kártyahely a felületen: KÉSZ (ed4863b) · 5. MCP `card256`: KÉSZ (a3647ee)
- 2. videófelvétel: **KÉSZ** (v1.2.0, 2026-11-07; az #1 issue-ban jelezve). Korábban: Kész: `FrameSink` a Video-ban, `VideoRecorder` (`frontend/common`,
  ffmpeg gyerekfolyamat: RGB cső → x264 MP4, hang f32 fájlba, a végén AAC-vel összefűzve), `--video FILE` (headless),
  saját kis ffmpeg (`tools/release/build_ffmpeg.sh`, 3,5–4,3 MB) a csomagok `ffmpeg/` mappájában. Hátra: GUI (alsó sor,
  külön menü kamera ikonnal — a felhasználóval megbeszélni), monitor, MCP. Csak az élő kép (a felhasználó kérése).
- 3. billentyűzetkiosztás: **KÉSŐBBRE** (2026-11-02). A rajz már megvan (`keyboard_editor.cpp`, a TVC-gombok alatt a
  gép-gombok); hiányzik: csak megnézős mód menüből/gyorsbillentyűvel (~1-2 óra), Mac-es alapkiosztás `mac.keys`
  (a MacBookon nincs jobb Ctrl = FIRE és számbillentyűzet = 2. joystick; ~1 óra), esetleg gamepad (~1 óra).
- 4. About + „Bronze” sötét betű: **KÉSZ** (a szöveg a kinézet világos színeivel; az #1 issue-ban jelezve 2026-11-07)

## PC-teendők az 1.3.1 után (2026-11-08)
- A Windows-gépen (Remote Control session, `ListAgents`): `C:\TVC\FreeTVC` `git pull` a main-en; `gh release download v1.3.1 -p "freeTVC-1.3.1-windows-x64.zip"`
  -> `C:\TVC\FreeTVC\release\freeTVC-1.3.1-windows-x64`, `freetvc-headless.exe --version` = 1.3.1; a Befosás `CLAUDE.md` teszt-emulátor
  útja erre (commit + push a Befosas repóban); a próba-mappák (`release\frame-pacing`, `icon`, `icon2`, `icon3`, `present-timing`) törölhetők.
- A PC mentett beállításában a TVC256k++ a 0. slotban van, ezért a lemezes autostart hibát ad ("slot 0, the disk card's, holds the card256");
  a felhasználó döntse el, átállítsuk-e.
- Nyitott (nem PC): Mac `.app` csomag (Finder-ikon); teljes képernyős tearing-ellenőrzés Macen; Linuxon a sima megjelenítés nincs kipróbálva.

## FreeSync / G-Sync (megbeszélve 2026-11-30; még nincs elkezdve)
- **Előtte:** a képkeverés javítása (`blend-clock` ág): Windowson még ki kell mérni, Macen ellenőrizni, csak utána mehet a `main`-be.
- **Cél:** ha a FreeSync / G-Sync biztosan működik a freeTVC ablakában, a kép a TVC ütemében jelenik meg (49,76 Hz vagy többszöröse), keverés nélkül.
  Ha nem működik vagy nem biztos, marad a képkeverés (a Hovagta miatt kell).
- **Kikapcsolható legyen (a felhasználó kérése).** A **Hz gomb jobb gombos menüjében** legyen egy **G-Sync/FreeSync** almenü (a felhasználó kérése).
  Javaslat: benne *Automatikus / Ki*, ugyanez a Beállítások → Kép alatt és a `freetvc.ini`-ben. A menü most csak bekapcsolt keverésnél nyílik
  (Élesség): ezután mindig nyíljon, az Élesség csak keverésnél legyen állítható. *Ki* = mint most
  (képkeverés a saját beállítása szerint). Csak a freeTVC működését állítja, a videókártya és a monitor beállítását nem.
- **Először próba** a Windows-gépen (180 Hz-es külső és 144 Hz-es beépített kijelző, RTX 5050 + Radeon 780M; az OpenGL mindkettőn a Radeonnal
  rajzol): mit tudnak a kijelzők, és tényleg igazodnak-e. Az érzékeléshez NVAPI / ADLX jöhet szóba (a licencet ellenőrizni: GPL).

## TVCnet, magnóportos WiFi modul (1.3.4, `tape-wifi-dongle` ág; 2026-11-19)
A TVCnet hardvere, protokollja és firmware-je: https://github.com/Deybacsi/TVCnet (`HARDVER.md`, `PROTOKOLL.md`).
- KÉSZ: a firmware közös része (`common/`: keret, vonali kód, modem) a freeTVC magjába fordul (FetchContent, mint az SDL3);
  `TapePort::tape_motor` mindkét motorbitet kapja; `TapeSockets` (a magnó a másik aljzatban), `TapeTvcnet` (UART a motorvonalon,
  impulzusszélesség-kód a 59h b5-ön), hálózat curl-lel (`TvcnetNetwork`); `--tvcnet*`, ini kulcsok, Tape menü, monitor `tvcnet`, MCP;
  `core.tvcnet` teszt, `tools/tvcnet/run_checks.sh`, GUI-ban is kipróbálva. Leírás: `docs/design/media.md`.
- KÉSZ (2026-11-23): a freeTVC a https://github.com/Deybacsi/TVCnet egy rögzített commitját húzza le (`third_party/CMakeLists.txt`,
  `FREETVC_TVCNET_COMMIT` + SHA256). Minden configure megnézi (`git ls-remote`), van-e újabb a `main`-en, és ha igen,
  figyelmeztet; `tools/tvcnet/update_pin.sh` állítja a rögzítést a legfrissebbre (utána fordítás és tesztek). Fejlesztéshez
  `-DFETCHCONTENT_SOURCE_DIR_TVCNET=<helyi TVCnet checkout>` (Macen `TVCNET_DIR=<checkout> tools/mac/build_mac.sh`).
- HÁTRA: az ESP32-S3 firmware (`esp32s3/`, PlatformIO) lefordul, de valódi hardveren még nincs kipróbálva; HTTPS tanúsítvány-ellenőrzés nélkül.
- KÉSZ (2026-11-23): TCP (`OPEN`/`SEND`, a gépen saját socket-szállal) és a Hayes modem (`TERM`, 30h: AT parancsok,
  `ATD`, `+++`, `ATO`, `ATH`, `AT&G`); protokoll verzió 2. A TVC oldali tesztprogramok a firmware repó `tvc/` mappájában
  vannak (`ping`, `get`, `tcp`, `hayes`); `tools/tvcnet/run_checks.sh` mind a négyet lefuttatja helyi HTTP és TCP echo
  szerver ellen. Az ESP firmware lefordul (PlatformIO 6.2.0-val; a 6.2.0-post.1 a platformnak „túl régi”), a valódi
  dongle-ön még nincs kipróbálva.
- KÉSZ (2026-11-23): TVC BASIC példák a firmware repó `tvc/basic/` mappájában (`PING`, `WIFI`, `GET`, `TERM`, listaként és
  CAS-ként, gépi kódú segéddel); freeTVC-ben begépelve, CAS-ból visszatöltve kipróbálva.
- KÉSZ (2026-11-30, a PR #2 átnézése után): a TCP-küldés nem állítja meg az emulátort (4096 bájtos sor, `BUSY`, nem blokkoló
  socket); letöltésenként saját, zárt ideiglenes mappa; a `curl` URL-minták, beállítófájl és proxy nélkül fut, az új kérés és a
  `CLOSE` leállítja; a gép saját (loopback) címei tiltva, átirányítás után is (`--tvcnet-loopback` engedi, nem mentődik);
  `run_checks.sh`: állítható portok, érthető hiba foglalt portnál. Macen kipróbálva: `run_checks.sh`, célzott próbák a hálózati
  osztályon (lejárt és más névre szóló HTTPS-tanúsítvány: 46h). A freeTVC ellenőrzi a tanúsítványt, az ESP firmware nem.
- Windows (2026-11-30, `aa64bb4`): a csomag lefordul (Actions); a hálózati osztály külön tesztprogrammal, MSYS2 GCC-vel jó (loopback-tiltás,
  http/https, a letöltés leállítása, nem olvasó TCP-szerver). Utána: az URL nem ASCII bájtjai `%XX`-ként mennek a `curl`-nek (ez csak Macen kipróbálva).
- HÁTRA: Windowson maga a program (az alkalmazásvezérlés letiltotta), az átirányítás, az ékezetes TEMP útvonal és a `ctest`. A firmware Hayes kódja (`common/src/hayes.cpp`) nem nézi a
  `tcp_send` válaszát, ezért tele sornál (`BUSY`) a `TERM` bájtjai elvesznek: a TVCnet repóban javítandó.
- Később: a valódi TVC időzítési határainak mérése (PROTOKOLL 9. fejezet).

## Játékmentések (megbeszélve 2026-11-07; alap kész az 1.3.0-ban)
A megbeszélt működés:
- **Mentés:** memóriakép és konfiguráció (melyik kártya melyik slotban, EPROM-mal és állapottal), a felcsatolt útvonalakkal
  (kazetta, lemez, SD-kép, NanoSD-mappa, 256K++ pendrive). A lemez, az SD és a mappák tartalma nem kerül bele.
- **Hely:** `SaveState/<játék>/<dátum idő>.tvcs` + `.png`. A gyorsmentés is dátummal megy, a beállítások közé `save_dir` kerül.
- **Visszaállítás:** előbb minden útvonal ellenőrzése. Ha valami hiányzik: *Tallózás… / Betöltés nélküle / Mégse*
  (Mégse esetén a gép érintetlen). Tallózás után ellenőrizni, hogy a mentéskor nyitott fájl megvan-e az új mappában.
- **Az átállás csak a játék idejére szól:** reset vagy kilépés után vissza a saját beállításra (a beállításfájl nem változik).
- **Gyorsmentés:** a gép nem áll meg, csak egy felirat jelenik meg. Menüből mentéskor vagy betöltéskor a gép áll, a kép sötét.
- Menüpont: „Mentések mappájának megnyitása”, plusz **egy kis gomb a Dashboardra**. Linux, Windows és Mac.

Állapot:
- KÉSZ (MCP-n tesztelve): MEDI + NanoSD/pendrive, GAME blokk, `game_saves` modul, `MediaControl::snapshot_check`
  és `snapshot_load_moved` (egy áthelyezett mappa a benne lévő fájlokat is viszi), MCP `game_saves` eszköz.
  Leírás: `docs/design/media.md` „Game saves”.
- KÉSZ (1.3.0): GUI — F9 / ikon a TVC gomb mellett, név bekérése sötét képpel, felülírás kérdés, jobb klikkes lista.
- HÁTRA: betöltés előtti ellenőrzés tallózós ablakkal (hiányzó mappa), visszaállás a saját konfigra resetkor,
  GameCard menüből választott játék felismerése (EPROM-lap figyelése) — a felhasználóval még nincs eldöntve.

## Ep128web (kks2003.github.io/Ep128web) — mit tud, amit mi nem (felmérés 2026-11-06)
Böngészős ep128emu (Varga István, GPL-2, WebAssembly) Enterprise + TVC géppel. A tények angolul:
`docs/hardware/tvc-hardware.md` §9 (2dfx, UPM). Repó: github.com/kks2003/Ep128web.
- **MCP-ben nem több**: Node + Playwright vezérli a böngészőt (`mcp/server.js`, 19 eszköz: start, gépválasztás, fájl,
  gépelés, képernyőszöveg, kép, memória, disasm, töréspont, snapshot, `eval_js`). Ötletnek: `wait_text`, `screen_text`.
- **Debuggerben ötletek**: visszalépés (utolsó 40 állapot), 65536 utasításos trace, Lua- és JS-szkript.
- **UPM** — mi már most is elfogadjuk az UPM kártya-EPROM-ot (B3A567AD) `hbf.rom` néven, de nincs kipróbálva. Teendő:
  1. ROM-ok: UPM kártya-EPROM (tvc.homeserver.hu `cas/odor/UPM.FDR`) és UPM cartridge (49202, `tvcupm_c.rom`) felvétele
     az autofetch-be saját néven (pl. `hbfupm.rom`, `upm.rom`), `--disk-rom upm`, menü: „Lemezkártya: UPM”. ~1-2 óra.
  2. Kipróbálás egy UPM lemezzel (CP/M 2.2, 720 KiB, 4 foglalt sáv, 2 KiB blokk); a FDC-emuláció elvileg kész.
  3. Lemez-autostart: CP/M lemez felismerése (nem FAT12) → UPM ROM + cartridge, RETURN a `*` után. ~2-3 óra.
  4. Üres UPM lemez létrehozása (E5h-val töltött kép) a lemez menüben. ~1 óra. Összesen ~1 nap, kockázat kicsi.
- **2dfx grafikus kártya** (Vaczkó Károly): saját sprite/2D/3D grafika F8h/F9h porton, a TVC képe fölé (/EXTC). A mi
  TVC256k++ overlay-ünk ugyanazon az úton jön be, erre ráépülhet. Két út:
  - A) **A szerző MIT-es C99 könyvtárát átvenni** `third_party/twodfx/`-be (THIRD_PARTY.md), az Elite/Wriggler demóadatok
    nélkül (azok nem MIT-esek → a C9h, D3h–D5h demó kimarad). Bekötés: port F8h/F9h, VSYNC/HSYNC hívás, /INT, overlay a
    paper területén, snapshot. A szerző a hardverrel vetette össze. ~2-3 nap.
  - B) Tiszta szobás újraírás a `COMMAND_REFERENCE.md`-ből (32 KiB leírás): sok hét, és a demók nélkül nincs mihez mérni.
  - Javaslat: A). Kérdés a felhasználónak: az AGENTS.md „clean room” szabálya más emulátorok kódjára vonatkozik; ez a
    kártya szerzőjének saját, MIT-es könyvtára (mint a reSID) — rendben van-e így átvenni?
  - Ütközések: a mi SID kártyánk E0h–FFh-t foglal (benne F8h/F9h) → 2dfx mellett a SID kártya E0h–F7h-ra szűkül, vagy
    a kettő kizárja egymást. Az Ep128web-ben a 2dfx és a TVC256k++ nem mehet együtt (mindkettő overlay).
  - 8 MiB erőforrás-RAM: a visszatekerés (rewind) snapshotjaiba csak a változott részt szabad tenni, különben túl nagy.
  - Nyitott: Graphics 4 módban teljes vagy fél felbontás? (Ep128web: fél; a mi HBA-2 olvasatunk: teljes.)

### 2dfx — félkész, `2dfx` ág (2026-11-06, Windows; folytatás a Macen)
- A felhasználó döntése: a szerző MIT-es könyvtára átvéve (`third_party/twodfx/`, THIRD_PARTY.md), a C9h és a D3h–D5h
  demó nélkül (Wriggler/Elite adatok). A TVC256k++ és a 2dfx kizárja egymást (Ep128web: mindkettő EC0-3, /EXTC);
  a SID kártya mehet mellé, F8h/F9h a 2dfx-é (2026-11-06).
- Kész: `CardKind::TwoDfx` (`src/core/cards/twodfx_card.*`), bármely slot; F8h/F9h a `Machine::io_read/io_write`-ban;
  overlay a papíron (raw X 126, Y 49 = a BASIC papír bal felső sarka), 4 és 16 színben minden 2. 2dfx-pixel,
  duplázva (Ep128web; a „minden 4.” a Wolf3D címképének ditherét csíkokra bontotta); /INT a raszter-latch-ekből; reset = bekapcsolás (Ep128web README ⚑); headless `--2dfx [SLOT]`
  (alap 2; `--card256`-tal hiba); pillanatkép elfogadja a kártyát, de a 2dfx állapotát NEM menti.
- Másolatok (rewind) egy közös 2dfx-eszközön osztoznak (8 MiB RAM nem másolódik) → a rewind a 2dfx-et nem állítja vissza.
- Kipróbálva (headless, 64k+-2.2): Cube (tvc.homeserver.hu `Cube_2dfx.zip`) — forgó kocka hat színnel, egyezik a
  honlap képével.
- Wolf 3D (`Wolf3d_2dfx.zip`) megy (2026-11-06, Mac, headless): címkép és játék (HUD, fegyver). A hiba nem a 2dfx-ben
  volt: a gazdagépes kazetta a nyers `.bin` adatfájlokat CAS-nak nézte, és 144 bájtot levágott belőlük. Most a nem
  `.CAS` kiterjesztésű fájlt bájtra pontosan, pufferelt fájlként adja, ahogy a NanoSD kártya (`host_cassette.cpp`).
  A 9300h–9400h körüli ciklus csak a SPACE/ESC-re váró billentyűolvasás volt.
- GUI (2026-11-06, a felhasználó kipróbálta): Kártyák menü és Beállítások → Kártyák „2dfx grafikus kártya” slotválasztóval,
  ini `twodfx` (yes/no/0-3), `--2dfx [SLOT]`; csak a TVC256k++ van kizárva (mindkét irányban);
  a felhasználó döntése: minden más kártya mehet mellé, a SID kártya ekkor E0h–F7h-t kapja (kipróbálva SID + Multichip +
  soros kártyával). hu.po kész.
  Kipróbálva még: AnyShow2dfx (tvc.homeserver.hu 2026/Kis_Róbert(AnyStone), 15 kép) — jó.
- Dokumentálva (2026-11-06): cards.md „2dfx graphics card”, tvc-hardware.md §9, media.md, status.md, MAC_ALLAPOT.md, skill.
- MCP `media` `twodfx_on`/`twodfx_off` + `status`, monitor `2dfx` kész (2026-11-06).
- Mentés kész: pillanatkép és visszatekerés (a könyvtár mentése tömörítve; Wolf3D címképnél 482 KB, visszatöltve jó).
- Hiányzik: unit teszt.
- A Windows-gépen az Intelligens alkalmazásvezérlés (Smart App Control) letiltja a friss, aláíratlan fordítást.

## FOLYAMATBAN: GUI-átalakítás és UPM — átadás (2026-11-06 este, Mac)
Ág: `gui-upm` (a `main`-ből; a `main` = v1.1.0 + videófelvétel headless). Minden lefordul (`ninja -C build/mac-release`),
a felhasználó a GUI-ban végignézte és jóváhagyta az alábbiakat; kiadva az 1.2.0-ban (2026-11-07, a `main`-be olvasztva).
- **Alsó sáv (strip)** 1,5×: bronze skin `metric.strip.height = 45`, új kulcs `font.strip.size = 22` (`Skin::font_strip_size`,
  0 = `font.ui.size`); a sávból nyíló menük is ekkora betűvel (`PushFont(nullptr, …)` a menük körül, `play_view.cpp`).
  A felhasználó `sajat.skin`-je még a régi bronze másolata (30/—).
- **Gép gomb** = rajzolt mini TVC ikon (`DeckRow::tvc`, a választott „A” változat 90 %-on); súgó: „Gép és ROM-ok: <preset>”.
- **Gépmenü**: `TVC 32K · BASIC 1.2`, `TVC 64K · BASIC 1.2`, `TVC 64K+ · BASIC 2.1`, `TVC 64K+ · BASIC 2.2` (MenuItem shortcut
  oszlop = BASIC; `PushID` a két „TVC 64K+” miatt). A 32k+HBM preset nincs a listában: Kártyák menü alján „HBM 32 KiB
  RAM-kártya” (csak 32K-n látszik, a 32k ↔ 32k+hbm presetet váltja).
- **Kártyák menü**: csak `Slot 0`…`Slot 3` + a kártya neve (üresnél „Üres”, halványan, a leghosszabb név szélességén
  középen; a címke szóköz-kitöltés, a szöveg rárajzolva). Slot ▸ lista: Üres, HBF (csak slot 0), GameCard, Multichip,
  TVC256k++, 2dfx, NanoSD, soros. Csere: a régi kártya kikerül (`take_out`), a másik slotból áthelyez. A bent lévő,
  beállítható kártya neve maga nyíló almenü (`draw_card_extras`): HBF (lemezek A–D, gyors lemez, „Lemezes rendszer”:
  VT-DOS 1.1 / 1.2 / UPM — az UPM még szürke), TVC256k++ (pendrive, egér, flash), NanoSD (SD-mappa), soros (kábel, fájlok).
  A SID-kártya csak a Beállításokban; Nyomtató + Cartridge ideiglenesen a főmenü (névtábla) végén (`draw_ports_menu`).
- **REC ikon** (rajzolt, sarokjelek + piros pont + REC): bal klikk indít/leállít (név: `<program> ÉÉÉÉ-HH-NN óó-pp-mm.mp4`,
  alap: Movies/Videók, `video_dir`), mellette az idő, a pont villog; felvétel közben a TV-kép jobb felső sarkában is
  villog egy piros pont (csak az ablakon). Jobb klikk: menü (indít/leállít, mappa…, mappa megnyitása). Kilépéskor lezár.
- **Fényképező ikon** (REC-szélességű, ugyanolyan sarokjelek): PNG az Asztalra (`screenshot_dir`), a főmenü
  „Képernyőkép” is. Kép és videó 4:3-ban: 1534×1148 (sor ×4, vízszintesen területátlag, `kPixelAspect` a
  `framebuffer.hpp`-ben, `pal_width()`), a videó ffmpeg-gel `scale=…neighbor,scale=…area`.
- **Induló kép**: `data/about/tvc64kplus.png` (a felhasználó fotója, fehér háttér és árnyék kivágva) halványan a TV-kép
  helyén induláskor, bekapcsoláskor és kártyacserénél; a gép közben fut; legalább 2,5 s, amíg a gép nem rajzol (a 64k
  ~5 s fekete), max. 10 s, 0,5 s elhalványulás (`show_machine()` a `main.cpp`-ben).
- **Sáv (2026-11-07)**: slotok · Cart (elforgatott cartridge ikon + „Cart”/név, egy gomb, Cartridge menü) · gép ·
  billentyűzet ikon (menü: Szimbolikus/Pozíciós/Kiosztás ▸) · hangszóró (némítva piros áthúzás) · 5,25" floppy (kártya
  nélkül halvány) · kazetta (szalag nélkül halvány) · ▶ (szürke szalag nélkül) … üzenet … REC · fénykép · % · freeTVC
  (jobbra, főmenü). Gépmenü fejléce „Verzió” középen.
- **freeTVC főmenü (2026-11-07)**: Program betöltése · Legutóbbi programok ▸ (10, ini `recent`, `|` választja el) ·
  Újraindítás · Pillanatkép ▸ · Teljes képernyő · Kinézet ▸ · Nyelv ▸ · ROM-ok letöltése · Beállítások · Munkapad ·
  Névjegy · Kilépés. Billentyűzet, képernyőkép, teljes raszter, kazetta kivétele kikerült. Nyomtató: saját ikon a REC
  előtt (halvány/világos/sárga nyomtatáskor). Magnó: kazetta (forgáskor analóg hullám a valódi jelből, 1,5 ms) ·
  ▶ + számláló · ■ · ◀◀; menü csak a kazettán; a magnó és a lemez menüje fejléc nélkül.
- **Lemez és cartridge (2026-11-07)**: floppy menü első pontja „Program közvetlen betöltése” (csak .dsk/.img,
  `disk_autostart` akció → `open_program`); a „Program betöltése” nem fogad CRT-t (szűrő + üzenet: Cart gomb); a Cartridge
  menü fejléc nélkül; a HBF kártya almenüjében csak a „Lemezes rendszer”, a lemezek a floppy ikonon. A gyors lemez marad
  (a felhasználó kérte vissza). `HostTape::disk_autostart` most az első üres meghajtóba teszi a lemezt és `LOAD "B:NÉV"`
  -et gépel — **NYITOTT**: így a SIDSoftEMU B:-ről elakad (a fájljait az A:-n keresi); javasolt: az új lemez mindig A:,
  a régi A: az első üres meghajtóba — a felhasználó még nem döntött.
- **SIDSoftEMU + HBF**: a felhasználónál „nem jó” (2026-11-07), nálam A:-ról (64K/1.2, HBF) a fájlkezelő és a SONG1.STC
  lejátszás megy (IT 5008 Hz, valós sebesség). A felhasználótól még kell: mi a hiba pontosan, melyik gép/slot.
- **Tárolós kártyák betétele (2026-11-07)**: a slot listájában a még nem betett NanoSD és TVC256k++ almenüt kap
  (SD-kártya mappa… / Pendrive mappa… / Flash meghajtó képfájl… / Betétel üresen): a kártya bekerül, és rögtön nyílik a
  tallózó (a meglévő `nanosd_sd` / `card256_pendrive` / `card256_flash` akciók).
- Elvetve: program-autodetect / programlista (a felhasználó: „aki nem tudja, mi kell hozzá, így járt”).
- Hátra a GUI-ból: Nyomtató végleges helye; Ctrl/Cmd+R gyorsbillentyű
  (a CTRL a TVC-nek is kell — megbeszélni); cartridge-mappa (javaslat: `cartridges/` a felhasználói adatmappában, a
  „Cartridge betétele” ott nyílik — a felhasználó még nem döntött); docs (ui.md: strip, menük; user-guide 4.8 GUI rész);
  monitor/MCP parancs a felvételhez; Windowson kipróbálni (felvétel, ffmpeg.exe).
- **UPM** (forrás: tvc.homeserver.hu/html/hardverrom.html#vtdosupm):
  - Kártya-EPROM: `cas/odor/UPM.FDR` = CRC B3A567AD ✓ (a mi `hbf.rom`-ként is elfogadott UPM EPROM-unk).
  - Cartridge: a `cas/odor/TVCUPM1–4.CAR` összefűzése (2868F331) ROSSZ (a gép elszáll). A JÓ: a gyári EPROM,
    CRC **EFCA95FC** = a felhasználó `~/Downloads/UPM/cpmdos1_1/CUPM_DOS.256` első 16 KiB-ja; várhatóan a
    `bin/rom/romgyujtes/(9)upm.zip`-ben is (letöltendő, ellenőrizendő) → autofetch innen, `data/roms.txt`.
  - Kipróbálva (headless): `--preset 64k-1.2 --disk-rom UPM.FDR --cart <EFCA95FC> --disk A:upmlemez.img --key RETURN@250`
    → `*`, `64K UPM SYS READY`, `A>`. Tesztlemez: `cas/upmlemezek.zip` (3 db 720 KiB, a rendszersávok üresek).
  - `~/Downloads/UPM/cpmdos1_1|2`: a „VT-DOS/UPM átkapcsolás” mod EPROM-jai (32 KiB = 2×16 KiB, A14 vált): C = cartridge
    (UPM + VT-DOS 1.1 ill. 1.2 cartridge), D = lemezkártya (UPM.FDR + VT-DOS 1.1 ill. 1.2). Ugyanez: `cas/odor/UPMDOS.CAR/FDR`.
    Felhasználás: a HBF „Lemezes rendszer” választónál VT-DOS ↔ UPM váltás egy kattintással (ahogy a mod is).
  - Teendő: (9)upm.zip autofetch (cart `upm-cart.rom`, kártya `upm.rom`), `--disk-rom upm` + az UPM cartridge betétele
    egy választással (VT-DOS-ra vissza: a cartridge ki), a menüpont élesítése; RETURN a `*` után (autostart); UPM-lemez
    felismerés (nem FAT12, E5h rendszersávok) → UPM autostart; üres UPM-lemez. Melyik gépen: 64K biztosan (32K ❓).

## Elkészült

### Kártyahely választása a felületen (2026-11-01, kérésre)
- Kártyák menü: minden kártya alatt „Behelyezés kártyahelyre” / „Átrakás másik kártyahelyre” almenü (0-3, portokkal; a
  foglalt hely szürke, a benne lévő kártya nevével). Beállítások → Gép: 0-3 gombok minden kártya mellett.
- `freetvc.ini`: `gamecard`, `multichip`, `card256`, `nanosd`, `serial_card` = yes / no / 0-3 (yes = a kártya saját helye).
- A lemezkártya (HBF) marad a 0-son. MCP-vel ellenőrizve: az ini-ből a megadott helyre kerül, átrakás után az ini frissül.
  A menük kattintása: a felhasználó próbálja ki.

### MCP `card256` eszköz (2026-11-01, issue #1 5. pont)
- `registers` / `sprites` (`sprite`, `pixels`) / `tiles` (`rows`) / `ram` (`address`, `length`, `psram`, `format`); mellékhatás
  nélkül (peek_register). Kipróbálva MCP-n: bekapcsolás utáni sapka-sprite pixelre egyezik a képpel, ütközés nem törlődik.
