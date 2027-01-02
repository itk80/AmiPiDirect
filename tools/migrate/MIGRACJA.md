# Migracja AmiPi603 0.4.1 do AmiPi Direct

## Co przygotować

Użyj pełnego, odmontowanego pliku IMG z karty SD lub eMMC. Zamknij emulator
i odłącz obraz od systemu hosta. Oryginał zachowaj na innym nośniku.
Nie wskazuj urządzeń, plików HDF, partycji ani obrazów NVMe.
Dane systemu i kopie są prywatne.

Obsługiwany układ to standardowy mkcard Classic FE Update 3, FAT32 od LBA
2048, pojedynczy wpis 0x76 w drugim polu MBR od LBA 262144, większy niż 2 MiB,
w pełnych MiB i poniżej 2³¹ sektorów
ze standardowym DH0 DOS7. Rozmiar dotyczy wpisu 0x76, a nie całej karty.
Próba migracji RC1 obejmuje układ 4 GiB. Dodatkowe
woluminy w tym samym RDB pozostają na swoich miejscach. Potrzeba wolnego
miejsca na dwa pełne IMG i 512 MiB zapasu, a na odtworzenie jeszcze jednego
IMG. Użyj APFS albo NTFS. Nie używaj FAT32.

## Aplikacja na macOS i Windows

1. Wybierz **Migrate AmiPi603 image…** i wskaż własny pełny IMG. Potwierdź
   eMMC lub wybierz No dla SD. Podaj nową nazwę katalogu migracji.
2. Przeczytaj podgląd woluminów i plików. **Cała partycja FAT zostanie
   zastąpiona w kopii**, także własny config.txt i dodatkowe pliki.
   Oryginał zachowa wszystkie pliki. Jeżeli potrzebujesz własnych ustawień,
   zapisz je oddzielnie i porównaj z konfiguracją Direct. Nie kopiuj starego
   config.txt w całości. W razie wątpliwości anuluj.
3. Po akceptacji program zapisze backup/original.img i backup/manifest.json.
   Sprawdzi SHA-256 po ponownym odczycie. Plik plan.json zawiera listę plików
   FAT i ścieżek objętych aktualizacją DH0. Sterowniki, konfiguracja urządzenia
   sieciowego i rozpoznane fragmenty User-Startup zostaną zaktualizowane.
   Poprzedni aktualizator AmiPi603 zostanie usunięty z kopii.
4. Poczekaj na potwierdzenie. Gotowy wynik to **direct/candidate.img**.
   Sprawdź jego SHA-256 z direct/transaction.json. Zachowaj katalog migracji.
   Po błędzie lub przerwaniu operacji nie nagrywaj plików tymczasowych.
   Wskaż nowy katalog przy ponowieniu.
5. Nagraj wynik na zapasowy, wystarczająco duży nośnik, z weryfikacją zapisu.
   Sprawdź pulpit, dane Work i DATA, ustawienia, sieć i ponowny start.
   Oryginalny nośnik trzymaj odłączony.

## Powrót

Zapisz oddzielnie pliki utworzone po migracji. **Restore backup…** przywraca
stan sprzed migracji. Wybierz nadrzędny katalog migracji zawierający backup/,
następnie nowy plik IMG. Program weryfikuje manifest i zawartość odtworzonego
pliku przed jego udostępnieniem. Porównaj z zachowaną wcześniej sumą źródła.
Jeśli kopia jest uszkodzona, skorzystaj z niezależnego oryginału.

## Próby offline

Poniższe polecenie migracji oznacza świadomą akceptację wymiany FAT w kopii.
Używaj tylko na odmontowanych obrazach testowych. Zastąp AmiPi-Direct ścieżką
do programu i sd przez emmc dla kopii eMMC.

```sh
AmiPi-Direct --migrate-copy-accept-fat original.img new-folder sd
AmiPi-Direct --restore-copy new-folder restored.img
cmp original.img restored.img
```

Niezależna kopia i odtwarzanie bez migracji ze źródeł w Pythonie 3.11+:

```sh
python3 -B tools/migrate/backup.py backup original.img private-backup --medium sd
python3 -B tools/migrate/backup.py restore private-backup recovered.img
cmp original.img recovered.img
```
