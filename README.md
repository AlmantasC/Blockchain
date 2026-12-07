# Supaprastinta blokų grandinė (Blokų grandinių technologijos, 2 užduotis, v0.2)

## Turinys
1. [Santrauka](#1-santrauka)
2. [Paleidimas](#2-paleidimas)
3. [v0.2 modelis](#3-v02-modelis)
4. [Maišos funkcija](#4-maišos-funkcija)
5. [Atkuriamas pavyzdys](#5-atkuriamas-pavyzdys)
6. [Patikros](#6-patikros)
7. [Versija ir apribojimai](#7-versija-ir-apribojimai)
8. [DI naudojimas ir autorystė](#8-di-naudojimas-ir-autorystė)

## 1. Santrauka

Šioje saugykloje įgyvendintas antrasis (v0.2) supaprastintos blokų grandinės užduoties etapas. Programa sugeneruoja 1 000 vartotojų ir 10 000 pervedimų, formuoja Merkle medžius, kiekvienam grandinės aukščiui paruošia penkis konkuruojančius bloko kandidatus, iškasa juos, patikrina ir į grandinę įtraukia tik geriausią galiojantį kandidatą.

| Sritis | v0.2 sprendimas |
|---|---|
| Registro modelis | Sąskaitų likučių (ne UTXO) |
| Vartotojai / transakcijos | 1 000 / 10 000 |
| Bloko dydis | Ne daugiau kaip 100 transakcijų |
| Maišos funkcija | Nuosava (`mylib.cpp`), 64 hex simboliai |
| Transakcijų šaknis | Merkle medis; nelyginio mazgo poravimas su savimi |
| Kandidatai | 5 kiekviename aukštyje, iki 100 transakcijų kiekviename |
| Darbo įrodymas | Sunkumas 3 (maiša prasideda `000`) |
| Laimėtojas | Galiojančių kandidatų mažiausia leksikografinė maiša |
| Atkuriamumas | Fiksuotas generatoriaus seed, deterministinės laiko žymos |

**Į šią versiją neįtraukta:** decentralizuotas tinklas ar tikra kasėjų konkurencija, mokesčiai ir atlygis, UTXO, parašai ir tarpusavio (P2P) tinklas. Penki kandidatai yra vieno proceso mokomasis palyginimas.

## 2. Paleidimas

### Kompiliavimas
Atidarykite `Blockchain.slnx` programoje Visual Studio, pasirinkite **Debug | x64**, tada sukompiliuokite ir paleiskite projektą `Blockchain`.

### Paleidimas
Iš saugyklos šakninio katalogo:
```powershell
.\x64\Debug\Blockchain.exe
```

Įmontuoti testai:
```powershell
.\x64\Debug\Blockchain.exe --self-test
```

- Numatytasis paleidimas kiekvienam priimtam blokui išveda aukštį, transakcijų skaičių, ankstesnę maišą, Merkle šaknį, bloko maišą, sunkumą ir bendrą penkių kandidatų kasimo laiką. Po to išvedamos visų penkių kandidatų antraštės maišos, `nonce`, bandymų skaičius, kasimo laikas, patikros būsena ir pažymėtas laimėtojas.
- `--help` išveda palaikomų komandų eilutės parametrų sąrašą.

## 3. v0.2 modelis

### Vartotojai ir transakcijos
- Fiksuotas generatoriaus seed (`0x5EED0F1A5C0DE001`) sukuria 1 000 vartotojų su simuliuotais viešojo rakto identifikatoriais ir pradiniais sveikaisiais likučiais nuo 100 iki 1 000 000.
- Sugeneruojama 10 000 teigiamų pervedimų tarp skirtingų vartotojų. Kiekviena transakcija turi `sender`, `receiver`, `amount`, globaliai unikalų `sequence` ir `transaction_id`.
- `transaction_id` – nuosavos maišos funkcijos reikšmė nuo UTF-8 baitų sekos `sender|receiver|amount|sequence`; pats ID į šią įvestį neįtraukiamas.

### Registras ir blokų priėmimas
- Kandidato transakcijos tikrinamos nurodyta bloko tvarka, kiekvienam kandidatui pradedant nuo tos pačios patvirtintos likučių būsenos. Kiekvienas kandidatas turi savo laikiną likučių kopiją; joks nepatvirtintas kandidatas nepakeičia tikrojo registro.
- Viename bloke negali būti pasikartojančių transakcijų. Nepakankamo balanso transakcija tame kandidato sąraše praleidžiama ir lieka fonde kitam aukščiui.
- Kiekvienam aukščiui atsitiktinai išmaišius fondą sudaromi penki kandidatai su iki 100 nuosekliai įvykdomų transakcijų. Kandidatai gali turėti tas pačias transakcijas, tačiau viename kandidato bloke transakcijos nesikartoja.
- Visi penki kandidatai turi tą patį `prev_hash`, laiko žymą ir sunkumą. Kiekvienas iškasamas ir validuojamas nepriklausomai. Iš galiojančių laimi mažiausios antraštės maišos (leksikografiškai hex eilutėmis) kandidatas; lygių maišų atveju paliekamas pirmas kandidatas.
- Laimėtojo transakcijos iš naujo tikrinamos tuo metu patvirtintoje būsenoje, tik tada atnaujinami likučiai, grandinė ir fondas. Pralaimėję kandidatai jokio poveikio neturi. Pabaigoje visa grandinė nepriklausomai atkuriama ir validuojama.

### Blokai ir Merkle medis
- Viename bloke – ne daugiau kaip 100 pervedimų.
- v0.2 `tx_root` yra transakcijų ID Merkle šaknis. Lapai – transakcijų ID 32 baitų reikšmės (hex dekoduojamos į baitus); vidinis mazgas yra `H(kairiojo vaiko baitai || dešiniojo vaiko baitai)`. Jei lygyje lieka vienas mazgas, jis poruojamas su savo kopija. Vieno lapo medis grąžina to lapo ID, tuščias genezės blokas naudoja `H(tuščia baitų seka)`.
- Bloko antraštė serializuojama kaip `version|prev_hash|timestamp|tx_root|nonce|difficulty`; v0.2 bloko formatas naudoja `version=2`.

### Genezės blokas ir kasimas
- Grandinę pradeda fiksuotas tuščias genezės blokas; jam darbo įrodymas netaikomas.
- Kasami blokai naudoja sunkumą 3: perskaičiuota 64 simbolių hex antraštės maiša turi prasidėti `000`.
- `nonce` perrenkamas nuosekliai nuo nulio.

### Laikas ir bendras kiekis
- Laiko žymos didėja deterministiškai po 60 s kiekvienam blokui, todėl tas pats seed visada sukuria tas pačias transakcijas ir tas pačias bloko maišas. Kasimo trukmė matuojama paleidimo metu, todėl kinta.
- Mokesčių ir kasimo atlygio nėra. Kiekvienas pervedimas išlaiko bendrą kiekį: prieš pateikiant rezultatus galutinė grandinė pakartotinai atkuriama ir patikrinama.

## 4. Maišos funkcija

`mylib.cpp` yra projekto nuosava deterministinė fiksuoto ilgio (64 hex simboliai) maišos funkcija `hash`. Jos parametrai inicializuojami iš fiksuoto seed, todėl rezultatai atkuriami.
https://github.com/AlmantasC/BlockchainHash

> Tai lengva mokomoji maiša, **ne kriptografinė**. Simuliuoti viešieji raktai, transakcijų ID ir darbo įrodymas negali apsaugoti realių lėšų ar duomenų.

## 5. Atkuriamas pavyzdys

Numatytasis paleidimas su įrašytu seed pateikia:

```text
Users: 1000
Generated transactions: 10000
Accepted transactions: 10000
Rejected transactions: 0
Remaining transactions: 0
Initial total balance: 510248929
Final total balance: 510248929
```

Pirmasis blokas ir jo laimėjęs kandidatas (kasimo laikai praleisti, nes jie priklauso nuo kompiuterio):

```text
Block 1 | transactions=100 | prev_hash=1200cbdfdb82139372ea2b868dd165b5dd120eedf1fe07c7df73520d5ea0b866 | tx_root=39607f5a5c43f2350ceb2e3f5e2213bb84f5e1947b329b34340f5d87fc4f730f | hash=000c5775781768d9d58a5654a1941ab235dccc50b795e32c9c7a4735dfd3ae6c | difficulty=3 | nonce=343 | attempts=344
  Candidate 3 | transactions=100 | prev_hash=1200cbdfdb82139372ea2b868dd165b5dd120eedf1fe07c7df73520d5ea0b866 | timestamp=1800000060 | difficulty=3 | tx_root=39607f5a5c43f2350ceb2e3f5e2213bb84f5e1947b329b34340f5d87fc4f730f | hash=000c5775781768d9d58a5654a1941ab235dccc50b795e32c9c7a4735dfd3ae6c | nonce=343 | attempts=344 | valid=yes | winner=yes
```

## 6. Patikros

`--self-test` tikrina:
- deterministinę maišos išvestį, jos ilgį ir kanoninę transakcijų serializaciją;
- Merkle šaknis su 1, 2, 3 ir 5 transakcijomis, transakcijų tvarkos įtaką bei nelyginio mazgo dubliavimą;
- teisingus likučių pervedimus, permokėjimo, pasikartojančių ir pakeistų transakcijų atmetimą;
- konkuruojančių kandidatų nepriklausomą balansų būseną, neteisingos `prev_hash` reikšmės atmetimą ir PoW perskaičiavimą;
- pilną 1 000 vartotojų / 10 000 transakcijų simuliaciją.

Pilnos simuliacijos patikra užtikrina, kad kiekvienam priimtam blokui patikrinti penki kandidatai, pasirinktas mažiausios maišos laimėtojas, priimtos visos tinkamos transakcijos ir sutampa pradinė bei galutinė bendra likučių suma.

## 7. Versija ir apribojimai

- `v0.1` žyma išsaugo pradinę vieno kandidato versiją; `v0.2` prideda Merkle medį, penkis kandidatus ir išplėstinę validaciją.
- Maišos funkcija nėra kriptografinė (žr. 4 skyrių).
- Tai vieno proceso simuliacija be decentralizuoto tinklo, skaitmeninių parašų ir mokesčių (žr. 1 skyrių).

## 8. DI naudojimas ir autorystė

**Įrankis:** GitHub Copilot padėjo atlikti realizaciją, parašyti dokumentaciją ir atlikti patikras.
