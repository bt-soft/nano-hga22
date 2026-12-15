# HGA22-vevő

![HGA22-vevő](docs/HGA22-clock.jpg)

A projekt hardveres hátteréről, a HGA22 jel dekódolásának menetéről és a fejlesztés során szerzett tapasztalatokról részletes, képes beszámolót olvashatsz a blogomon. A bejegyzésben a kapcsolási rajzok mellett a működés közbeni méréseket is bemutatom.

- Részletes blogbejegyzés: [electrodiy blog](https://electrodiy.blog.hu/2026/12/12/nano_hga22_pontos_ido_lakihegy_136_5khz_efr_teleswitch)
- Működési videó: [YouTube-videó](https://youtu.be/hH-M-2go_WI)



![blokkdiagram](docs/blokkdiagram.png)


![kapcsolási rajz](wiring-diagram.png)

## A forráskód felépítése

- [main.cpp](src/main.cpp): indítás és a rendszeres feladatok ütemezése.
- [defines.h](include/defines.h): a közös beállítások, köztük a
  dekóderküszöb és a soros diagnosztika kapcsolója.
- [HgaSampling.cpp](src/HgaSampling.cpp): az ADC, az időzítők, a mintapuffer
  és a tápfeszültség mérése.
- [HgaReceiver.cpp](src/HgaReceiver.cpp) és
  [HgaReceiver.h](include/HgaReceiver.h): a vétel, a dekóder és az óra
  állapotának összehangolása.
- [HgaDecoder.h](include/HgaDecoder.h): a rögzített kompenzált döntést és
  korai mintavételezést használó dekóder és a táviratellenőrző.
- [HgaGoertzel.h](include/HgaGoertzel.h),
  [HgaAutoTuner.h](include/HgaAutoTuner.h),
  [HgaCarrierDetector.h](include/HgaCarrierDetector.h),
  [HgaSerialDecoder.h](include/HgaSerialDecoder.h),
  [HgaFrameParser.h](include/HgaFrameParser.h) és
  [HgaTime.h](include/HgaTime.h): a jelfeldolgozás, a keretellenőrzés és
  az időkezelés különálló elemei. Az összetettebb műveletek megvalósítása
  az azonos nevű `src`-beli `.cpp` fájlokban található.
- [HgaDisplay.cpp](src/HgaDisplay.cpp): a kijelző kezelése;
  [HgaDiagnostics.cpp](src/HgaDiagnostics.cpp): a soros vételi diagnosztika;
  [HgaTelegramLogger.cpp](src/HgaTelegramLogger.cpp): a hex–ASCII táviratnapló.



## Soros log

A diagnosztika és a táviratnapló külön kapcsolható, de egyszerre nem
használható. A jelenlegi beállításban a táviratnapló be van kapcsolva, a
diagnosztika ki van kapcsolva; a beállítás módosítása után a firmware-t újra
kell fordítani és feltölteni.

### Hex–ASCII táviratnapló

A [defines.h](include/defines.h) fájlban állítsd a `HGA_TELEGRAM_LOG`
értékét `1`-re, vagy a `platformio.ini` `build_flags` részébe vedd fel a
`-DHGA_TELEGRAM_LOG=1` kapcsolót. A `__DEBUG__` ekkor ne legyen definiálva.
A napló letiltásához a `HGA_TELEGRAM_LOG` legyen `0`.

A fejléc mezői külön jelennek meg; a sor eleji szám a bájt eltolása tízes
számrendszerben. A változó hosszúságú keret vezérlőbájtjának 4–7. bitje
táviratszámként látható, az alsó négy bit a teljes vezérlőbájtból olvasható.
A 7. bájttól kezdődő adatmező hex–ASCII formátumú; a nem nyomtatható
ASCII-bájtokat `.` jelöli:

```text
--- Távirat ---
000: Start: 0x68
001: Hossz (L): 0x0A (10)
002: Hossz (L) ismétlése: 0x0A (10)
003: Start ismétlése: 0x68
004: Vezérlő: 0x73, táviratszám: 7
005: A1 cím: 0x00
006: A2 cím: 0x00
Típus: időtávirat
007: 00 00 00 00 01 01 1A |.......|
014: Ellenőrzőösszeg: 0x8F (OK)
015: Záró bájt: 0x16 (OK)
```

A napló a `68 L L 68` változó hosszúságú kereteket az összes lehetséges
`L=3..255` értékkel (az `L` a vezérlő, az A1, az A2 és az adatbájtok együttes
száma), a kétbájtos című `10` rövid kereteket és az `E5`
nyugtát is megjeleníti, az egyéb típusokat `user data` jelöléssel. A rövid
keretben a vezérlő- és címmezők eltérő pozícióban szerepelnek; a nyugta egy
bájtos. A változó hosszúságú keret típusa az A2 cím után jelenik meg:
`00 00` cím és `L=10` esetén időtávirat, `FF FF` cím esetén
broadcast, egyébként `user data`. Ez még nem jelenti az adatok érvényességét:
az időkeret ellenőrzése a teljes keret után történik, sikertelenségét külön
jelzi. A hibás ellenőrzőösszegű vagy záróbájtú keretek is láthatók; a
félbeszakadt keretet és a hiányzó ellenőrző- vagy záróbájtot külön jelöli.
A megszakadt keretnél az ok is megjelenik: bájtszünet, gyenge jel,
mintavesztés, hangolás, Vcc-mérés vagy egyéb vevő-visszaállítás.

Csak a korai dekóder által paritás- és stopbithiba nélkül előállított bájtok
naplózhatók. Hibás fejléc vagy elveszett bájt miatt a keret esetleg nem
állítható helyre. Ha a soros kiírás nem tud lépést tartani, a napló
hiányosságot vagy elveszett táviratnaplót jelez.

A Vcc-mérés esedékességkor megvárja a vételi szünetet: nem indul el
felismert távirat vagy részleges soros bájt vétele közben. A félbeszakadt
keret legfeljebb két másodperc bájtszünetig halasztja a mérést.

### Diagnosztika

A diagnosztikát a `__DEBUG__` makró kapcsolja be. A jelenlegi
[defines.h](include/defines.h) fájlban a definíció ki van kommentelve;
bekapcsolásához el kell távolítani előle a `//` jelet. Alternatívaként a
forrásbeli definíció nélkül a `platformio.ini` környezetében a meglévő
`build_flags` listához hozzáadott `-D__DEBUG__` kapcsolóval is bekapcsolható.
A `HGA_TELEGRAM_LOG` ekkor `0` legyen.

A `HGA_DEBUG_BROADCAST_ONLY` alapértéke debug módban `0`: így a szokásos
diagnosztika és a broadcast üzenetek is megjelennek. `1` esetén csak a
broadcast címjelzések, üzenetek és az esetleg elveszett broadcast találatokra
figyelmeztető sor látható; az időszakos diagnosztika és az EEPROM-mentés
üzenete nem. A kapcsolónak csak `__DEBUG__` módban van hatása.

Nyisd meg a Nano soros portját **115200 baud, 8N1** beállítással. Az
időszakos diagnosztika körülbelül másodpercenként jelenik meg; a soros
monitor UTF-8 kódolással jeleníti meg helyesen az ékezeteket. A port
megnyitása egyes Nanókon újraindíthatja a készüléket.

Az adat szöveges, nem bináris; hibás sebességbeállítás esetén értelmetlen
karakterek jelenhetnek meg. A PlatformIO soros monitorának sebessége a
projektben 115200 baudra van állítva.

A diagnosztikai kimeneti formátum egy kompakt, **egy sor/másodperc** az
alábbi formában:

```
AGC=3 ADC=54-202 FSK=300000/150000 AC=56000 R=10-48 Q=5-30 D=12 W=0 F=1900/C Viv=OK OVF=0/0/0 QP=30 REF=300000/150000 DEC=E:4
```

Egy sortörés után újra ugyanez az egysoros kimeneti formátum.

#### A sorok jelentése

- **AGC=N:** az aktuális erősítési fokozat (0–7).
- **ADC=min-max:** az A0 bemenet 8 bites mintáinak legkisebb és legnagyobb értéke az
  időszakban. Az A0 a középfrekvenciás erősítő kimenetére csatlakozik, nem közvetlenül
  az antennafeszültségre. A szélső értékek elérése (0 vagy 255) ADC-levágásra utalhat.
- **FSK=alsó/felső:** az aktuális célfrekvenciákra hangolt Goertzel-szűrők legnagyobb
  relatív energiája az időszakban. A két maximum nem feltétlenül ugyanabban az ablakban
  keletkezik, és nem kalibrált jelszint.
- **AC=N:** az ablak teljes váltakozó energiájának legnagyobb értéke az időszakban.
  Ez és az FSK-maximumok nem feltétlenül egy időpontból származnak.
- **R=min-max:** a felső hang `felső / (alsó + felső)` arányának százalékos
  szélsőértékei, egyidejű energiákból. Névleg 101,25 ms-onként mintavételez,
  és a 200-nál kisebb csúcsenergiájú ablakokat kihagyja.
- **Q=min-max:** a nagyobbik hang becsült részaránya a teljes AC energiában,
  százalékban, egyidejű mérésekből, 100%-ra korlátozva. Névleg 80 ms-onként
  mintavételez; nem kalibrált rádiófrekvenciás SNR. R és Q esetén `0-0`
  akkor is megjelenik, ha nem volt megfelelő mérés.
- **D=N W=N:** a mintavételezett ablakok közül hányban tért el az adaptív és
  a rögzített döntés, illetve hány volt a dekóder energiaküszöbe alatt.
  Névleg 101,25 ms-onkénti mintavétel, nem az összes ablak száma.
- **F=Hz/állapot:** a használt alsó célfrekvencia és a hangolás állapota.
  `S`: keres, `C`: igazolt és 30 másodpercen belül érkezett időtávirat,
  `P`: történt próbálkozás, `-`: egyik feltétel sem teljesül. A `-` önmagában
  nem bizonyítja, hogy nincs EEPROM-ból betöltött hangolás.
- **OVF=N/ok/fázis:** a mintavesztési események száma, az okok bitenkénti
  összesítése (`1`: foglalt ADC, `2`: megtelt mintasor, `3`: mindkettő), és
  a legutóbbi sorbetelés fázisa. Fázisok: `0` egyéb, `1` minták, `2` SNR,
  `3` fejléc, `4` idő, `5` dátum, `6` diagnosztika. A fázis csak a `2` bit
  esetén értelmezhető. Túlcsorduláskor a dekóderállapotok visszaállnak.
- **QP=N:** a 255 mintás sor legnagyobb foglaltsága az időszakban.
- **Viv=OK/--:** az aktuális vivőjelzés állapota (`OK` vagy `--`). A vivőjelzés
  közeli frekvenciájú zavartól is aktív lehet.
- **REF=alsó/felső:** az adaptív döntés két csúcsreferenciája a legutóbbi
  diagnosztikai mintavételnél.
- **DEC=E:N:** a rögzített kompenzált korai dekóder által indulás óta
  elfogadott érvényes időeredmények száma.

A soros kiírás több rövid, nem blokkoló részletben történik, hogy ne várjon
a teljes sor átvitelére. A diagnosztikai számítások ettől még terhelik a
processzort; a `QP` és `OVF` mezőket a valós készüléken is ellenőrizni kell.
