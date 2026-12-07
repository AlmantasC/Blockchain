# Supaprastinta blokų grandinė (Blokų grandinių technologijos, 2 užduotis, v0.3)

## Turinys
1. [Santrauka](#1-santrauka)
2. [Paleidimas](#2-paleidimas)
3. [v0.3 modelis](#3-v03-modelis)
4. [Maišos funkcija](#4-maišos-funkcija)
5. [Atkuriamas pavyzdys](#5-atkuriamas-pavyzdys)
6. [Patikros](#6-patikros)
7. [v0.3 patobulinimų įvertinimas](#7-v03-patobulinimų-įvertinimas)
8. [Versija ir apribojimai](#8-versija-ir-apribojimai)
9. [DI darbo žurnalas](#9-di-darbo-žurnalas)

## 1. Santrauka

v0.3 remiasi `v0.21` UTXO apskaita, Merkle medžiu ir lygiagrečiu kandidatų kasimu. Šiame etape sumažintos nereikalingos UTXO apskaitos sąnaudos ir išskirti Merkle bei rezultatų pateikimo moduliai. Programa sugeneruoja 1 000 vartotojų ir 10 000 pervedimų; kiekvienam grandinės aukščiui kandidatai paruošiami deterministiškai, iškasami nepriklausomose gijose ir patikrinami. Į grandinę įtraukiamas geriausias galiojantis kandidatas.

| Sritis | v0.3 sprendimas |
|---|---|
| Registro modelis | UTXO rinkinys; likučiai apskaičiuojami iš neišleistų išvesčių |
| Vartotojai / transakcijos | 1 000 / 10 000 |
| Bloko dydis | Ne daugiau kaip 100 transakcijų |
| Maišos funkcija | Nuosava (`mylib.cpp`), 64 hex simboliai |
| Transakcijų šaknis | Merkle medis; nelyginio mazgo poravimas su savimi |
| Kandidatai | 5 kiekviename aukštyje, kasami lygiagrečiai |
| Darbo įrodymas | Sunkumas 3 (maiša prasideda `000`) |
| Laimėtojas | Galiojančių kandidatų mažiausia leksikografinė maiša |
| Atkuriamumas | Fiksuotas generatoriaus seed, deterministinės laiko žymos ir kandidatų rezultatai |

**Į šią versiją neįtraukta:** decentralizuotas tinklas ar tikra išorinių kasėjų konkurencija, mokesčiai ir atlygis, parašai ir tarpusavio (P2P) tinklas. Penki kandidatai kasami lygiagrečiomis šio proceso gijomis; tai nėra paskirstytas kasimas.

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

- Numatytasis paleidimas kiekvienam priimtam blokui išveda aukštį, transakcijų skaičių, ankstesnę maišą, Merkle šaknį, bloko maišą, sunkumą ir penkių kasėjų laikų sumą. Po to išvedamos kandidatų antraštės maišos, `nonce`, bandymų skaičius, kasimo trukmė, patikros būsena ir pažymėtas laimėtojas.
- `--help` išveda palaikomų komandų eilutės parametrų sąrašą.

## 3. v0.3 modelis

### Vartotojai ir transakcijos
- Fiksuotas generatoriaus seed (`0x5EED0F1A5C0DE001`) sukuria 1 000 vartotojų su simuliuotais viešojo rakto identifikatoriais ir pradiniais sveikaisiais likučiais nuo 100 iki 1 000 000.
- Pradinis kiekvieno vartotojo likutis įrašomas kaip deterministinė genezės UTXO išvestis, susieta su jo viešojo rakto identifikatoriumi.
- Sugeneruojama 10 000 teigiamų pervedimų tarp skirtingų vartotojų. Kiekviena transakcija turi siuntėją, globaliai unikalų `sequence`, įvestis (`transaction_id` ir `output_index`) bei išvestis (`recipient`, `amount`). Pervedimui sukuriama gavėjo išvestis ir, jei reikia, siuntėjo grąža.
- `transaction_id` – nuosavos maišos funkcijos reikšmė nuo UTF-8 baitų sekos `sender|sequence|inputs|outputs`; pats ID į šią įvestį neįtraukiamas.

### Registras ir blokų priėmimas
- Kiekvienas kandidatas validuojamas atskiroje laikinoje UTXO, transakcijų ID ir sekų kopijoje, pradedant nuo tos pačios patvirtintos būsenos; atmesti kandidatai registro nekeičia.
- Transakcijos turi išleisti tik egzistuojančias, dar neišleistas ir siuntėjui priklausančias išvestis. Įvesties bei išvesties sumos privalo sutapti; dublikatai, dvigubas išleidimas, netinkama nuosavybė ir vertės sukūrimas ar praradimas atmetami.
- Kiekvienam kandidatui fondas deterministiškai išmaišomas ir parenkama iki 100 vykdomų transakcijų. Jei transakcija remiasi dar neparuošta ankstesne išvestimi, ji laikinai atidedama ir bandoma dar kartą, kai pritaikomas jos pirmtakas.
- Kandidatų turinys, Merkle šaknys ir antraštės paruošiami nuosekliai; tik tada penki kasėjai lygiagrečiai ieško nonce. Kiekvienas keičia tik savo bloką, o RNG tarp gijų nesidalijamas. Rezultatai surenkami kandidatų tvarka, todėl deterministinis laimėtojo pasirinkimas nesikeičia.
- Visi kandidatai turi tą patį `prev_hash`, laiko žymą ir sunkumą. Iš galiojančių laimi mažiausios antraštės maišos (leksikografiškai hex eilutėmis) kandidatas; lygių maišų atveju paliekamas pirmas kandidatas.
- Laimėtojo transakcijos iš naujo tikrinamos tuo metu patvirtintoje būsenoje, tik tada atnaujinamas UTXO rinkinys, grandinė ir fondas. Pralaimėję kandidatai jokio poveikio neturi. Pabaigoje visa grandinė nepriklausomai atkuriama ir validuojama.

### Blokai ir Merkle medis
- Viename bloke – ne daugiau kaip 100 pervedimų.
- `tx_root` yra UTXO transakcijų ID Merkle šaknis. Lapai – transakcijų ID 32 baitų reikšmės (hex dekoduojamos į baitus); vidinis mazgas yra `H(kairiojo vaiko baitai || dešiniojo vaiko baitai)`. Jei lygyje lieka vienas mazgas, jis poruojamas su savo kopija. Vieno lapo medis grąžina to lapo ID, tuščias genezės blokas naudoja `H(tuščia baitų seka)`.
- Bloko antraštė serializuojama kaip `version|prev_hash|timestamp|tx_root|nonce|difficulty`; formatas išlieka `version=3`, kaip ir v0.21, nes bloko duomenų struktūra nepasikeitė.

### Genezės blokas ir kasimas
- Grandinę pradeda fiksuotas tuščias genezės blokas; jam darbo įrodymas netaikomas.
- Kasami blokai naudoja sunkumą 3: perskaičiuota 64 simbolių hex antraštės maiša turi prasidėti `000`.
- `nonce` perrenkamas nuosekliai nuo nulio.

### Laikas ir bendras kiekis
- Laiko žymos didėja deterministiškai po 60 s kiekvienam blokui, todėl tas pats seed sukuria tas pačias transakcijas, kandidatus ir bloko maišas nepriklausomai nuo gijų užbaigimo tvarkos. Kasimo trukmė matuojama paleidimo metu, todėl kinta.
- Mokesčių ir kasimo atlygio nėra. Kiekviena transakcija išlaiko bendrą kiekį: prieš pateikiant rezultatus galutinė UTXO grandinės būsena pakartotinai atkuriama ir patikrinama.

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
Initial total supply: 510248929
Final total supply: 510248929
```

Pirmasis blokas ir jo laimėjęs kandidatas (kasimo laikai praleisti, nes jie priklauso nuo kompiuterio):

```text
Block 1 | transactions=100 | prev_hash=ab88b63794ef6cabf17098a0c7292c8eaa2af6f91408620bc0f87f7d8dce3db7 | tx_root=10a5b2898bfda05549415a45d8b2ddcda0e789c00aacb9cc3fa394586080092e | hash=0002a85f73d2fd0460a2cff4d5ff84efcf710ae9b6da0628bd0e86b03e0e21fc | difficulty=3 | nonce=2680 | attempts=2681
  Candidate 4 | transactions=100 | prev_hash=ab88b63794ef6cabf17098a0c7292c8eaa2af6f91408620bc0f87f7d8dce3db7 | timestamp=1800000060 | difficulty=3 | tx_root=10a5b2898bfda05549415a45d8b2ddcda0e789c00aacb9cc3fa394586080092e | hash=0002a85f73d2fd0460a2cff4d5ff84efcf710ae9b6da0628bd0e86b03e0e21fc | nonce=2680 | attempts=2681 | valid=yes | winner=yes
```

## 6. Patikros

`--self-test` tikrina:
- deterministinę maišos išvestį, jos ilgį ir kanoninę UTXO transakcijų serializaciją;
- Merkle šaknis su 1, 2, 3 ir 5 transakcijomis, transakcijų tvarkos įtaką bei nelyginio mazgo dubliavimą;
- UTXO pervedimus, dvigubo išleidimo, dublikatų, netinkamos nuosavybės ir nesubalansuotų transakcijų atmetimą bei priklausomų transakcijų atidėjimą;
- konkuruojančių kandidatų nepriklausomą UTXO būseną, nuoseklaus ir lygiagretaus kasimo tapatumą, neteisingos `prev_hash` reikšmės atmetimą ir PoW perskaičiavimą;
- pilną 1 000 vartotojų / 10 000 transakcijų simuliaciją.

Pilnos simuliacijos patikra užtikrina, kad kiekvienam priimtam blokui patikrinti penki kandidatai, pasirinktas mažiausios maišos laimėtojas, priimtos visos tinkamos transakcijos ir sutampa pradinė bei galutinė UTXO pasiūla.

## 7. v0.3 patobulinimų įvertinimas

### Priimti patobulinimai
- **UTXO validavimo efektyvumas:** anksčiau kiekviena bloko transakcija prieš ir po pritaikymo perskaičiuodavo visą UTXO pasiūlą. Pašalinti šie du viso rinkinio perėjimai iš kiekvienos transakcijos. Įvesties ir išvesties sumos tikrinamos transakcijoje, o bendras UTXO kiekis nepriklausomai tikrinamas vieną kartą bloko validacijoje ir atkuriant grandinę.
- **Merkle skaičiavimas:** iškeltas į `MerkleTree.cpp`. Transakcijų ID dekoduojami į baitus vieną kartą lapų lygyje; tarpiniai lygiai laikomi baitais, išvengiant pakartotinio tų pačių vaikų dekodavimo.
- **Kodo struktūra:** konsolės rezultatų formatavimas iškeltas į `BlockchainOutput.cpp`; Merkle logika atskirta nuo blokų simuliavimo `BlockchainModel.cpp`. Vieši simuliacijos duomenų tipai ir API liko `BlockchainModel.h`.
- `mylib.cpp` ir `hash` algoritmas nepakeisti; todėl transakcijų, Merkle ir blokų maišos išlieka suderinamos su v0.21.

### v0.21 ir v0.3 palyginimas
Tas pats kompiuteris, `Debug | x64`, fiksuotas seed `0x5EED0F1A5C0DE001`, 1 000 vartotojų, 10 000 transakcijų ir pilna simuliacija. Laikai yra vieno paleidimo, todėl laikytini orientaciniais, o ne statistiškai patikimu benchmarku.

| Rodiklis | v0.21 | v0.3 | Rezultatas |
|---|---:|---:|---|
| Programos laikas (`Elapsed seconds`) | 123.981 s | 101.820 s | ~17.9 % trumpiau |
| Išorinis sieninis laikas | 124.167 s | 101.989 s | ~17.9 % trumpiau |
| Visų kandidatų kasimo laikų suma | 114,687 ms | 121,454 ms | pagerėjimo nematyti |
| Priimtos transakcijos / blokai | 10,000 / 100 | 10,000 / 100 | sutampa |
| Pradinė ir galutinė pasiūla | 510,248,929 / 510,248,929 | 510,248,929 / 510,248,929 | sutampa |
| Pirmo bloko maiša / Merkle šaknis | `0002a85f…e0e21fc` / `10a5b289…6080092e` | tokios pačios | sutampa |

Pagrindinis stebėtas pagreitėjimas atitinka pašalintus perteklinius UTXO rinkinio perėjimus; iš vieno paleidimo negalima tiksliai atskirti kiekvieno pakeitimo poveikio. Kasimo trukmės suma net sumažėjimo nerodo. Todėl pasiūlymas keisti `std::async` į ilgalaikį gijų telkinį atmestas: šis matavimas neįrodo, kad gijų sukūrimo sąnaudos yra reikšmingas ribojantis veiksnys. Verta pakartotinai įvertinti su keliais Release paleidimais ir profiliavimu.

### Patikros ir apribojimai
- v0.21 ir v0.3 `--self-test` patikros sėkmingos; v0.3 projektas sukompiliuotas `Debug | x64`.
- Patikrintos tos pačios pradinės sąlygos, visos transakcijos, tiekimo išsaugojimas, blokų skaičius, kandidatai ir nugalėtojų pasirinkimas.
- Benchmarkas atliktas po vieną kartą kiekvienai versijai; vykdymo laikas priklauso nuo sistemos apkrovos. Reikėtų kelių pakartojimų ir Release konfigūracijos prieš darant tvirtas našumo išvadas.
- Apribojimai išlieka: mokomoji nekriptografinė maiša, vieno proceso simuliacija, nėra parašų, mokesčių ar P2P tinklo.

## 8. Versija ir apribojimai

- `v0.1` išsaugo pradinę vieno kandidato versiją; `v0.2` pridėjo Merkle medį ir penkis kandidatus; `v0.21` – UTXO ir lygiagretų kasimą; `v0.3` optimizuoja validavimo darbą ir išskiria atsakomybių modulius.
- Maišos funkcija nėra kriptografinė (žr. 4 skyrių).
- Tai vieno proceso simuliacija be decentralizuoto tinklo, skaitmeninių parašų ir mokesčių (žr. 1 skyrių).

## 9. DI darbo žurnalas

- **Įrankis:** GitHub Copilot, Visual Studio Community 2026. **Modelis:** sąsajoje naudoto modelio identifikatorius nebuvo pateiktas, todėl jo nespėju.
- **Data:** 2026-12-07.
- **Reikšminga užklausa:** “What improvements would you suggest for code structure and calculation efficiency?”
- **Įgyvendinimo užklausa:** v0.3 naujoje šakoje įgyvendinti pasiūlytus struktūros ir efektyvumo pakeitimus, išsaugoti maišą, palyginti su v0.21 ir laikytis PDF dokumentavimo gairių.
- **Kodo kontekstas / problema:** `BlockchainModel.cpp`, `BlockchainModel.h`, `Blockchain.vcxproj`, UTXO validavimas, kandidatų kasimas ir Merkle šaknies skaičiavimas. Svarbus fragmentas – `applyTransactions`, kur kiekvienai transakcijai buvo kviečiama `sumUtxos` prieš ir po pakeitimo; taip pat `calculateTransactionRoot`, kuriame Merkle skaičiavimas buvo susietas su simuliavimo moduliu.
- **Įvertinimas:** priimti perteklinių UTXO sumų skenavimų pašalinimas ir Merkle / rezultatų modulių atskyrimas. Gijų telkinio pasiūlymas atmestas dėl nepakankamų našumo įrodymų; žr. matavimų apribojimus aukščiau.
- **Autorystė:** GitHub Copilot padėjo atlikti realizaciją, dokumentaciją ir patikras.
