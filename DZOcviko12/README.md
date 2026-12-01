# DZO cvičenie 12 – Projekcia a spätná projekcia

Riešenie [zadania Backprojection](https://geordi.github.io/cv-courses/backprojection.html)
v C++17 s OpenCV. Program vytvorí projekcie sivého obrazu pre uhly 0° až 179°
po 1°, zostaví sinogram a z projekcií vytvorí nefiltrovanú spätnú projekciu.
Lokálna kópia stránky je v `zadanie.html`.

## Spustenie

V PowerShelli:

```powershell
cd D:\DZOall\DZOcviko12
.\run.cmd
```

Skript skompiluje `main.cpp` do `build/dzo_backprojection.exe`, vykoná
automatické kontroly, uloží výsledky a otvorí porovnávacie okno veľkosti
900 × 300 pixelov. Zatvorí ho ľubovoľný kláves. Používa existujúci kompilátor
MSYS2 MinGW64 a OpenCV v `C:\msys64\mingw64`.

```powershell
.\run.cmd --no-show
.\run.cmd --self-test
.\run.cmd --help
.\run.cmd "D:\obrazky\foto.png" --output "output" --no-show
```

Predvolený vstup `images/input.png` je ukážkový obraz zo zadania. Vlastný
farebný vstup sa načíta ako 8-bitový sivý obraz a zachová si rozmery.
Prepínač `--output` určuje priečinok výsledkov; predvolene je to priečinok
cvičenia. Pri opakovanom spustení sa výstupy prepíšu.

Alternatívne zostavenie pri dostupnom balíku OpenCV:

```powershell
cmake -S . -B build-cmake
cmake --build build-cmake --config Release
```

## Postup podľa zadania

1. Obraz sa prevedie na `CV_32F`. Pre každý uhol v intervale `[0°, 180°)`
   sa otočí okolo stredu so stupňom 1°. Otočenie používa bilineárnu
   interpoláciu a nulu mimo vstupného obrazu.
2. Na otočenom obraze sa v každom riadku sčítajú jasy pozdĺž osi `x`.
   Projekcia má teda jeden člen pre každú pozíciu detektora na osi `y`.
   Súčet sa ukladá ako `float`, preto sa hodnoty nad 255 neorežú.
3. Projekcie tvoria stĺpce surového sinogramu typu `CV_32F` s rozmermi
   180 uhlov × výška obrazu.
4. Pri spätnej projekcii sa hodnoty príslušnej projekcie zopakujú cez
   všetky stĺpce obrazu. Takýto obraz sa otočí o opačný uhol a pripočíta
   do akumulátora typu `CV_32F`.
5. Surový sinogram aj akumulátor sa až po výpočte nezávisle prevedú na
   rozsah 0–255 pre zobrazenie. Zobrazovaný sinogram je horizontálne
   zväčšený 2×, podobne ako referenčný obrázok. V súbore `data.yml.gz`
   zostávajú pôvodné hodnoty bez normalizácie.

Nefiltrovaná spätná projekcia má typické rozmazanie, preto výsledok nie je
ostrým obrazom pôvodného vstupu. Filtrovanie projekcií nie je súčasťou
tohto zadania.

## Výsledky

Pôvodné obrázky zo stránky sú uložené v `reference/`.

![Vstup, sinogram a spätná projekcia](result_images.png)

| Súbor | Obsah |
| --- | --- |
| `image.png` | Sivý vstupný obraz |
| `sinogram.png` | Normalizovaný sinogram, 2× širší na zobrazenie |
| `backprojected.png` | Normalizovaná nefiltrovaná spätná projekcia |
| `result_images.png` | Trojpanelové porovnanie |
| `data.yml.gz` | Surový `CV_32F` sinogram a spätná projekcia |
| `metrics.txt` | Rozmery a rozsahy surových hodnôt |

Na referenčnom vstupe 320 × 240 vznikne surový sinogram 180 × 240.
Maximálna hodnota projekcie je 6 295 a akumulátor dosahuje približne
560 000. `--self-test` overuje súčty riadkov nad 255, projekcie pri 0° a 90°,
spätnú projekciu pri 0° a nulový obraz.
