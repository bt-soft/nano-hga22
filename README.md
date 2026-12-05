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
  az időkezelés különálló elemei. Az összetettebb műveletek megvalósítása
  az azonos nevű `src`-beli `.cpp` fájlokban található.
- [HgaDisplay.cpp](src/HgaDisplay.cpp): a kijelző kezelése;
  [HgaDiagnostics.cpp](src/HgaDiagnostics.cpp): a soros vételi napló.

### A kapcsolás jelútja

A [KiCad-kapcsolási rajz](KiCad/Nano-HGA22-Clock/Nano-HGA22-Clock.kicad_sch)
az itt leírt hardver forrása. Az alkatrészértékek a rajzról származnak;
az alábbi számított frekvenciák és erősítések közelítő értékek, nem
helyettesítik a megépített készülék mérését. A korábbi mérési eredményeket
és AGC-beállításokat az átrajzolt kapcsoláson ismét ellenőrizni kell.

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

- **Antenna és Q2:** az L1 ferrittekercs névleges értéke kb. 623 µH;
  C1 = 2,2 nF és a C4 = 10–40 pF trimmer az antennával párhuzamos
  hangolókört alkot. Ideális alkatrészekkel ez kb. 134,7–135,6 kHz-es
  rezonanciát jelent; a tekercs valós induktivitása, a parazita
  kapacitások és a beállítás módosítják. Q2 BF256B drainje +5 V-on,
  source-a az R5 = 4,7 kΩ ellenálláson át a földön van; source-követőként
  főként impedanciát illeszt. A jelet a C7 = 22 nF csatolja az U1B
  bemenetére, amelyet az R8 = 100 kΩ a Vref-re előfeszít.

- **U1B RF-erősítő:** MCP604 neminvertáló fokozat. R12 = 100 kΩ a
  kimenet és a negatív bemenet közötti visszacsatolás, R10 = 1,5 kΩ
  a negatív bemenetről Vref-re csatlakozik; az ideális, kisfrekvenciás
  erősítés így kb. 67,7-szeres. Ez nem MFB-sávszűrő. Az MCP604 kb.
  2,8 MHz-es erősítés-sávszélesség szorzója alapján a 67,7-szeres
  beállításhoz tartozó becsült zárt hurkú sávszélesség csak kb. 41 kHz;
  a kb. 135 kHz-es vivőn a tényleges erősítés már kisebb és mérendő.
  A kimenetet a C6 = 10 nF és az R1 = 2,2 kΩ csatolja Q1 drainjére.

- **Q1 keverő:** a BS170 source-a földön van, gate-jét a Nano D9
  vezérli az R4 = 2,2 kΩ ellenálláson át; az R3 = 100 kΩ a gate
  alapállapotát biztosítja. A Timer1 D9-en névleg 133 333,33 Hz-es
  négyszögjelet ad. Q1 kapcsolóként keveri ezt az U1B felől érkező
  rádiójellel. A drain R2 = 100 kΩ-os földellenállásra és az R6
  aluláteresztő tagra csatlakozik. A keverés különbségi összetevőjét
  az ezt követő aluláteresztők engedik tovább; nincs külön rejtett
  frekvenciaeltoló fokozat.

- **Keverő utáni szűrés és U1A:** két passzív RC-aluláteresztő következik:
  R6 = R7 = 4,7 kΩ, C5 = C8 = 4,7 nF. Egy-egy pólusuk ideálisan kb.
  7,2 kHz. Mivel a tagok puffer nélkül követik egymást, egymást
  terhelik; a tényleges kaszkádátvitel és az aliasgátlás mérendő.
  C9 = 100 nF csatolja a jelet az U1A bemenetére,
  az R9 = 10 kΩ Vref-re előfeszíti. U1A-nál R13 = 100 kΩ a
  visszacsatolás, R11 = 2,2 kΩ Vref-re csatlakozik; a névleges
  kisfrekvenciás erősítés kb. 46,5-szeres. A két különállónak feltételezett
  RC-pólus együttes csillapítása 4 kHz-en csak kb. 2,3 dB, ezért az aliasgátlást
  mérés nélkül nem szabad elegendőnek tekinteni.

- **U1D erősítő:** C10 = 100 nF csatolja U1A kimenetét U1D
  neminvertáló bemenetére; R14 = 47 kΩ Vref-re előfeszít. Az U1D
  kimenetét R21 = 47 kΩ köti a negatív bemenethez, amelyet R20 = 47 kΩ
  köt Vref-re. A negatív bemenetről C11 = 100 nF vezet a három kapcsolt
  ellenállásághoz: R15 = 47 kΩ a D2-re, R16 = 22 kΩ a D3-ra,
  R17 = 10 kΩ a D4-re.
  Egy ág OUTPUT LOW állásban a földre kapcsol (nagyobb erősítés),
  INPUT állásban lekapcsol; a lábat a firmware soha nem hajtja HIGH-ra.

  **Lépcsős AGC** ([HgaAgc.h](include/HgaAgc.h)): a három ág nyolc
  fokozatot ad (0 = mindhárom ág kikapcsolva, 7 = mindhárom ág bekapcsolva).
  A fokozat bitjei: 0 = D2, 1 = D3, 2 = D4. A lábak PORTD-bitjeit a
  `HgaAgc.h` elején lévő `HGA_AGC_GAIN_BIT_0`–`HGA_AGC_GAIN_BIT_2`
  definíciók adják meg; más port használatához a portkezelést is módosítani
  kell. A kondenzátor hatását elhanyagolva, Vref-et váltakozóáramú földnek
  tekintve az erősítés közelítőleg 2,0 / 3,0 / 4,1 / 5,1 / 6,7 / 7,7 /
  8,8 / 9,8× (6,0–19,9 dB). A tényleges erősítés frekvenciafüggő és
  mérendő.

  | Fokozat | Aktív lábak | Eredő ellenállás | Erősítés (×) | Erősítés (dB) |
  |---------|-------------|------------------|--------------|---------------|
  | 0 | Nincs | ∞ | 2,0 | 6,0 |
  | 1 | D2 (47kΩ) | 47,0 kΩ | 3,0 | 9,5 |
  | 2 | D3 (22kΩ) | 22,0 kΩ | 4,1 | 12,3 |
  | 3 | D2 + D3 | 15,0 kΩ | 5,1 | 14,2 |
  | 4 | D4 (10kΩ) | 10,0 kΩ | 6,7 | 16,5 |
  | 5 | D2 + D4 | 8,25 kΩ | 7,7 | 17,7 |
  | 6 | D3 + D4 | 6,88 kΩ | 8,8 | 18,9 |
  | 7 | D2 + D3 + D4 | 6,0 kΩ | 9,8 | 19,8 |

  A szabályozás a lehető legkisebb erősítésre törekszik:
  a célhang teljesítménye (`HGA_AGC_LOW_ENERGY` / `HGA_AGC_HIGH_ENERGY`,
  a `defines.h`-ban) alapján az alsó határ alatt kb. 2 s után növeli,
  a felső fölött kb. 0,6 s után csökkenti az erősítést. A célhang az
  alsó és a felső FSK-frekvencia közül az erősebb, nem a teljes váltakozó
  energia: a mérések szerint a zajszint nagyrészt nem függ az U1D
  erősítésétől, ezért a teljes energia nem követte a jelet. Jel nélkül
  az erősítés ezért felmegy, hogy a gyenge jelet is megtalálja.
  Ha egy 10 ms-os időközben legalább két ADC-minta ≤ 3 vagy
  ≥ 252, azonnal csökkent. Váltás után 240 ms várakozás
  és a Goertzel-ablak eldobása következik. A firmware a maximális
  erősítésről indul. A `HGA_AGC` értékét `0`-ra állítva az AGC kikapcsol,
  és a maximális erősítés marad. A soros napló `AGC:` sora a fokozatot,
  a simított célhang-teljesítményt (`hang`) és a váltások számát mutatja. A
  célértékek a tesztelt készüléken mért jelszintből indultak; a jelenlegi
  8000/16000-es sáv az első érvényes időtáviratig az energia alapján
  szabályoz. Érvényes távirat után a vezérlő fokozatonként csökkentést
  próbál, és két külön elfogadott időtávirattal igazolja az új fokozatot.
  Ha 30 másodpercig nincs ilyen igazolás, visszaáll az utolsó igazolt
  fokozatra, majd 5 perc múlva próbálkozik újra. Igazolt vételnél a
  túl alacsony energiaszint önmagában nem növeli az erősítést; ha 30
  másodpercig nem érkezik érvényes távirat, az AGC fokozatosan növeli azt.
  Az ADC-levágásra adott gyors védelem ettől függetlenül mindig csökkenthet.
  Minden indításkor a maximális fokozatról kezdi a keresést; a megtalált AGC
  fokozatot nem menti EEPROM-ba. Így nincs rögzített 5-ös alsó korlát: a
  használható fokozatot az érvényes táviratok alapján keresi. Ha 0.
  fokozatban is túlvezérlés van, az AGC nem tudja tovább csökkenteni az
  erősítést; az U1D és a korábbi fokozatok jelszintjét is ellenőrizni kell.

- **Vref és csatlakozások:** U1C puffereli az R18 = R19 = 100 kΩ
  osztóval előállított, névleg tápfeszültség-felező referenciát;
  C12 = 10 µF és C13 = 10 nF szűri. A felhasználó a megépített lapon
  Vref-ként kb. 2,4 V-ot mért. U1D kimenete az A0 bemenetre kerül,
  és a jel alapvonala Vref körül van. A firmware D9-et használja
  keverőjelre, A0-t ADC-bemenetre. A Nokia 5110 kijelző bekötése:
  D5 = reset, D6 = D/C, D7 = CS, D11 = DIN és D13 = SCLK.
  A kijelző hardveres SPI-t használ: a Nano ATmega328P-n mindkét láb kötött:
  a DIN-nek a D11-es MOSI-n, az SCLK-nak a D13-as SCK-n kell maradnia.
  Más lábakhoz szoftveres SPI és kódmódosítás szükséges; a lassabb
  kijelzőfrissítés csökkentheti az
  ADC-minták feldolgozására rendelkezésre álló időt, és növelheti a puffer
  túlcsordulásának kockázatát. Ilyen változtatásnál a vételt és a
  mintavesztést külön ellenőrizni kell.
  A JP1 középső lábát a kijelzőnek megfelelően a +3,3 V-os vagy a +5 V-os
  oldalhoz kell kapcsolni, egyszerre csak az egyikhez. A háttérvilágítás
  J1-7 lába ettől függetlenül az R22 = 390 Ω ellenálláson át +5 V-ot kap;
  ennek megfelelőségét is ellenőrizni kell a kijelzőmodulnál.

  A kijelző öt jelvezetékén R23–R27 egyenként 10 kΩ-os soros ellenállás,
  amelyeket rendre a JP2–JP6 zárása áthidal. Nyitott jumpernél a megfelelő
  jel az ellenálláson keresztül halad. Ezek az ellenállások önmagukban nem
  alakítják át az 5 V-os logikai szintet 3,3 V-ra: ellenőrizni kell a
  kijelző bemeneteinek megengedett feszültségét, és szükség esetén megfelelő
  szintillesztőt kell használni. A soros ellenállások hatását a gyors SPI-jelre
  is ellenőrizni kell.

### Kijelző és szinkronállapot

A felső sorban balra az antennaikon jelzi a `Carrier` állapotát (aktív
vételnél hullámvonalakkal), középen a kör alakú ikon a `Sync` állapotát,
jobbra pedig a mért Vcc látható; sikertelen feszültségméréskor `ERR`
jelenik meg. Alatta az idő (`HH:MM` és a jobb oldalon másodperc), majd a
dátum (`YYYY.MM.DD`) látható. Az óra és a perc együtt, a másodperc külön,
a dátum pedig egészében frissül, ha az adott érték megváltozik. Érvényes idő
nélkül az idő helyén
`--:--`, a dátum helyén kötőjelek jelennek meg. A vízszintes vonallal
elválasztott láblécben balra az AGC fokozata (`G0`–`G7`), jobbra az
`SNR: +0 dB` formátumú érték látható. Az első becslésig `SNR: -- dB`
jelenik meg. Az `SNR:` felirat az induláskor kerül a láblécre, később csak
az értéke frissül.

A `Carrier` a frekvenciaenergia-detektor állapota. A `Sync` akkor aktív,
ha van elfogadott idő, a jelfolyam állapota egészséges, az utolsó érvényes
időtávirat 30 másodpercnél frissebb, és az utolsó megfelelő energiájú
vétel 1 másodpercnél frissebb. Emiatt az aktív antennaikon önmagában nem
jelenti azt, hogy az óra szinkronizált. A már elfogadott idő vételkieséskor
is továbbjár, így a kijelzett idő önmagában nem bizonyít friss szinkront.

Az alsó `SNR`-érték becslés: a nagyobbik Goertzel-energiát a 40 mintás
ablak váltakozó energiájára skálázza, majd a fennmaradó energiához
hasonlítja. A becslés csak akkor gyűjt új mintákat, ha legalább 80 ms-ig
folyamatosan az alacsonyabb frekvencia dominál, vagyis a vevő a táviratok
közötti sípolást érzékeli. Az SNR kiolvasása és kijelzőfrissítése is erre
az időszakra korlátozódik; a kijelző a sípolás után az utolsó értéket tartja
meg. A kijelző 250 ms-onként ellenőrzi a sípolás állapotát. Az exponenciális
átlagolás mellett a kijelzett érték a frissítések között kiolvasott SNR-ek
átlaga. A kijelzési periódus az `src/HgaDisplay.cpp` fájlban található
`HGA_SNR_DISPLAY_UPDATE_INTERVAL_MS` konstanssal hangolható; alapértéke 1000 ms.
Az eredmény -20 és +20 dB közé korlátozott.
A fennmaradó energia a zaj mellett
interferenciát, torzítást és a frekvenciaváltások átmeneteit is tartalmazza,
ezért az érték nem kalibrált rádiófrekvenciás SNR, hanem a dekódolási
sávban, a nyugalmi sípolás alatt mért jel/zavar arányának közelítése. A
közeli frekvenciájú zavar ettől még nem különíthető el a HGA22-jeltől.
Az SNR-érték területének törlése közben a program részletekben feldolgozza
a várakozó ADC-mintákat, hogy csökkentse a puffer megtelésének esélyét.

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

#### Miért kell a mintákat rajzolás közben is feldolgozni?

A Timer2 ütemezi az ADC-t, az ADC-megszakítás pedig körpufferbe teszi a
mintákat. A [HgaSampling::service](src/HgaSampling.cpp) nem indítja újra a
mintavételezést: a már várakozó mintákat adja át a vevő feldolgozásának.
Ezt a főciklus is hívja, de a kijelző rajzolása közben a főciklus nem tud
visszatérni ide, miközben az ADC tovább tölti a puffert.

A 256 bájtos körpufferben egy helyet a tele és az üres állapot
megkülönböztetésére kell fenntartani, így legfeljebb 255 minta várakozhat.
8 kHz-es mintavételnél ez üres pufferből is csak kb. 32 ms tartalék; ha már
vannak benne minták, kevesebb. Ha megtelik, minták vesznek el: a program
eldobja a függő mintákat, visszaállítja a dekódereket és érvényteleníti a
Sync állapotot. Új érvényes időtávirat állítja vissza; a Carrier ettől még
aktív maradhat.

A kijelzőkönyvtár a sávok és karakterek rajzolásakor sok pixelt dolgoz fel.
Egy hibakeresési napló 38 puffermegteléséből 33 az SNR kiszámítása vagy
rajzolása közben történt. Ezért az SNR-érték területének törlése kisebb
darabokban történik, köztük mintafeldolgozással. A fejléc-, idő- és
dátumrajzolás közben is vannak ilyen hívások. Ezek együttműködési pontok,
nem felesleges ismétlések: segítenek, hogy rajzolás közben ne gyűljön
össze túl sok minta. A javítás után a felhasználói próba szerint jobb lett
a vétel, de ez nem garantálja, hogy más terhelésnél nem lesz túlcsordulás.
A `Mintapuffer:` és `Tele:` naplósorokkal továbbra is ellenőrizhető a
működés; a `Tele:` a megtelés pillanatát jelöli, nem feltétlenül annak
egyetlen kiváltó okát.

### 2. A két frekvencia összehasonlítása

A program két Goertzel-szűrővel vizsgálja a mintákat. A Goertzel-algoritmus
egy kiválasztott frekvencia jelenlétét becsüli: a mi esetünkben azt méri,
mennyire erős az egyik, illetve a másik keresett összetevő. A két eredmény
relatív energiaérték; nem voltban vagy decibelben megadott, kalibrált
jelszint.

A szűrők alapértéke **1900 Hz** és **2240 Hz**; a felső frekvencia az alsó
plusz 340 Hz. Ezek szoftveres értékek, nem a rajzból következő, igazolt IF-ek.
Az alsó alapfrekvenciát és a frekvenciaeltolást az `include/defines.h` fájlban
a `HGA_LOW_FREQUENCY_DEFAULT`, illetve a `HGA_HIGH_FREQUENCY_OFFSET_DEFAULT`
határozza meg. Eltérő alapértékeknél az együtthatók induláskor számítódnak ki,
kikapcsolt automatikus hangolás esetén is.
Az automatikus hangolás a két frekvenciát együtt tolja el, és az adott Nano
számára érvényes párt az első sikeres vétel után megjegyzi.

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
szoftveres Goertzel-szűrők célfrekvenciáit módosítja. Érvényes EEPROM-mentés
esetén újraindításkor a mentett párt használja; mentés hiányában az
alapértelmezett párral indul.

Új vagy érvénytelen EEPROM-mentésnél az automata elsőként a bevált
1900/2240 Hz-es párral próbál venni. Ha
indulás után 12 másodpercig, vagy az utolsó érvényes időtávirat óta
30 másodpercig nincs új érvényes időtávirat, kiegészítő Goertzel-mérésekkel
1200–3000 Hz között 50 Hz-es lépésekkel a nyugalmi (folyamatosan szóló)
hangot keresi. Egy pásztázás kb. 1,5 másodperc; négy pásztázás binenkénti
**minimumát** vesszük, így csak a végig jelen lévő
nyugalmi hang marad magas, a csak távirat közben megszólaló felső hang nem.
A legnagyobb minimumú bin csúcsát a két szomszédos bin alapján parabolikus
interpolációval finomítja (kb. ±25 Hz). A keresés közben a dekódolás
folytatódik.

A talált hang az alsó frekvencia; a felső ebből adódik: alsó + 340 Hz. Ha
az új frekvenciapárral 30 másodpercig nem érkezik érvényes időtávirat,
a vevő visszaáll az utolsó igazolt párra (ilyen még nem volt: az induló
1900/2240 Hz-re), és később újra próbálkozhat. Átálláskor a részleges
táviratot eldobja. A keresést és az átállásig eltelt időt mintavesztés vagy
más megszakítás megnövelheti.

Az igazolás feltétele egy helyes ellenőrzőösszegű és érvényes dátumú
időtávirat. Ekkor a firmware az alsó frekvenciát EEPROM-ba menti; a felső
frekvenciát továbbra is az alsóból és a 340 Hz-es eltérésből számítja. A
rekord aláírást, verziót és ellenőrző bájtot is tartalmaz. Csak az első
igazoláskor, illetve tényleges frekvenciaváltozáskor ír, nem minden
bekapcsoláskor vagy táviratnál.

Érvényes EEPROM-rekord esetén induláskor a mentett pár töltődik be, és az
automatikus keresés zárolva marad. A firmware nem hangolja újra a készüléket
csupán azért, mert átmenetileg nem vesz időtáviratot: az elvesző vétel ilyenkor
nem írja felül a korábban igazolt készülékspecifikus beállítást. Üres, hibás
vagy más verziójú rekord esetén az alapértelmezett párral indul, majd a fent
leírt keresés és igazolás következik. Ez abból indul ki, hogy a keverőjelet és
a mintavételezést ugyanaz a Nano-órajel vezérli, ezért a már igazolt pár
relatív hangolása az adott készüléken tartós. Órajel- és alkatrészváltozás,
illetve hardvercsere esetén újrakalibrálásra lehet szükség.

Kézi újrakalibráláshoz a [defines.h](include/defines.h) fájlban ideiglenesen
állítsd `HGA_TUNER_FORCE_SEARCH` értékét `1`-re, fordítsd és töltsd fel a
firmware-t, majd várj egy érvényes időtáviratra. Az új igazolt pár felülírja
az EEPROM-rekordot. Ezután állítsd vissza az értéket `0`-ra és töltsd fel
ismét a firmware-t; a következő indulástól az elmentett párt használja
keresés nélkül.

Csak egy helyes ellenőrzőösszegű és érvényes dátumú időtávirat igazolja a
kipróbált beállítást. Egy hangos zavarójel is válhat jelöltté; az automata
nem bizonyítja, hogy a spektrális csúcs HGA22-jel. Gyenge, elnyomott vagy a
keresési tartományon kívüli jel, illetve a feltételezettől eltérő
hangtávolság esetén nem garantált a vétel. Ez a módszer kísérleti, a
megépített készüléken ellenőrizni kell a vételt és a mintatúlcsordulásokat.

A [defines.h](include/defines.h) fájlban `HGA_AUTO_TUNE` értékét `0`-ra
állítva és újrafordítva a rögzített 1900/2240 Hz-es működés áll vissza;
alapértéke `1`. A `HGA_TUNER_FORCE_SEARCH` alapértéke `0`. A
`HGA_AUTO_TUNE_SCORE_THRESHOLD` a normalizált csúcspontszám küszöbe,
alapértéke `256`. Csökkentésével gyengébb hang is frekvenciajelöltté válhat;
a dekóder energiaküszöbét ez nem változtatja.

Az `HGA_DECODER_ENERGY_THRESHOLD` alapértéke `20`, amely az inverz és
kompenzált dekóderek érzékenységét adja meg. Az `HGA_ADAPTIVE_RELAXATION_PERCENT`
alapértéke `90` (10% lazítás), amely az adaptív döntés könnyebben azonosítja
a magasabb frekvenciát. Nagyobb érték = szigorúbb, kisebb érték = lazább
döntés. Erős jelszintnél (alacsony AGC) az alacsonyabb érték segít az inverz
és kompenzált dekódereknek.

#### Vételi próba két Nanóval

Egy megépített vevőn, két különböző Nanóval végzett próbában:

| Nano | Vételnél használt célfrekvenciák | Megfigyelés |
|---|---|---|
| Eredeti | 1900/2240 Hz | A kezdő beállítással érvényes időtáviratok érkeztek, áthangolás nélkül. |
| Másik | 2075/2415 Hz | A kezdő beállítással nem érkezett érvényes időtávirat; az automatikus keresés után igen. |
| Másik, újabb napló | 2100/2440 Hz | Az automatikus keresés után két vételi időszakban is elfogadtak időtáviratot. |

Mindegyik naplóban megjelent a `mód=igazolt` állapot, és több vételi
alkalommal nőtt az érvényes időtáviratok számlálója. Ugyanazt a táviratot
több dekóder is elfogadhatja, ezért a párhuzamos számlálók növekedése nem
feltétlenül jelent külön táviratokat. A naplókban néhány túlcsordulás is
előfordult; a hosszú távú stabilitás további próbát igényel.

Az eltérés lehetséges oka a Nanók órajelének eltérése, de ezt nem mérték
meg. A kezdő párhoz képest a másik két naplóban kiválasztott pár 175,
illetve 200 Hz-cel magasabb. Ezek szoftveres célfrekvenciák különbségei,
nem a tényleges FSK-hangok vagy órajelek pontos különbségének mérései.
Az eredeti Nano kezdő párját a program nem optimalizálta külön, mivel azon
már sikeres volt a vétel.

Az órajelre vonatkozó szemléltető becsléshez a firmware névleges
16 MHz-es órajelből 120-as osztással kb. 133 333 Hz-es keverőjelet állít
elő. Ha az adó frekvenciája és a keverési ág azonos lenne, és a
200 Hz-es eltérést teljes egészében a keverőjel órajelkülönbsége okozná,
akkor ez egyszerű közelítéssel `200 × 120 = 24 000 Hz` különbségnek
felelne meg a Nano órajelében: kb. **0,15%**, azaz **1500 ppm**.

Ez csak nagyságrendi példa: a 200 Hz kiválasztott szűrőfrekvenciák
különbsége, nem pontosan megmért hangeltérés; az egyszerű számítás a
mintavételi órajel eltérését is elhanyagolja. A napló alapján a tényleges
órajelkülönbség és annak iránya nem állapítható meg.

### 3. Mikor elég erős a jel?

A dekódolás előtt a program megnézi a két energia közül a nagyobbat.
Ha ez eléri a `HGA_DECODER_ENERGY_THRESHOLD` értékét, a program az
energiákból új frekvenciadöntést készít. A küszöb a
[defines.h](include/defines.h) fájlban jelenleg **20**, relatív
Goertzel-energiaegységben, nem 20 volt vagy 20 százalék. Ez a kisebb küszöb
a dekódereket érzékenyebbé teszi, ami gyengébb jelnél vagy zavaros
körülmények között segít az időtáviratok dekódolásában.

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

Ez is fordított polaritással adja tovább a bitet, de **adaptívan** súlyozza
az energiákat: a vevő a két hang lassan csökkenő csúcsszintjét követi (az alsót
az üresjárati sípolásból, a felsőt a táviratokból, kb. 40 s felejtési idővel),
és mindkét hangot a saját csúcsához viszonyítja:

```text
felső / felső_csúcs > alsó / alsó_csúcs
```

Amíg valamelyik csúcs nem ismert (indulás, erősítésváltás után), a korábbi
rögzített szabályt használja. Erősítésváltáskor a csúcsok nullázódnak.

A **korai** dekóder továbbra is a rögzített szabályt használja:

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

További források:

- [EFR táviratformátum és időszinkronizálás](https://k183.bake-neko.net/ji3bnb/pdf/teleswitch_document_004.pdf).
- [IEC 60870-5-101 táviratszerkezet és FT1.2 keret](https://infosys.beckhoff.com/content/1033/ts650x_tcplc_iec60870-5-10x/11700014987.html).
  A keret hasonlósága nem jelenti a teljes IEC-szabvány megvalósítását.
- [HGA22 modulációs spektrum megfigyelése](https://klubnl.pl/rsgb_lf_group-archives/cgi-bin/mesg.cgi?a=rsgb_lf_group&i=F0D5D60642534150BC5B5EF194055871%40White):
  a nyugalmi vivőt 135,43 kHz-en, a távirat alatti kitérést 135,77 kHz-en írja le.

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

A soros napló `Dekóder:` sora azt mutatja, hogy indulás óta az egyes
dekóderek hány **érvényes időtáviratot** fogadtak. Például a `komp.=26`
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

A diagnosztikai kimeneti formátum egy kompakt, **egy sor/másodperc** az
alábbi formában:

```
AGC=5 ADC=50-200 FSK=4500/3200 AC=1800000 OVF=2 Viv=OK FRM=42/1337 DEC=I:105 C:142 E:128
```

Egy sortörés után újra ugyanez az egysoros kimeneti formátum.

#### A sorok jelentése

- **AGC=N:** az aktuális erősítési fokozat (0–7); lásd az [AGC táblázat](#agc-fokozatok).
- **ADC=min-max:** az A0 bemenet 8 bites mintáinak legkisebb és legnagyobb értéke az
  időszakban. Az A0 a középfrekvenciás erősítő kimenetére csatlakozik, nem közvetlenül
  az antennafeszültségre. A szélső értékek elérése (0 vagy 255) ADC-levágásra utalhat.
- **FSK=alsó/felső:** az aktuális célfrekvenciákra hangolt Goertzel-szűrők legnagyobb
  relatív energiája az időszakban. A két maximum nem feltétlenül ugyanabban az ablakban
  keletkezik, és nem kalibrált jelszint.
- **AC=N:** az ablak teljes váltakozó energiája az időszakban (nem kalibrált érték). Az AC
  energia és az FSK energiák aránya a vivőjelzés és az üresjárati sípolás detektálásában használt.
  Az AC energia szintje jellemzi az összeséges jel intenzitását; alacsony AC érték zavaros
  vagy gyenge vételre utalhat.
- **OVF=N:** a mintavesztési (túlcsordulási) események száma az aktuális másodpercben, nem az
  elveszett minták darabszáma. Túlcsorduláskor a firmware eldobja a függő mintákat
  és visszaállítja a dekóderállapotokat, ezért az éppen folyamatban lévő távirat
  megszakadhat.
- **Viv=OK/--:** az aktuális vivőjelzés állapota (`OK` vagy `--`). A vivőjelzés
  közeli frekvenciájú zavartól is aktív lehet.
- **FRM=N/M:** az óra vételekének száma az aktuális másodpercben (**N**) és az
  akkumulált összeg a bekapcsolás óta (**M**). Ha több dekóder egyidejűleg vette
  ugyanazt az időt, az **N** és **M** csak eggyel nő, mert az óra csak egyszer
  frissül. A **DEC** számlálók viszont mutatják, hogy melyik dekóder(ek) járult(ak)
  hozzá a vételhez, ezek külön növekednek, ha több dekóder is közreműködött.
- **DEC=I:M C:M E:M:** az egyes dekóderek akkumulált teljesítménye a bekapcsolás óta:
  - **I** (Inverted/Fordított): fordított bitrendű dekóder által elfogadott táviratok
  - **C** (Compensated/Kompenzált): kompenzált dekóder által elfogadott táviratok
  - **E** (Early/Korai): korai (előzetes) mintavételezésű dekóder által elfogadott táviratok
