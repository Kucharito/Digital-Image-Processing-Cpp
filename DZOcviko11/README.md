# DZO cvičenie 11 – Zúženie hrán a dvojité prahovanie

Riešenie [zadania Edge Thinning and Double Thresholding](https://geordi.github.io/cv-courses/edge_thinning.html)
v C++17 s OpenCV. Program vypočíta gradient centrálnymi diferenciami,
potlačí hodnoty mimo lokálneho maxima v smere gradientu a použije dvojité
prahovanie s nadväzovaním slabých hrán na silné. Výpočty sú implementované
ručne; OpenCV slúži na načítanie, uloženie a zobrazenie obrazov. Lokálna kópia
stránky je v `zadanie.html`.

## Spustenie

V PowerShelli:

```powershell
cd D:\DZOall\DZOcviko11
.\run.cmd
```

Skript skompiluje `main.cpp` do `build/dzo_thinning.exe`, vykoná automatické
kontroly, uloží výsledky a otvorí porovnávacie okno veľkosti 800 × 640 pixelov.
Uložený `result_images.png` má plné rozlíšenie. Okno zatvorí ľubovoľný kláves.
Skript používa existujúci kompilátor MSYS2 MinGW64 a OpenCV v
`C:\msys64\mingw64`.

```powershell
.\run.cmd --no-show
.\run.cmd --self-test
.\run.cmd --help
.\run.cmd "images\lena_gray.png" --no-show
.\run.cmd "D:\obrazky\foto.jpg" --low 20 --high 60 --output "output" --no-show
```

Predvolený vstup je `images/engine.png`, rovnaký ako pri cvičení 10. Farebný
vstup sa načíta ako 8-bitový sivý obraz. Prahy `--low` a `--high` sa zadávajú
na normalizovanej škále 0–255 a musia spĺňať `0 <= low < high <= 255`.
Predvolené hodnoty sú 30 a 70. `--output` určuje priečinok výsledkov;
predvolene je to priečinok cvičenia. Pri opakovanom spustení sa výstupy prepíšu.

Alternatívne zostavenie pri dostupnom balíku OpenCV:

```powershell
cmake -S . -B build-cmake
cmake --build build-cmake --config Release
```

## Postup podľa zadania

1. **Centrálne diferencie.** Pre každý pixel sa vypočíta
   `dx = (f(x-1,y) - f(x+1,y))/2`, `dy = (f(x,y-1) - f(x,y+1))/2` a
   veľkosť gradientu `sqrt(dx² + dy²)`. Znamienka zodpovedajú vzorcom na
   stránke; obrázkové súradnice majú os `y` smerujúcu nadol. Na hraniciach
   obrazu sa použije najbližší existujúci pixel.
2. **Potlačenie nelokálnych maxím.** V smere gradientu sa z veľkostí susedných
   pixelov lineárne interpolujú dve hodnoty vzdialené jeden pixel pozdĺž
   dominantnej osi. Veľkosť v aktuálnom pixeli sa zachová iba vtedy, ak je
   lokálnym maximom. Pri rovnosti dvoch susedných maxím sa zachová len jedna
   strana podľa pevného pravidla (`peak > forward`, `peak >= backward`), aby
   dvojpixelová plošina nezmizla celá.
3. **Dvojité prahovanie.** Odozva po zúžení sa normalizuje na 0–255. Hodnota
   väčšia než horný prah je silná hrana. Hodnota väčšia než dolný a najviac
   rovná hornému prahu je slabý kandidát.
4. **Nadväzovanie slabých hrán.** Od všetkých silných pixelov sa postupne
   navštívia štyria susedia: hore, dole, vľavo a vpravo. Do výsledku vstúpia
   iba slabé pixely napojené na silnú hranu, aj cez reťaz ďalších slabých
   pixelov. Iteratívny priechod dáva rovnaký výsledok ako rekurzia zo zadania
   a nepreplní zásobník pri dlhej kontúre.

## Výsledky

Schéma interpolácie zo zadania je uložená v `reference/pixel_scheme.png`.
Vstup `images/engine.png` pochádza z obrázka zadania k cvičeniu 10;
`images/lena_gray.png` je alternatívny vstup z predchádzajúcich cvičení.

![Vstup, gradient, zúženie a výsledné hrany](result_images.png)

| Súbor | Obsah |
| --- | --- |
| `image.png` | Sivý vstupný obraz |
| `gradient.png` | Normalizovaná veľkosť gradientu |
| `thinned.png` | Odozva po potlačení nelokálnych maxím |
| `strong_edges.png` | Pixely nad horným prahom |
| `weak_candidates.png` | Slabé pixely pred kontrolou spojenia |
| `edges.png` | Výsledné súvislé binárne hrany |
| `result_images.png` | Štvorpanelové porovnanie |
| `metrics.txt` | Maximálne odozvy a počty pixelov v medzikrokoch |

Na predvolenom obraze 640 × 480 zostalo po zúžení 94 625 nenulových pixelov
z pôvodných 301 509. Pri prahoch 30/70 bolo 5 187 silných pixelov a konečný
výsledok má 7 878 pixelov. `--self-test` overuje centrálne diferencie,
interpoláciu, zúženie skokovej hrany na jeden pixel a napájanie slabých
pixelov cez štvoricu susedov.
