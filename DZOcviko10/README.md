# DZO cvičenie 10 – Detekcia hrán

Riešenie [zadania Edge Detection](https://geordi.github.io/cv-courses/edge_detection.html)
v C++17 s OpenCV. Program počíta tri metódy detekcie hrán podľa vzorcov v zadaní:
prvú deriváciu, druhú deriváciu (Laplacián) a Sobelov operátor. Výpočty pre
jednotlivé pixely sú implementované ručne; OpenCV slúži na načítanie, uloženie,
normalizáciu a zobrazenie obrazov. `cv::Sobel` ani `cv::Laplacian` sa nepoužívajú.
Lokálna kópia stránky je v `zadanie.html`.

## Spustenie

V PowerShelli:

```powershell
cd D:\DZOall\DZOcviko10
.\run.cmd
```

Skript skompiluje `main.cpp` do `build/dzo_edges.exe`, spustí automatické
kontroly, vytvorí výsledné obrázky a otvorí porovnávacie okno s veľkosťou
800 × 640 pixelov. Uložený obrázok `result_images.png` zostáva v plnom
rozlíšení. Okno zatvorí
ľubovoľný kláves. Používa existujúci kompilátor MSYS2 MinGW64 a OpenCV v
`C:\msys64\mingw64`.

```powershell
.\run.cmd --no-show
.\run.cmd --self-test
.\run.cmd --help
.\run.cmd "images\lena_gray.png" --no-show
.\run.cmd "D:\obrazky\foto.jpg" --threshold 60 --output "output" --no-show
```

Predvolený vstup je `images/engine.png`. Farebný vstup sa načíta ako 8-bitový
sivý obraz. Prepínač `--threshold` prijíma celé číslo od 0 do 255; predvolená
hodnota je 40. `--output` určuje priečinok výsledkov, predvolene aktuálny
priečinok cvičenia. Výstupné súbory sa pri ďalšom spustení prepíšu.

Alternatívne zostavenie pri dostupnom balíku OpenCV:

```powershell
cmake -S . -B build-cmake
cmake --build build-cmake --config Release
```

## Postup podľa zadania

Pre sivý obraz `f(x, y)` program na každom pixeli vypočíta:

1. **Prvú deriváciu:** `fx = f(x+1,y) - f(x,y)`,
   `fy = f(x,y+1) - f(x,y)` a veľkosť hrany `sqrt(fx² + fy²)`.
2. **Laplacián:** `f(x-1,y) + f(x+1,y) + f(x,y-1) + f(x,y+1) - 4f(x,y)`.
   Znamienko sa zachová pre vyhľadanie prechodov cez nulu. Na porovnávacom
   obrázku sa zobrazuje absolútna hodnota odozvy.
3. **Sobelov operátor:** z okolia 3 × 3 sa vypočítajú odozvy
   `sx = (C-A) + 2(F-D) + (I-G)` a
   `sy = (A-G) + 2(B-H) + (C-I)`. Výsledkom je `sqrt(sx² + sy²)`.

Na hranici obrazu sa súradnice mimo obrazu prichytia k najbližšiemu pixelu.
Odozva každej metódy sa pre zobrazenie samostatne normalizuje na rozsah
0–255. Prah sa používa až na normalizované odozvy. Pri Laplaciáne binárny
výstup označuje susedné pixely s opačným znamienkom; aspoň jedna strana
prechodu musí prekročiť zvolený prah. Obraz bez odozvy sa normalizuje na
čiernu bez delenia nulou.

## Vstup a výsledky

Samostatná pôvodná fotografia nie je na stránke zadania odkazovaná. Súbor
`images/engine.png` je preto výrez ľavého horného panelu z obrázka
`reference/expected_output.png`, ktorý je prevzatý priamo zo zadania. V
`images/lena_gray.png` je aj alternatívny vstup z predchádzajúcich cvičení.

![Vstup a tri metódy detekcie hrán](result_images.png)

Program vytvorí:

| Súbor | Obsah |
| --- | --- |
| `image.png` | Sivý vstupný obraz |
| `first_derivative.png` | Normalizovaná veľkosť prvej derivácie |
| `laplacian.png` | Normalizovaná absolútna hodnota Laplaciánu |
| `laplacian_signed.png` | Znamienkový Laplacián: sivá je nula, svetlá kladná, tmavá záporná hodnota |
| `sobel.png` | Normalizovaná veľkosť Sobelovej odozvy |
| `first_edges.png` | Binárne hrany z prvej derivácie po prahovaní |
| `laplacian_zero_crossings.png` | Binárne prechody Laplaciánu cez nulu |
| `sobel_edges.png` | Binárne hrany Sobelovho operátora po prahovaní |
| `result_images.png` | Štvorpanelové porovnanie ako v zadaní |
| `metrics.txt` | Maximálne odozvy a počty označených pixelov |

Pri predvolenom vstupe 640 × 480 a prahu 40 program označil 16 642 pixelov
prvou deriváciou, 8 205 prechodmi Laplaciánu cez nulu a 27 377 Sobelovým
operátorom. `--self-test` overuje známe hodnoty na konštantnom obraze,
lineárnom prechode a ostrej skokovej hrane.
