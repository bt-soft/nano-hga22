# HGA22-vevő

## Hogyan lesz a rádiójelből pontos idő?

A vevő nem közvetlenül egy kész időadatot kap az antennáról. A ferritantenna
és az analóg áramkör rádiójelet vesz, a Nano pedig ennek egy feldolgozott
változatából lépésenként állítja elő a biteket, a bájtokat és végül az
időtáviratot:

```text
antenna → erősítés és keverés → ADC-minták → frekvenciák energiája
        → bitdöntések → soros bájtok → távirat ellenőrzése → óra
```

Az alábbiak a projekt jelenlegi megvalósítását írják le, nem minden
lehetséges HGA22-vevő működését. A jelfeldolgozást és a négy párhuzamos
dekódert a [HgaReceiver.cpp](src/HgaReceiver.cpp) fogja össze.

### A forráskód felépítése

- [main.cpp](src/main.cpp): indítás és a rendszeres feladatok ütemezése.
- [defines.h](include/defines.h): a közös beállítások, köztük a
  dekóderküszöb és a soros diagnosztika kapcsolója.
- [HgaSampling.cpp](src/HgaSampling.cpp): az ADC, az időzítők, a mintapuffer
  és a tápfeszültség mérése.
- [HgaReceiver.cpp](src/HgaReceiver.cpp) és
  [HgaReceiver.h](include/HgaReceiver.h): a vétel, a négy dekóder és az óra
  állapotának összehangolása.
- [HgaDecoder.h](include/HgaDecoder.h): egy dekóderváltozat, saját soros
  dekóderrel és táviratellenőrzővel. A változatok ugyanennek az osztálynak
  külön példányai; típusukat a létrehozáskor kapják meg és tárolják.
- [HgaGoertzel.h](include/HgaGoertzel.h),
  [HgaAutoTuner.h](include/HgaAutoTuner.h),
  [HgaCarrierDetector.h](include/HgaCarrierDetector.h),
  [HgaSerialDecoder.h](include/HgaSerialDecoder.h),
  [HgaFrameParser.h](include/HgaFrameParser.h) és
  [HgaTime.h](include/HgaTime.h): a jelfeldolgozás, a keretellenőrzés és
  az időkezelés különálló elemei.
- [HgaDisplay.cpp](src/HgaDisplay.cpp): a kijelző kezelése;
  [HgaDiagnostics.cpp](src/HgaDiagnostics.cpp): a soros vételi napló.

### A kapcsolás jelútja

A [KiCad-kapcsolási rajz](KiCad/Nano-HGA22-Clock/Nano-HGA22-Clock.kicad_sch)
az itt leírt hardver forrása. Az alkatrészértékek a rajzról származnak;
az alábbi számított frekvenciák és erősítések közelítő értékek, nem
helyettesítik a megépített készülék mérését.

```text
L1/C1/C4 antenna-kör
  → Q2 RF-forráskövető
  → U1B RF-erősítő
  → Q1 kapcsolós keverő ← D9, 133,333 kHz
  → két RC-aluláteresztő
  → U1A IF-erősítő
  → U1D erősítő
  → A0 ADC
```

- **Antenna és Q2:** az L1 ferrittekercs névleges értéke kb. 615 µH;
  C1 = 2,2 nF és a C4 = 10–40 pF trimmer az antennával párhuzamos
  hangolókört alkot. Ideális alkatrészekkel ez kb. 135,6–136,5 kHz-es
  rezonanciát jelent; a tekercs valós induktivitása, a parazita
  kapacitások és a beállítás módosítják. Q2 BF256B drainje +5 V-on,
  source-a az R8 = 4,7 kΩ ellenálláson át a földön van; source-követőként
  főként impedanciát illeszt. A jelet a C8 = 10 nF csatolja az U1B
  bemenetére, amelyet az R10 = 100 kΩ a Vref-re előfeszít.

- **U1B RF-erősítő:** MCP604 neminvertáló fokozat. R16 = 100 kΩ a
  kimenet és a negatív bemenet közötti visszacsatolás, R12 = 4,7 kΩ
  a negatív bemenetről Vref-re csatlakozik; az ideális, kisfrekvenciás
  erősítés így kb. 22,3-szeres. Ez nem MFB-sávszűrő. Az MCP604 kb.
  2,8 MHz-es erősítés-sávszélesség szorzója miatt a 22,3-szoros
  beállításhoz tartozó becsült zárt hurkú sávszélesség csak kb. 125 kHz;
  a kb. 135 kHz-es vivőn a tényleges erősítés már kisebb és mérendő.
  A kimenetet a C2 = 10 nF és az R5 = 2,2 kΩ csatolja Q1 drainjére.

- **Q1 keverő:** a BS170 source-a földön van, gate-jét a Nano D9
  vezérli az R3 = 2,2 kΩ ellenálláson át; az R4 = 100 kΩ a gate
  alapállapotát biztosítja. A Timer1 D9-en névleg 133 333,33 Hz-es
  négyszögjelet ad. Q1 kapcsolóként keveri ezt az U1B felől érkező
  rádiójellel. A drain R6 = 100 kΩ-os földellenállásra és az R7
  aluláteresztő tagra csatlakozik. A keverés különbségi összetevőjét
  az ezt követő aluláteresztők engedik tovább; nincs külön rejtett
  frekvenciaeltoló fokozat.

- **Keverő utáni szűrés és U1A:** két passzív RC-aluláteresztő következik:
  R7 = R9 = 10 kΩ, C6 = C7 = 4,7 nF. Egy-egy pólusuk ideálisan kb.
  3,39 kHz. Mivel a tagok puffer nélkül követik egymást, egymást
  terhelik; a tényleges kaszkádátvitel és az aliasgátlás mérendő.
  C9 = 100 nF csatolja a jelet az U1A bemenetére,
  az R11 = 10 kΩ Vref-re előfeszíti. U1A-nál R17 = 100 kΩ a
  visszacsatolás, R13 = 4,7 kΩ Vref-re csatlakozik; a névleges
  kisfrekvenciás erősítés kb. 22,3-szeres. A két RC-pólus ideális
  együttes csillapítása 4 kHz-en csak kb. 8 dB, ezért az aliasgátlást
  mérés nélkül nem szabad elegendőnek tekinteni.

- **U1D erősítő:** C12 = 100 nF csatolja U1A kimenetét U1D
  neminvertáló bemenetére; R20 = 47 kΩ Vref-re előfeszít. Az U1D
  visszacsatolásában R22 = 47 kΩ és R21 = 4,7 kΩ mellett a Q3 BF256B
  is részt vesz: source-a Vref-en van, drainje C13 = 1 µF-on és
  R19 = 820 Ω-on keresztül kapcsolódik a negatív bemenethez. A Q3
  gate-je az R18 = 100 kΩ ellenálláson keresztül kapcsolódik az R14/R15
  osztóhoz. A firmware a D5 kimenetet állandóan alacsony szinten tartja;
  a tényleges erősítés a Q3 jellemzőitől is függ.

- **Vref és csatlakozások:** U1C puffereli az R1 = R2 = 100 kΩ
  osztóval előállított, névleg tápfeszültség-felező referenciát;
  C3 = 10 µF és C5 = 10 nF szűri. A felhasználó a megépített lapon
  Vref-ként kb. 2,4 V-ot mért. U1D kimenete az A0 bemenetre kerül,
  és a jel alapvonala Vref körül van. A firmware D9-et használja
  keverőjelre, A0-t ADC-bemenetre. A Nokia 5110 kijelző vezérlése:
  D4 = reset, D6 = CS, D7 = D/C, D11 = DIN, D13 = SCLK; a JP2–JP6
  forraszjumper köti össze ezeket a vonalakat. A JP1 a kijelző tápját
  választja, a háttérvilágítás J1-7 lába az R23 = 390 Ω ellenálláson át
  kap tápot. A JP1 állását a konkrét kijelzőmodul megengedett
  tápfeszültségéhez kell igazítani.

### Kijelző és szinkronállapot

A kijelző felső sorában a `Carrier`, a `Sync` és a mért Vcc jelenik meg;
alatta az idő és a dátum látható. A `Carrier` a frekvenciaenergia-
detektor állapota. A `Sync` akkor aktív, ha van elfogadott idő, a
jelfolyam állapota egészséges, az utolsó érvényes időtávirat 30
másodpercnél frissebb, és az utolsó megfelelő energiájú vétel 1
másodpercnél frissebb. Emiatt a `Carrier=1` önmagában nem jelent
szinkronizált órát. A már elfogadott idő vételkieséskor is továbbjár,
így a kijelzett idő önmagában nem bizonyít friss szinkront.

A Nano a Vcc-t induláskor, majd percenként méri az ATmega belső
referenciájával. A mérés rövid időre leállítja a mintavételezést és
eldobja a részleges vételi/dekóderablakot; a már beállított időt nem törli.

Üzembe helyezéskor ellenőrizd a tápot és Vref-et, Q2 munkapontját, a D9
frekvenciáját, az U1B/Q1 keverőjelét, az U1A és U1D kimenetét. Az A0-n ellenőrizd a Vref körüli
középértéket és a levágást is. Az ADC levágásmentessége nem bizonyítja,
hogy az U1B vagy egy korábbi fokozat sem vezérlődött túl.

### 1. Frekvenciaváltásokból minták

Az adó FSK-modulációt használ: a digitális információt két egymáshoz közeli
frekvencia közötti váltás hordozza. Ezt úgy lehet elképzelni, mintha két
különböző magasságú hang váltakozna. A vevő feladata megállapítani, hogy
egy adott időszakban melyik „hang” volt erősebb.

A rádiófrekvenciás jelet az U1B erősíti, majd a Q1 kapcsolós keverő a Nano
D9 lábáról érkező helyi négyszögjellel keveri. 16 MHz-es Nano-órajelet és
`OCR1A = 59` értéket feltételezve a keverőjel névleges frekvenciája
133 333,33 Hz. A keverés különbségi frekvenciája ezután a két RC-szűrőn,
az U1A és U1D fokozaton át az A0 bemenetre jut. Nincs külön digitális vagy
analóg fokozat, amely egy előre megadott IF-re hangolná a jelet.

A korábban példaként feltételezett 135 430 és 135 770 Hz-es vivők esetén
a különbségi frekvencia 2097 és 2437 Hz lenne. Ez a példa nem a programban
mért vagy beállított rádiófrekvencia, és nem egyezik a Goertzel-szűrők
1900/2240 Hz-es célfrekvenciáival. A rajzon szereplő L1/C1/C4 névleges
értékeiből számított antennarezonancia sem bizonyítja az adó tényleges
frekvenciáját. A pontos vivő és a keverő utáni két hang mérés nélkül nem
ismert; a firmware a vételi mintákból próbál becslést adni.

A Nano másodpercenként 8000-szer vesz mintát az A0 bemeneten, és a konverzió
eredményének felső 8 bitjét dolgozza fel. Egy minta tehát 0 és 255 közötti
szám. Ez a szám a feldolgozott analóg jel pillanatnyi értékét jelzi, **nem**
az antennán mérhető rádiófrekvenciás feszültséget.

### 2. A két frekvencia összehasonlítása

A program két Goertzel-szűrővel vizsgálja a mintákat. A Goertzel-algoritmus
egy kiválasztott frekvencia jelenlétét becsüli: a mi esetünkben azt méri,
mennyire erős az egyik, illetve a másik keresett összetevő. A két eredmény
relatív energiaérték; nem voltban vagy decibelben megadott, kalibrált
jelszint.

A szűrők a korábbi vételi próbák alapján **1900 Hz** és **2240 Hz**
célfrekvenciával indulnak. Ezek szoftveres értékek, nem a rajzból következő,
igazolt IF-ek. A kísérleti automatikus hangolás a két frekvenciát szükség
esetén együtt eltolja, a névleges 340 Hz-es különbséget megtartva.

Mindkét szűrő egyszerre az utolsó **40 mintát**, vagyis 5 ms-nyi jelet
vizsgál. Az ablak 10 mintánként, azaz **1,25 ms-onként** lép tovább, ezért
az egymás utáni ablakok átfednek. Minden lépésben két szám keletkezik:

- **alsó energia:** az aktuális alsó célfrekvencia körüli összetevőre;
- **felső energia:** az aktuális felső célfrekvencia körüli összetevőre.

Az ablak átlaga ki van vonva a mintákból, így a mérés az egyenfeszültségű
eltolás helyett a váltakozó összetevőre összpontosít. Mivel az ablak több
mintát fog össze, egy frekvenciaváltás nem feltétlenül jelenik meg azonnal,
éles lépcsőként az energiadöntésben.

#### Kísérleti automatikus hangolás

Az automatikus hangolás a megépített vevő A0 bemenetének mintáiból keresi
az adott hardveren használható FSK-frekvenciapár jelöltjét. Így a
Nano-példányok közötti eltérést műszeres hangolás nélkül is megpróbálja
kezelni. Nem a Nano órajelét vagy a D9 keverőjelét állítja át, hanem a
szoftveres Goertzel-szűrők célfrekvenciáit módosítja. Újraindításkor
ismét az alapértelmezett párral indul.

Az automata elsőként a bevált 1900/2240 Hz-es párral próbál venni. Ha
indulás után 12 másodpercig, vagy az utolsó érvényes időtávirat óta
30 másodpercig nincs új érvényes időtávirat, ritkán végzett kiegészítő
Goertzel-mérésekkel 1200–3000 Hz között 50 Hz-es lépésekkel erős, tartós
hangot keres. A két, egyenként kb. 1,5 másodperces pásztázás maximumának
közel kell lennie egymáshoz. A keresés közben a dekódolás folytatódik.

A talált hang először az alsó frekvencia jelöltje; a másik 340 Hz-cel
magasabb. Ha legalább 15 másodpercig nincs érvényes időtávirat, a keresés
ismétlődik, és hasonló csúcs esetén a fordított lehetőséget is kipróbálja
(a talált hang a felső). Átálláskor a részleges táviratot eldobja. A
keresést és az átállásig eltelt időt mintavesztés vagy más megszakítás
megnövelheti.

Csak egy helyes ellenőrzőösszegű és érvényes dátumú időtávirat igazolja a
kipróbált beállítást. Egy hangos zavarójel is válhat jelöltté; az automata
nem bizonyítja, hogy a spektrális csúcs HGA22-jel. Gyenge, elnyomott vagy a
keresési tartományon kívüli jel, illetve a feltételezettől eltérő
hangtávolság esetén nem garantált a vétel. Ez a módszer kísérleti, a
megépített készüléken ellenőrizni kell a vételt és a mintatúlcsordulásokat.

A [defines.h](include/defines.h) fájlban `HGA_AUTO_TUNE` értékét `0`-ra
állítva és újrafordítva a rögzített 1900/2240 Hz-es működés áll vissza;
alapértéke `1`.

#### Vételi próba két Nanóval

Egy megépített vevőn, két különböző Nanóval végzett próbában:

| Nano | Vételnél használt célfrekvenciák | Megfigyelés |
|---|---|---|
| Eredeti | 1900/2240 Hz | A kezdő beállítással érvényes időtáviratok érkeztek, áthangolás nélkül. |
| Másik | 2075/2415 Hz | A kezdő beállítással nem érkezett érvényes időtávirat; az automatikus keresés után igen. |

Mindkét esetben megjelent a `mód=igazolt` állapot, és több vételi
alkalommal nőtt az érvényes időtáviratok számlálója. Ugyanazt a táviratot
több dekóder is elfogadhatja, ezért a párhuzamos számlálók növekedése nem
feltétlenül jelent külön táviratokat. A naplókban néhány túlcsordulás is
előfordult; a hosszú távú stabilitás további próbát igényel.

Az eltérés lehetséges oka a Nanók órajelének eltérése, de ezt nem mérték
meg. A két kiválasztott pár közötti 175 Hz különbség szoftveres
célfrekvenciákra vonatkozik, nem a tényleges FSK-hangok vagy órajelek
pontos különbségének mérése. Az eredeti Nano kezdő párját a program nem
optimalizálta külön, mivel azon már sikeres volt a vétel.

### 3. Mikor elég erős a jel?

A dekódolás előtt a program megnézi a két energia közül a nagyobbat.
Ha ez eléri a `HGA_DECODER_ENERGY_THRESHOLD` értékét, a program az
energiákból új frekvenciadöntést készít. A küszöb a
[defines.h](include/defines.h) fájlban jelenleg **100**, relatív
Goertzel-energiaegységben, nem 100 volt vagy 100 százalék.

Ha a nagyobb energia ez alatt van, a vevő legfeljebb két egymást követő
ablakon keresztül megtartja az előző döntéseket. Ez rövid jelgyengüléseken
segíthet átjutni, de nem állítja helyre a ténylegesen elveszett biteket.
Ha a harmadik ablak is gyenge, a program alaphelyzetbe állítja mind a négy
dekódert és táviratellenőrzőt; új jel esetén újrakezdi a vételt.

A **Carrier** kijelzés ettől külön működik: legalább 200-as Goertzel-csúcsot
és a teljes ablak váltakozó energiájához viszonyított feltételt vizsgál.
Három egymást követő találat kapcsolja be, száz egymást követő hiány
kapcsolja ki; a bemeneteket névleg 10 ms-onként ellenőrzi. Ez a jelzés
nem bizonyítja, hogy az adó azonosítható vagy az idő dekódolható; közeli
frekvenciájú zavar is kiválthatja.

### 4. Miért van négy dekóder?

A jel gyengesége, a két frekvencia eltérő erősítése és a döntések időzítése
miatt nem mindig ugyanaz az értelmezés működik a legjobban. Ezért a program
ugyanazokból az energiaértékekből **négy párhuzamosan futó változatot**
készít. Nem négy külön rádiót vesznek: ugyanazokat az ADC-mintákat és
Goertzel-eredményeket használják, de másképp alakítják őket bitekké, illetve
más időpontban olvassák ki a bitet.

Az alsó energiát `alsó`-nak, a felsőt `felső`-nek jelöljük. A következő táblázat
egy megfelelő erősségű ablak frekvenciadöntését mutatja:

| Dekóder | Frekvenciadöntés | A soros dekódernek átadott bit | Időzítés |
|---|---|---|---|
| Normál | `felső > alsó` | igaz esetén 1, különben 0 | szokásos |
| Fordított | `felső > alsó` | igaz esetén 0, különben 1 | szokásos |
| Kompenzált | `felső > alsó - alsó / 3` | igaz esetén 0, különben 1 | szokásos |
| Korai | ugyanaz, mint a kompenzáltnál | ugyanaz, mint a kompenzáltnál | egy döntéssel korábbi |

Az osztás a kódban egész számos; az egyenlőség egyik `>` feltételt sem
teljesíti. Gyenge ablaknál a fentiek helyett az előző döntés marad meg,
legfeljebb két ablakig.

#### Normál

A normál változat a két energiát közvetlenül hasonlítja össze. Ha a felső
nagyobb, 1-et ad a soros dekódernek; egyébként 0-t. Ez az egyszerű kiinduló
változat, de ha a vevő a két frekvenciát eltérően erősíti, a nagyobb érték
nem feltétlenül mutatja jól, melyik frekvenciát küldte az adó.

#### Fordított

A fordított változat **ugyanazt az energiákból hozott döntést** használja,
mint a normál, de megcseréli a 0 és 1 értékét. Erre azért van szükség
kísérleti lehetőségként, mert a frekvenciák és a soros logikai szintek
megfeleltetése számít: önmagában abból, hogy az egyik frekvencia erősebb,
még nem következik, melyiket kell logikai 1-nek tekinteni.

#### Kompenzált

Ez is fordított polaritással adja tovább a bitet, de már nem egyenlő
súlyokkal hasonlítja össze az energiákat. A felsőt az alsó körülbelül
kétharmadához viszonyítja:

```text
felső > alsó - alsó / 3
```

Ha az állítás igaz, a soros dekóder 0-t kap; ha hamis, 1-et. Ez a
gyakorlatban a felső energia megközelítőleg **1,5-szeres súlyozásának**
felel meg. A cél annak ellensúlyozása, ha a vevő egyik frekvenciát
gyengébben továbbítja. Ez kísérleti, rögzített arány, nem automatikusan
tanuló erősítésszabályozás.

Például ha `alsó = 600` és `felső = 450`, akkor a normál összehasonlítás
szerint a felső nem nagyobb. A kompenzált feltétel viszont `450 > 400`,
tehát igaz. Emiatt ebben a példában a fordított dekóder 1-et, a kompenzált
pedig 0-t kap. Más energiaarány esetén természetesen egyezhetnek is.

#### Korai

A korai dekóder **pontosan ugyanazokat a kompenzált és fordított
bitdöntéseket** kapja, mint a kompenzált dekóder. Az eltérés nem a
frekvenciák súlyozásában, hanem abban van, hogy a startbit és az azt követő
bitek értékét egy döntési lépéssel, névleg **1,25 ms-mal korábban** olvassa ki.

Egy 5 ms-os bitnél ez számottevő eltérés. A korábbi olvasás az egyik jel
esetén távolabb, a másiknál közelebb eshet az átmenet bizonytalan részéhez;
ezért javíthatja vagy ronthatja is az eredményt. A Goertzel-ablak átfedése
és a jelút késleltetése miatt a döntés időpontja nem azonosítható egyszerűen
a rádiójel fizikai élével.

### 5. A bitdöntésekből bájtok

Mind a négy változat saját `HgaSerialDecoder` példányt használ. Ez a kapott
bitdöntésekből **200 baud sebességű, 8E1** soros adatot próbál összerakni.
Itt egy bit névleg 5 ms hosszú, ezért egy bit idejére négy, egymástól
1,25 ms-ra lévő frekvenciadöntés jut.

Az „8E1” jelentése: 8 adatbit, páros paritás és 1 stopbit. A folyamat:

1. A dekóder 1-ről 0-ra váltást keres: ez lehet a startbit kezdete.
2. A szokásos dekóder két döntési lépés, a korai egy lépés után
   ellenőrzi, hogy még mindig 0-e a startbit.
3. Ezután négy döntési lépésenként olvassa ki a nyolc adatbitet, először
   a legkisebb helyi értékű bitet.
4. Ellenőrzi a páros paritásbitet és az 1-es stopbitet. Csak akkor ad át
   bájtot, ha ezek megfelelnek.

A négy döntés bitenként nem négytagú többségi szavazás: a dekóder az
időzítése szerint kiválasztott döntést használja. A paritás felismerhet
bizonyos bithibákat, de nem javítja ki őket, és önmagában nem bizonyítja,
hogy a bájt egy érvényes időtávirat része.

### 6. A bájtokból ellenőrzött időtávirat

Minden soros dekóderhez saját `HgaFrameParser` tartozik, így a négy
bájtfolyam nem keveredik össze. Az ellenőrző változó hosszúságú EFR-keretet
keres: a kezdő- és hosszmezők után az adatbájtokat, majd az additív
ellenőrzőösszeget és a záró bájtot vizsgálja. A félbemaradt keretet két
másodperces bájtszünet után eldobja.

Időként a program csak a megfelelő, 10 adatbájtos, nulla című keretet
fogadja el. Az ellenőrzőösszegen és a keret alakján túl ellenőrzi többek
között az idő érvényességi jelzőjét, az óra, perc és másodperc tartományát,
valamint a dátumot. Csak ezek után kerül sor az óra beállítására.

Ezért három különböző állapotot érdemes megkülönböztetni:

1. **Carrier:** a keresett frekvenciák környékén tartós jel látható.
2. **Elfogadott bájt:** egy soros dekóder startbitet, paritást és stopbitet
   tekintve megfelelő bájtot állított elő.
3. **Érvényes időtávirat:** a teljes keret és az időadatok ellenőrzése is sikeres.

Csak a harmadik állítja be az órát. A kijelzett idő vételkieséskor is
továbbjár a Nano időalapja szerint, ezért egy korábban beállított idő
látható maradhat akkor is, ha később átmenetileg nincs szinkron.

### Melyik dekóder ideje állítja be az órát?

Jelenleg nincs külön „nyertes” dekóder kiválasztva. Bármelyik változat
érvényes időtávirata azonnal beállítja az órát; ha később egy másik
dekóder is érvényes időt fogad, az felülírja az előzőt. Tehát mindig az
utoljára elfogadott időtávirat számít.

Az egyes frekvenciadöntések feldolgozásakor a dekóderek sorrendje:
**normál → fordított → kompenzált → korai**. Ha ugyanabban a feldolgozási
lépésben több dekóder is érvényes időt ad, a sorrendben utolsó sikeres
dekóder adata marad érvényben. Különböző lépésekben az számít utolsónak,
amelyik később adja át az érvényes táviratot.

A program nem szavaztatja meg a dekódereket, nem választja ki a legtöbb
találatot elérőt, és nem hasonlítja össze az általuk kapott időadatokat.
A távirat ellenőrzése csökkenti a hibás adatok elfogadásának esélyét, de
nem bizonyítja, hogy az elfogadott idő minden körülmények között helyes.

### Fogad-e a vevő más táviratokat is?

A soros dekóderek nem csak időadatok bájtjait tudják előállítani: minden,
a beállított 200 baud és 8E1 formátum szerint vett, a paritás- és
stopbitellenőrzésnek megfelelő bájtot továbbadnak. A jelenlegi
[HgaFrameParser](include/HgaFrameParser.h) azonban kizárólag érvényes
időtáviratot ad vissza; más üzenetek tartalmát nem teszi elérhetővé.

A keretkezelés a `68 L L 68` kezdetű, változó hosszúságú kereteknél
3–19 adatbájtos hosszat kezel, az időtávirat elfogadásához viszont külön
10 bájtos hosszt és nulla címet követel meg. Más táviratok használatához
a keretellenőrzőt és a kimeneti felületet bővíteni kellene, valamint a
konkrét üzenettípusok formátumát is ismerni kell. Az eltérő keretformátumú
vagy az ezen a hossztartományon kívüli üzenetek vételét a jelenlegi kód
nem biztosítja.

### Hogyan döntsük el, melyik dekóder maradjon?

A soros napló `Idő össz.` számlálói azt mutatják, hogy indulás óta melyik
dekóder hány **érvényes időtáviratot** fogadott. Például a `komp.=26`
és `korai=35` azt jelenti, hogy a korai változat az adott mérésben többször
jutott sikerre. Nem következik belőle, hogy a korai minden egyes alkalommal
sikeres volt, amikor a kompenzált is: a számlálók nem azonosítják az egyes
táviratokat, és több dekóder ugyanazt is elfogadhatja.

Érdemes hosszabb ideig, többféle antennahelyzetben és vételi körülmény
között mérni. A végig nullán maradó számláló azt mutatja, hogy az adott
dekóder a megfigyelt időszakban nem fogadott érvényes időtáviratot, de
nem bizonyítja, hogy más körülmények között sem lenne hasznos. A számlálók
alapján önmagában nem mérhető a hibás táviratok száma vagy az a százalék
sem, hogy az adó összes időtáviratából mennyit sikerült venni.

## Soros vételi diagnosztika

A diagnosztikát a `__DEBUG__` makró kapcsolja be. A jelenlegi
[defines.h](include/defines.h) fájlban a makró definiálva van; kikapcsolásához
ezt a definíciót kell eltávolítani vagy megjegyzéssé tenni, és a fordítási
beállításokban sem szabad definiálni. Alternatívaként a forrásbeli
definíció nélkül a `platformio.ini` környezetében a
`build_flags = -D__DEBUG__` beállítással is bekapcsolható. A makróval
feltöltött program automatikusan naplóz; nélküle nem használja a soros
naplózást.
Nyisd meg a Nano soros portját **115200 baud, 8N1** beállítással. Az
eredmény körülbelül másodpercenként jelenik meg; a soros monitor UTF-8
kódolással jeleníti meg helyesen az ékezeteket. A port megnyitása egyes
Nanókon újraindíthatja a készüléket.
Az adat szöveges, nem bináris; hibás sebességbeállítás esetén értelmetlen
karakterek jelenhetnek meg. A PlatformIO soros monitorának sebessége a
projektben 115200 baudra van állítva.

Példa egy mérési időszakra:

```text
Mérés: ms=1000 vivő=1 AC-csúcs=5766
ADC: min=102 max=152 szélső=0
FSK-csúcs: alsó=97480 felső=56937
Ablak: alsó=592 felső=207 gyenge=0
Bájt: normál=0 ford.=8 komp.=10 korai=10
Túlcsordulás=0 időtávirat=2
Idő össz.: normál=0 ford.=3
Idő össz.: komp.=4 korai=4
Hangolás: alsó=1900 felső=2240 Hz mód=igazolt
```

- **Mérés:** az időszak tényleges hossza (jellemzően kb. 1 s), a végén
  érvényes vivőjelzés és az ablak teljes váltakozó energiájának maximuma
  (AC-csúcs), 10 ms-onként vizsgálva. A vivőjelzés közeli frekvenciájú
  zavartól is aktív lehet.
- **ADC:** az A0 bemenet 8 bites mintáinak legkisebb és legnagyobb értéke,
  valamint a 0 vagy 255 értékű minták száma. Ezek a középfrekvenciás
  erősítő kimenetére vonatkoznak, nem közvetlenül az antennafeszültségre;
  az értékek az egész diagnosztikai időszakra gyűlnek. A szélső értékek
  elérése ADC-levágásra utalhat.
- **FSK-csúcs:** az aktuális célfrekvenciákra hangolt Goertzel-szűrők legnagyobb,
  relatív energiája. A két maximum nem feltétlenül ugyanabban az ablakban
  keletkezik; sem ezek, sem az AC-csúcs nem kalibrált jelszint.
- **Ablak:** az alsó, illetve felső frekvenciát erősebbnek mérő, valamint a
  100-as dekóderküszöb alatti ablakok száma. Az ablakok 1,25 ms-onként
  követik egymást és átfednek; a küszöb alatti ablakok külön szerepelnek.
- **Bájt:** az egyes dekóderek által paritással és stopbittel elfogadott
  bájtok száma; a „ford.” a fordított, a „komp.” a kompenzált dekódert jelöli.
  Ezek a bájtok még nem feltétlenül alkotnak érvényes táviratot.
- **Túlcsordulás:** a főciklus által észlelt mintavesztési események száma;
  nem az elveszett minták darabszáma. Túlcsorduláskor a program eldobja a
  függő mintákat és visszaállítja a dekóderállapotokat, ezért az éppen
  folyamatban lévő távirat megszakadhat. Az **időtávirat** az elfogadott
  érvényes időtáviratok száma; ugyanazt több dekóder is elfogadhatja.
- **Idő össz.:** az egyes dekóderek által a készülék indulása óta
  elfogadott érvényes időtáviratok száma. A számlálók újraindításkor
  nullázódnak. Ha egy számláló nem nő, az adott idő alatt nem volt sikeres
  időtávirata; ez önmagában nem jelenti azt, hogy az adó éppen sugárzott
  időtáviratot. Ugyanazt a táviratot több dekóder is elfogadhatja.
- **Hangolás:** az aktuális alsó és felső szoftveres célfrekvencia.
  `alap`: induló pár, még nem történt próbálkozás; `keres`: pásztázás;
  `próba`: keresett jelölt, amelyre nincs friss érvényes időtávirat;
  `igazolt`: a jelenlegi párral az elmúlt 30 másodpercben érvényes
  időtávirat érkezett. Ezek nem műszerrel mért frekvenciák. A sor
  kikapcsolt automata mellett nem jelenik meg.

Összehasonlításhoz érdemes legalább 30 másodpercnyi adatot rögzíteni,
majd a ferritantennát elfordítva újabb 30 másodpercet mérni. A soros
diagnosztika többletterhelést okozhat: ha túlcsordulást jelez, az adott
mérés nem bizonyítja, hogy a diagnosztika nélkül is fellép a mintavesztés.
A soros portot egyszerre csak egy alkalmazás használhatja.

A dekóder 100-as energiaküszöbe kísérleti beállítás a gyengébb jelhez.
Nem változtatja meg a vivőjelzés külön 200-as küszöbét; a megbízható
vételt a megépített készüléken, érvényes időtáviratokkal kell ellenőrizni.
