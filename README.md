# Lyžiar - hra pre ESP32

**Autor:** Martin Raček (xracekm00)  
**Dátum:** 14. 12. 2026  
**Videoukážka:** https://youtu.be/hyzGN_bDk7A

![Screenshot z hry](images/game.png)

## 1. Úvod

### 1.1 Cieľ projektu

V rámci projektu na IMP som sa rozhodol implementovať hru „Lyžiar“. Vybral som si ju kvôli proporcionálnemu ovládaniu joystickom a tiež preto, že sa blížia Vianoce a mal som na mysli lyžovanie. Hráč ovláda lyžiara, ktorý môže zatáčať do strán, brzdiť a zrýchľovať. Na hracej ploche sa generujú prekážky (stromy), ktorým sa treba vyhýbať. Za úspešné obídenie stromov hráč získava body, ktoré sa akumulujú ako skóre. Po náraze hra končí.

### 1.2 Použitý hardvér a nástroje

- vývojová doska WeMos D1 R32 (ESP32)
- OLED display SSD1306 s rozlíšením 128×64
- analógový joystick s tlačidlom
- breadboard a prepojovacie vodiče (jumpery)
- ESP-IDF vo verzii 5.5.6, jazyk C
- knižnica nopnop2002/esp-idf-ssd1306 na prácu s displayom

## 2. Príprava

### 2.1 Zapojenie

| Súčiastka | Pin súčiastky | Pin dosky |
|---|---|---|
| display | VCC | 3V3 |
| display | GND | GND |
| display | SCL | SCL (GPIO22) |
| display | SDA | SDA (GPIO21) |
| Joystick | +5V | 3V3 |
| Joystick | GND | GND |
| Joystick | VRx | IO36 |
| Joystick | VRy | IO39 |
| Joystick | SW | IO27 |

![Fotka zapojenia](images/esp_wiring.jpeg)

**Joystick** dáva na výstupoch napätie od 0 V po VCC. Hoci znesie napätie až 5 V, vstupy ESP32 znesú najviac 3,3 V, preto ho napájam z 3,3 V.

**Display** je zapojený cez I2C zbernicu, ktorá pozostáva z dvoch vodičov, SDA (dáta) a SCL (hodiny). Funguje v režime master–slave, kde ESP32 je master, ktorý riadi komunikáciu, a display je slave.

Joystick tvoria dva potenciometre (os x a os y) a tlačidlo. Výstupom potenciometrov je napätie, ktoré **ADC prevodník** v ESP32 prevádza na číslo od 0 do 4095.

### 2.2 Preklad a nahranie programu

1. Otvoriť priečinok projektu vo VS Code s rozšírením ESP-IDF.
2. Vybrať sériový port dosky (u mňa COM3) a čip `esp32`.
3. Stlačiť ikonu, ktorá projekt preloží, nahrá na dosku a spustí monitor.

Piny displaya (SDA 21, SCL 22, RESET −1, teda display nemá resetovací pin) sú nastavené v `menuconfig` a uložené v súbore `sdkconfig`, takže ich netreba nastavovať znova.

## 3. Funkčnosť hry

### 3.1 Ovládanie

Hra je implementovaná ako stavový automat, ktorý sa okrem nárazu lyžiara ovláda tlačidlom joysticku.

| Vstup | Účinok |
|---|---|
| Stlačenie tlačidla | štart, pauza, pokračovanie, nová hra |
| Joystick doľava / doprava | lyžiar zatáča do strán |
| Joystick dopredu | lyžiar zrýchľuje |
| Joystick dozadu | lyžiar spomaľuje |

Ovládanie lyžiara je proporcionálne, teda čím viac je joystick vychýlený, tým väčší účinok to má na daný úkon.

### 3.2 Pravidlá a obrazovky

Keď lyžiar úspešne obíde rad stromov, skóre sa zvýši o počet stromov v danom rade. Hra sa končí, keď lyžiar narazí do stromu. Aby som predišiel podvádzaniu, generovanie stromov zabezpečuje, že ak hráč lyžiarom nehýbe, zaručene narazí do stromu.

Hra má niekoľko obrazoviek:

- **úvodná:** názov hry s nápovedou, ako hru spustiť
- **herná:** lyžiar, stromy a snehové hrbolčeky
- **pauza:** nápis PAUSE a nápoveda, ako v hre pokračovať
- **koncová:** po krátkom nápise BUM! sa zobrazí GAME OVER, dosiahnuté skóre, čas a nápoveda, ako hru spustiť odznova

## 4. Realizácia

### 4.1 Štruktúra programu

Vyčlenil som konštanty, modely, štruktúry, enumy a globálne premenné do samostatného hlavičkového súboru `game.h`.

V súbore `main.c` je implementovaná celá herná logika: od spracovania vstupu z joysticku, cez aktualizáciu stavu hry a skóre, výpočet toho, ktoré pixely majú svietiť, až po samotné zobrazenie na displayi.

**Stavový automat:**

![FSM](images/fsm.png)

### 4.2 Spracovanie joysticku

Ešte pred implementáciou hry som si nechal vygenerovať pomocný program, ktorý vypisoval na display aktuálne číselné hodnoty joysticku. Všimol som si, že hodnoty x a y v pokoji nie sú rovnaké a ani jedna nie je presne v strede rozsahu. Preto sa po zapnutí, ešte pred úvodnou obrazovkou, zmeria skutočný stred joysticku.

Taktiež som pozoroval rovnaké správanie ako na cvičeniach - aj keď som sa joysticku nedotýkal, hodnoty z ADC prevodníka sa neustále mierne menili. Odchýlka bola malá, ale ovplyvnila by ovládanie lyžiara. Tento problém som ošetril dvoma spôsobmi.

- **priemerovanie:** hodnota osi sa nečíta raz, ale ako priemer viacerých meraní
- **mŕtva zóna:** odchýlka od stredu menšia ako 200 sa ignoruje

Následne sa odchýlka prepočíta na číslo od −1 do 1. Znamienko určuje smer a veľkosť určuje, ako silno sa má lyžiar pohybovať.

### 4.3 Vykresľovanie

Obrázky sú uložené ako polia reťazcov zložených zo znakov `#` a `.`, pričom `#` znamená rozsvietený pixel a `.` zhasnutý.

Celá snímka sa najprv poskladá v pamäti a na display sa pošle naraz.

V kóde sa kontroluje, aby sa žiadna časť objektu (lyžiara, stromu ani snehového hrbolčeka) nekreslila mimo display.

### 4.4 Pohyb a lyžiar

Lyžiar sa pohybuje iba do strán. Dojem jazdy vzniká tak, že stromy a snehové hrbolčeky sa posúvajú oproti nemu. Rýchlosť posunu je od 0,2 do 1,6 pixela za snímku (v pokoji 0,6), takže lyžiar nikdy úplne nezastane.

X-ovú súradnicu lyžiara a y-ové súradnice stromov a snehových hrbolčekov ukladám ako `float`. To umožňuje pohyb o menej ako jeden pixel za snímku.

Lyžiar má tri modely (vľavo, rovno, vpravo). Prechod z ľavého na pravý (alebo naopak) vždy vedie cez stredný model. Každý model je zobrazený aspoň 3 snímky, inak lyžiar na displayi preblikoval.

### 4.5 Generovanie stromov

Stromy sa generujú v rovnomerne rozostúpených radoch. Kedy sa má vytvoriť nový rad, určuje prejdená vzdialenosť (každých 32 pixelov), pretože rýchlosť lyžiara ovplyvňuje hráč.

V rade sú jeden až dva stromy. Druhý strom sa pridá iba vtedy, ak je od prvého aspoň 30 pixelov, aby medzi nimi lyžiar dokázal prejsť.

Každý druhý rad obsahuje strom, ktorý mieri presne na lyžiara. Zabránil som tak podvádzaniu, keď by hráč mohol hrať bez toho, aby lyžiara ovládal.

### 4.6 Kolízie a skóre

Pri testovaní som sa rozhodol zmenšiť hitboxy stromov aj lyžiara, pretože k zrážke a ukončeniu hry dochádzalo aj pri bežnom obšuchnutí lyžiara o strom.

Každý strom si pamätá, či už bol započítaný, takže zaň hráč získa práve jeden bod.

## 5. Výsledky

### 5.1 Testovanie

Hru som testoval priamo na doske tak, že som ju hral a sledoval, či sa správa podľa očakávaní - nenarazil som na žiadne bugy.

### 5.2 Problémy a riešenia

Asi najväčší problém som mal s nahrávaním programu na dosku. Keď sa zobrazovalo `Connecting...`, skúsil som postupovať podľa pokynov zadania, ale nepomohlo to a nahrávanie končilo chybou `Wrong boot mode detected`. Vyskúšal som viacero možností, až som s pomocou AI prišiel na riešenie: prepojiť pin IO0 s GND, nahrať program, odpojiť jumper a stlačiť reset.

Prekvapilo ma, že pokojová poloha joysticku nemala očakávané hodnoty. Preto som zaviedol meranie stredu, aby lyžiar pri nedotknutom joysticku išiel rovno a neuhýbal do strany.

### 5.3 Obmedzenia a možné rozšírenia

- ukladanie najlepšieho skóre,
- postupné zrýchľovanie, ktoré by zabezpečilo plynulý nárast náročnosti.

## 6. Zdroje

- https://github.com/nopnop2002/esp-idf-ssd1306
- https://doc.riot-os.org/boards/esp32-wemos-d1-r32/
- prednášky predmetu IMP a materiály k ESP32 z e-learningu
- AI asistent Claude: pomoc s riešením problémov pri zapojení, návrh kostier funkcií, lokalizácia a oprava mnou zanesených chýb pri programovaní a úprava textu dokumentácie
