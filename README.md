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
- [HgaSampling.cpp](src/HgaSampling.cpp): az ADC, az időzítők, a mintapuffer,
  az AGC PWM-vezérlése és a tápfeszültség mérése.
- [HgaReceiver.cpp](src/HgaReceiver.cpp) és
  [HgaReceiver.h](include/HgaReceiver.h): a vétel, a négy dekóder és az óra
  állapotának összehangolása.
- [HgaDecoder.h](include/HgaDecoder.h): egy dekóderváltozat, saját soros
  dekóderrel és táviratellenőrzővel. A változatok ugyanennek az osztálynak
  külön példányai; típusukat a létrehozáskor kapják meg és tárolják.
- [HgaGoertzel.h](include/HgaGoertzel.h),
  [HgaCarrierDetector.h](include/HgaCarrierDetector.h),
  [HgaSerialDecoder.h](include/HgaSerialDecoder.h),
  [HgaFrameParser.h](include/HgaFrameParser.h) és
  [HgaTime.h](include/HgaTime.h): a jelfeldolgozás, a keretellenőrzés és
  az időkezelés különálló elemei.
- [HgaDisplay.cpp](src/HgaDisplay.cpp): a kijelző kezelése;
  [HgaDiagnostics.cpp](src/HgaDiagnostics.cpp): a soros vételi napló.

### Az áttervezett vevőhardver állapota

A [kapcsolási rajz](KiCad/Nano-HGA22-Clock/Nano-HGA22-Clock.kicad_sch)
építési és mérési prototípus, nem bemért vagy igazolt végleges kapcsolás.
A nyomtatott áramköri terv még nincs hozzá igazítva; a firmware új
hardverhez készített változata még nincs a prototípuson kipróbálva.

- Az antenna C1 = 2,2 nF és C2 = 10–40 pF kondenzátorral hangolt; a
  ferritantenna tényleges induktivitása és rezonanciája mérendő. Q2 BF256B
  source-követő: drainje +5 V-on van, source-ellenállása R4 = 2,2 kΩ.
  Elsősorban impedanciát illeszt, nem biztosít tízszeres feszültségerősítést.
  A munkapont a tranzisztor példányszórása miatt ellenőrzendő.

- U1B rádiófrekvenciás MFB-sávszűrője 
  https://analogcircuitdesign.com/multi-feedback-band-pass-filter-calculator/
  https://quickboards.org/tools/multiple-feedback-band-pass-filter-calculator/

  R11 = 4,7 kΩ, R12 = 3 kΩ,
  R14 = 47 kΩ és C10 = C11 = 110 pF értékű. Példaként 500 Ω-os, tisztán
  ellenállásos source-kimeneti impedanciával, a C6 = 10 nF csatolással
  és az [MCP604](https://www.microchip.com/en-us/product/MCP604) tipikus
  2,8 MHz-es erősítés-sávszélesség szorzóját használó egypólusú
  opampközelítéssel az átviteli csúcs kb. 135,7 kHz és 4,3-szoros. Ez a
  Q2 kimenetétől értendő, és nem tartalmazza a source-követő erősítését.
  Ideális opamppal, egyébként azonos feltételekkel a csúcs kb. 153 kHz:
  ez mutatja, mennyire függ a hangolás az opamp frekvenciafüggésétől.
  A FET tényleges, frekvenciafüggő impedanciája és az alkatrésztűrések
  miatt a csúcs mérendő. C10 és C11 lehetőleg stabil C0G/NP0 típusú.
  R19 = 2,2 kΩ választja le a keverő kapacitív terhelését. Q1 BS170.


- U1C másodrendű Sallen–Key aluláteresztője R6 = R10 = 24 kΩ,
  C7 = 6,2 nF, C9 = 1 nF, R13 = 10 kΩ, R16 = 91 kΩ értékű.
  Az ideális, különálló fokozat kisfrekvenciás erősítése 10,1-szeres,
  sajátfrekvenciája kb. 2,66 kHz, Q-ja 0,75. A C4 = 100 nF csatolás és
  az R5 = 100 kΩ előfeszítés a teljes átvitelt is befolyásolja. Ideális,
  kis impedanciájú jelforrással számolva az erősítés kb. 9,0-szeres
  2097 Hz-en és 8,1-szeres 2437 Hz-en; a kapcsolós keverő tényleges
  impedanciája további eltérést okoz. A nagy erősítésű Sallen–Key szűrő
  érzékeny az alkatrészek tűrésére; célszerű 1%-os ellenállásokat és
  kis tűrésű, stabil kondenzátorokat használni, az átvitelt ellenőrizni.
- U1D erősítését a Vref-re kötött source-ú Q3 BF256B szabályozza. Az
  ideális ellenálláshatárokkal az erősítés kb. 4,7–47-szeres. A gate
  szűrt PWM-je 0 V és körülbelül Vref között változhat; a FET szórása,
  nemlinearitása és lezárhatósága miatt ez a tartomány nem garantált.
  C12 nem polarizált 1 µF-os kondenzátor. R15 = 866 Ω és R20 = 37 kΩ
  nem E24-es érték: ezek az AGC-hez tartoznak, nem az átméretezett
  szűrőkhöz.
- U1D kimenete közvetlenül a Nano A0 bemenetére kerül, a jel középértéke
  Vref, névleg a tápfeszültség fele. A 8 kHz-es mintavétel 4 kHz-es
  Nyquist-határán a számított aluláteresztő-csillapítás önmagában csak
  kb. 8 dB a kisfrekvenciás erősítéshez képest: ez nem garantál elegendő
  aliasgátlást. A teljes láncot és az ADC elé esetleg szükséges további
  szűrést mérés alapján kell megítélni.

Üzembe helyezéskor előbb jel nélkül mérendő a táp és Vref, valamint Q2
gate-, source- és drain-feszültsége; majd a D9 keverőjelet, U1B és U1C
kimenetét, Q3 gate-feszültségét és az A0 jelét érdemes ellenőrizni.
Vizsgálni kell a levágást, a tényleges frekvenciákat és az AGC működését
különböző jelszinteken. A DSO138 rádiófrekvenciás amplitúdó- és
szűrőmérése korlátozott pontosságú lehet. A kijelző resetje D4-en, az
AGC PWM-je D5-ön van. A firmware ezt a lábkiosztást használja.

### A kísérleti AGC működése

A D5 PWM-je az R7/R8 osztón és a C5/R9/C8 szűrésen át vezérli Q3
gate-jét. Az Arduino Timer0 eredeti PWM-beállítása és a `millis()`
időalap megmarad; a Timer1 keverőjele és a Timer2 mintavételezése
változatlan. A nagyobb PWM-kitöltés a rajz szerinti kapcsolásban nagyobb
U1D-erősítést céloz. Induláskor a kitöltés nulla, vagyis az AGC a
kisebb erősítés felől indul.

A program 2000 egymást követő ADC-mintából, azaz 250 ms-onként meghatározza
a legnagyobb és a legkisebb 8 bites érték különbségét. Ez a csúcstól
csúcsig terjedő szint az egyenfeszültségű eltolástól független. Ha a
szint 36 alatt van, a PWM 4 lépéssel nő; 56 felett 16 lépéssel csökken.
Ha a minta 0–8 vagy 247–255 közé kerül, a PWM 64 lépéssel csökken.
A PWM értéke 0 és 255 között marad. A jelenlegi, kísérleti 36–56-os
céltartományt és a lépésközöket a [defines.h](include/defines.h) fájl
adja meg; ezek kísérleti kiindulóértékek, nem helyettesítik a hardveres
mérést.

A szabályozás a teljes ADC-jelet nézi, ezért a zaj vagy egy zavaró jel
is csökkentheti az erősítést. Az ADC-n látható szint nem bizonyítja,
hogy egy korábbi fokozat nem vezérlődött túl. Túlcsorduláskor és
tápfeszültség-mérés után a részben összegyűjtött AGC-ablak törlődik,
az aktuális PWM viszont megmarad.

Bekapcsolt soros diagnosztikánál az `AGC: PWM=... szint=... szélen=...`
sor az utolsó befejezett ablak után beállított PWM-et, az ablakban mért
csúcstól csúcsig terjedő szintet és a szélsőérték közelségét jelzi.
Ha a jelentési időszakban nem készült teljes ablak, `AGC: nincs mérés`
jelenik meg.
Ha a `szélen` tartósan 1 és a PWM már 0, az AGC nem tudja tovább
csökkenteni az erősítést; ellenőrizni kell a jelalakot és az
előfeszítéseket. Az üzembe helyezéskor a Q3 gate-feszültségét és az A0
jelalakját különböző jelszinteken is mérni kell.

### 1. Frekvenciaváltásokból minták

Az adó FSK-modulációt használ: a digitális információt két egymáshoz közeli
frekvencia közötti váltás hordozza. Ezt úgy lehet elképzelni, mintha két
különböző magasságú hang váltakozna. A vevő feladata megállapítani, hogy
egy adott időszakban melyik „hang” volt erősebb.

A rádiófrekvenciás jelet az analóg áramkör erősíti, majd egy helyi
oszcillátor jelével keveri. A Nano D9 lába névleg 133 333,33 Hz-es
keverőjelet állít elő. A forráskódban feltételezett 135 430 és 135 770 Hz-es
bemenetekből így névleg körülbelül 2097 és 2437 Hz-es különbségi összetevő
keletkezik. Ezeket az analóg fokozat tovább feldolgozza, és az A0 bemenetre
vezeti.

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

A jelenlegi szűrők kísérleti, korábbi vételi próbák alapján választott
**1900 Hz** és **2240 Hz** környéki összetevőket vizsgálnak. A korábban
feltételezett 135430 Hz-es és 135770 Hz-es rádiófrekvenciák, valamint a
133333 Hz-es keverőjel különbsége 2097 Hz és 2437 Hz lenne; a tényleges
keverési frekvenciákat mérés még nem igazolta.

Mindkét szűrő egyszerre az utolsó **40 mintát**, vagyis 5 ms-nyi jelet
vizsgál. Az ablak 10 mintánként, azaz **1,25 ms-onként** lép tovább, ezért
az egymás utáni ablakok átfednek. Minden lépésben két szám keletkezik:

- **alsó energia:** a 1900 Hz körüli összetevőre;
- **felső energia:** a 2240 Hz körüli összetevőre.

Az ablak átlaga ki van vonva a mintákból, így a mérés az egyenfeszültségű
eltolás helyett a váltakozó összetevőre összpontosít. Mivel az ablak több
mintát fog össze, egy frekvenciaváltás nem feltétlenül jelenik meg azonnal,
éles lépcsőként az energiadöntésben.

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

A **Carrier** kijelzés ettől külön működik: saját, jelenleg 200-as
energiaküszöböt, a teljes váltakozó energiához való viszonyítást és
hiszterézist használ. A Carrier jelzés ezért nem jelenti automatikusan
azt, hogy az adó azonosítható vagy az idő dekódolható; közeli frekvenciájú
zavar is kiválthatja.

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
Mérés: ms=1000 vivő=1 AC-csúcs=100
ADC: min=86 max=94 szélső=0
FSK-csúcs: alsó=1056 felső=145
Ablak: alsó=800 felső=0 gyenge=0
Bájt: normál=0 ford.=0 komp.=0 korai=0
Túlcsordulás=0 időtávirat=0
Idő össz.: normál=0 ford.=2
Idő össz.: komp.=3 korai=3
```

- **Mérés:** az időszak tényleges hossza, a végén érvényes vivőjelzés és
  az ablak teljes váltakozó energiájának maximuma (AC-csúcs), 10 ms-onként
  vizsgálva. A vivőjelzés közeli frekvenciájú zavartól is aktív lehet.
- **ADC:** az A0 bemenet 8 bites mintáinak legkisebb és legnagyobb értéke,
  valamint a 0 vagy 255 értékű minták száma. Ezek a középfrekvenciás
  erősítő kimenetére vonatkoznak, nem közvetlenül az antennafeszültségre.
  A szélső értékek elérése túlvezérlésre utalhat.
- **FSK-csúcs:** a 1900 és 2240 Hz-re hangolt Goertzel-szűrők legnagyobb,
  relatív energiája. A két maximum nem feltétlenül ugyanabban az ablakban
  keletkezik; sem ezek, sem az AC-csúcs nem kalibrált jelszint.
- **Ablak:** az alsó, illetve felső frekvenciát erősebbnek mérő, valamint a
  100-as dekóderküszöb alatti ablakok száma. Az ablakok 1,25 ms-onként
  követik egymást és átfednek; a küszöb alatti ablakok külön szerepelnek.
- **Bájt:** az egyes dekóderek által paritással és stopbittel elfogadott
  bájtok száma; a „ford.” a fordított, a „komp.” a kompenzált dekódert jelöli.
  Ezek a bájtok még nem feltétlenül alkotnak érvényes táviratot.
- **Túlcsordulás:** a főciklus által észlelt mintavesztési események száma;
  nem az elveszett minták darabszáma. Az **időtávirat** az elfogadott
  érvényes időtáviratok száma; ugyanazt több dekóder is elfogadhatja.
- **Idő össz.:** az egyes dekóderek által a készülék indulása óta
  elfogadott érvényes időtáviratok száma. A számlálók újraindításkor
  nullázódnak. Ha egy számláló nem nő, az adott idő alatt nem volt sikeres
  időtávirata; ez önmagában nem jelenti azt, hogy az adó éppen sugárzott
  időtáviratot. Ugyanazt a táviratot több dekóder is elfogadhatja.

Összehasonlításhoz érdemes legalább 30 másodpercnyi adatot rögzíteni,
majd a ferritantennát elfordítva újabb 30 másodpercet mérni. A soros
diagnosztika többletterhelést okozhat: ha túlcsordulást jelez, az adott
mérés nem bizonyítja, hogy a diagnosztika nélkül is fellép a mintavesztés.
A soros portot egyszerre csak egy alkalmazás használhatja.

A dekóder 100-as energiaküszöbe kísérleti beállítás a gyengébb jelhez.
Nem változtatja meg a vivőjelzés külön 200-as küszöbét; a megbízható
vételt a megépített készüléken, érvényes időtáviratokkal kell ellenőrizni.
