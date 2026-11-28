# HGA22-vevő

## Soros vételi diagnosztika

A diagnosztika alapértelmezés szerint kikapcsolt. Bekapcsolásához definiáld
a `__DEBUG__` makrót fordításkor, például a `platformio.ini` környezetében
a `build_flags = -D__DEBUG__` beállítással. Az így feltöltött program
automatikusan naplóz; a makró nélkül nem használja a soros naplózást.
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

Összehasonlításhoz érdemes legalább 30 másodpercnyi adatot rögzíteni,
majd a ferritantennát elfordítva újabb 30 másodpercet mérni. A soros
diagnosztika többletterhelést okozhat: ha túlcsordulást jelez, az adott
mérés nem bizonyítja, hogy a diagnosztika nélkül is fellép a mintavesztés.
A soros portot egyszerre csak egy alkalmazás használhatja.

A dekóder 100-as energiaküszöbe kísérleti beállítás a gyengébb jelhez.
Nem változtatja meg a vivőjelzés külön 200-as küszöbét; a megbízható
vételt a megépített készüléken, érvényes időtáviratokkal kell ellenőrizni.
