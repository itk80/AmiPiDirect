# AmiPi Direct 0.1.0 — instalacja

Użyj osobnego nośnika. Zachowaj działającą kartę AmiPi603 i kopię danych.
Pełny odbiór wszystkich konfiguracji sprzętowych nadal trwa.

## 1. Sprawdź model i nośnik

W zwykłym obrazie dla RPi4B i RPi5B Wi-Fi jest włączone domyślnie. W PiNet wybierz
Scan, sieć WPA2 i Connect. Po zapisaniu ustawień przy kolejnym starcie
bez kabla system sam spróbuje się połączyć. Ethernet ma pierwszeństwo.
Nie edytuj config.txt. Dla CM4, CM5, COW i NVMe do testów użyj Ethernetu.
Na RPi5B sprawdź uzyskanie adresu i przesyłanie danych. Samo skanowanie
sieci nie potwierdza połączenia.

| Model od 2 GB RAM | Profil generatora | Próba po nagraniu |
|---|---|---|
| Raspberry Pi 4B | SD / eMMC | SD, BCM2711. B9a obsługuje VL805. Potwierdzono działanie myszy i wykrycie pendrive’a. USB storage tylko do odczytu |
| CM4 Lite | SD / eMMC | SD w gnieździe nośnika, BCM2711 |
| CM4 z eMMC | SD / eMMC | eMMC udostępnione przez kompatybilny programator, BCM2711 |
| Raspberry Pi 5 | SD / eMMC | SD, BCM2712 P2c. Sprawdź klawiaturę Amigi po wejściu na pulpit oraz mysz i odczyt USB. |
| CM5 Lite lub CM5 z eMMC | SD / eMMC | SD dla Lite albo eMMC, BCM2712 |
| CM5 z PCIe | NVMe (CM5 only) | Osobny pusty dysk, namespace 1, sektory logiczne 512 B |

Tabela określa zakres prób. Nie potwierdza jeszcze zgodności każdej płytki.
Wspólny obraz ma profile obu rodzin. Moduły 1 GB są poza zakresem.
Budowa na nośnik NVMe nie migruje danych z istniejącego dysku.
Nie wybieraj NVMe dla CM4. Nie testuj na jedynym dysku z danymi.

## 2. Sprawdź paczkę

Pobierz plik dla swojego systemu i SHA256SUMS z tego samego, zaufanego wydania.
Na macOS Apple Silicon oblicz sumę przez `shasum -a 256 nazwa.dmg`, a w Windows x64
przez `Get-FileHash .\nazwa.exe -Algorithm SHA256`. Porównaj wszystkie 64 znaki.
W razie różnicy przerwij. DMG ma lokalnie podpisaną aplikację bez notaryzacji.
EXE nie ma podpisu wydawcy. Nie wyłączaj ochrony systemu. Gdy system odmawia
uruchomienia, zanotuj wersję systemu i komunikat dla opiekuna wydania.

## 3. Wybierz świeżą instalację albo migrację

* **Nowa instalacja.** Przygotuj na lokalnym APFS lub NTFS co najmniej 16 GiB wolnego miejsca.
  Umieść własny plik ISO AmigaOS 4.1 Final Edition Classic 53.71 i oryginalne
  archiwa LHA Update 1, 2 (53.14), 3 (53.34) w folderze lub jego bezpośrednim
  podfolderze. Nie potrzeba pliku ROM 3.1. Kliknij **Choose folder…**, sprawdź
  cztery pozycje i w razie potrzeby wskaż każdą przez **Browse…**. Wybierz
  profil i **Partitions…**. Wybierz 1–8 woluminów. Rozmiar System jest dowolny,
  o ile mieści system i metadane. Podaj rzeczywistą pojemność w pełnych MiB.
  **Fill last volume** przydziela resztę ostatniemu woluminowi, po odjęciu
  128 MiB na rozruch i wyrównanie oraz 2 MiB na RDB. Dla dużego obrazu przygotuj
  wolne miejsce na dwa IMG i 2 GiB zapasu. Wybierz nowy plik IMG i **Build image**. Pozostaw Diagnostic COW wyłączone.
  Jeśli folder zawiera kilka kopii aktualizacji, wskaż pliki ręcznie przez **Browse…**.
  Przycisk **Cancel build** zatrzymuje tworzenie nowego IMG przy najbliższym punkcie kontroli.
  Poczekaj na potwierdzenie anulowania. Migracja i odtwarzanie kopii mają osobny przebieg.
  COW traci zmiany po restarcie i wyłącza Mesę na Pi 4 i CM4.
* **AmiPi603 0.4.1.** Przeczytaj MIGRACJA.md w paczce. Użyj pełnego odmontowanego
  IMG, zachowaj dodatkową kopię. **Migrate AmiPi603 image…** utworzy katalog
  z backup/original.img i direct/candidate.img. Wybierz ten drugi do nagrania.
  Program wymienia cały FAT w kopii. Sprawdź listę własnych plików. Nie przenoś
  w ciemno starego config.txt. Obsługiwany jest jeden wpis 0x76 o rozmiarze
  w pełnych MiB zgodny z układem generatora. Pełną migrację RC1 sprawdzono dla 4 GiB.

### Mały obraz i automatyczny podział przy pierwszym starcie

Na pusty nośnik wybierz w **Partitions…** co najmniej dwa woluminy i **Compact IMG**.
Opcja **Use all remaining space for the last data volume** przydziela ostatniej
partycji danych wszystkie pozostałe pełne MiB podczas pierwszego startu.
Pozostaw COW wyłączone. Zrób kopię całego nośnika, bo instalacja formatuje
też obszar za końcem IMG. Po utracie zasilania ponów start z tego samego
nośnika. Funkcja eksperymentalna. [Zakres i ograniczenia](https://github.com/itk80/AmiPiDirect/blob/v0.1.0/docs/FirstBoot.md).

## 4. Zapisz obraz i sprawdź pierwszy start

1. Po komunikacie powodzenia sprawdź sumę IMG tak jak wyżej. Porównaj z sumą
   z generatora albo polem candidate w direct/transaction.json. Zachowaj IMG prywatnie.
2. Użyj programu nagrywającego surowe obrazy z weryfikacją. Wskaż IMG
   i dokładnie sprawdź nazwę, model oraz pojemność zapasowego nośnika.
   **Nagranie zastępuje wcześniejszą zawartość całego celu.** Nie kopiuj IMG jako
   pliku na FAT. Nie akceptuj propozycji formatowania nieznanych partycji.
3. Zaczekaj na zakończenie weryfikacji. Wysuń nośnik. Przy odłączonym zasilaniu
   zamontuj go i podłącz monitor do HDMI Raspberry Pi. Wyjście AGA może
   pokazać jedynie statyczną planszę. Na pierwszą próbę wyklucz rozruch TFTP.
4. Sprawdź na HDMI oznaczenie wersji oraz wybrany nośnik. Po załadowaniu
   pulpitu uruchom Shell, wykonaj `Version` i `Info`. Porównaj woluminy
   z planem. W świeżej instalacji sprawdź System i Work. Po migracji sprawdź
   własne dane, ustawienia, Work i DATA, jeżeli istniały wcześniej.
5. Na zapasowym nośniku zapisz osobny plik testowy na Work, zamknij aplikacje,
   odczekaj do końca zapisów, uruchom ponownie i sprawdź treść. Nie rozszerzaj
   partycji przed potwierdzeniem startu, zapisu i odtwarzania.

## 5. Błąd startu i powrót bez sieci

Zapisz ostatni komunikat HDMI i nazwę profilu. Przy braku obrazu sprawdź
wejście monitora, zasilanie i wynik weryfikacji nagrania. Jeśli pojawia się
Linux albo Emu68, sprawdź kolejność startu i wskazany nośnik. Przy błędzie
odczytu lub brakującym woluminie nie formatuj ani nie naprawiaj oryginału.
Zachowaj oddzielnie zmiany wprowadzone po migracji. Użyj starej karty lub
**Restore backup…**, wybierz katalog migracji i nową nazwę IMG. Porównaj
SHA-256 z oryginałem i nagraj odtworzony obraz na zapasowy nośnik z weryfikacją.
DirectUpdate nie zastępuje kopii nośnika i nie naprawia uszkodzonej partycji FAT.

## AmiPiPlay i narzędzia

Generator dołącza AmiPiPlay i emulator PUAE. Do uruchamiania gier potrzebujesz
osobno własnych plików Kickstart i gier. Patrz Apps/AmiPiPlay/README.txt w źródłach.
Pakiet Tools z końcówką -W4 zawiera również AmiPiPlay i UpdateStatus.
Na CM4 Lite przy starcie z SD sprawdź nazwę woluminu systemowego, sieć,
montowanie DATA z NVMe i dźwięk HDMI w grze. Nie formatuj istniejącego dysku.
