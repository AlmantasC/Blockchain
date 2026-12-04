# Supaprastinta blokų grandinė (Blokų grandinių technologijos, 2 užduotis, v0.1)

Saugykla: <https://github.com/AlmantasC/Blockchain>

> **Svarbu.** Tai deterministinė, vieno proceso mokomoji simuliacija, o ne „Bitcoin“ ar tinklinė kriptovaliuta.
> Maišos funkcija nėra kriptografinė, todėl šios sistemos negalima naudoti realioms lėšoms ar duomenims saugoti (žr. 4 skyrių).

## Turinys
1. [Santrauka](#1-santrauka)
2. [Paleidimas](#2-paleidimas)
3. [v0.1 modelis](#3-v01-modelis)
4. [Maišos funkcija](#4-maišos-funkcija)
5. [Atkuriamas pavyzdys](#5-atkuriamas-pavyzdys)
6. [Patikros](#6-patikros)
7. [Versija ir apribojimai](#7-versija-ir-apribojimai)
8. [DI naudojimas ir autorystė](#8-di-naudojimas-ir-autorystė)

## 1. Santrauka

Šioje saugykloje įgyvendintas pirmasis (v0.1) supaprastintos blokų grandinės užduoties etapas. Programa sugeneruoja 1 000 vartotojų ir 10 000 pervedimų, sudeda juos į blokus, „iškasa“ kiekvieną bloką (darbo įrodymas) ir galiausiai iš naujo patikrina visą grandinę.

| Sritis | v0.1 sprendimas |
|---|---|
| Registro modelis | Sąskaitų likučių (ne UTXO) |
| Vartotojai / transakcijos | 1 000 / 10 000 |
| Bloko dydis | Ne daugiau kaip 100 transakcijų |
| Maišos funkcija | Nuosava (`mylib.cpp`), 64 hex simboliai |
| Darbo įrodymas | Sunkumas 3 (maiša prasideda `000`) |
| Atkuriamumas | Fiksuotas generatoriaus seed, deterministinės laiko žymos |

**Į šią versiją neįtraukta:** Merkle medžiai, konkuruojantys kasėjai, mokesčiai ir atlygis, UTXO, parašai ir tarpusavio (P2P) tinklas.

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

- Numatytasis paleidimas kiekvienam priimtam blokui išveda aukštį, transakcijų skaičių, ankstesnę maišą, transakcijų šaknį, bloko maišą, sunkumą, `nonce`, bandymų skaičių ir kasimo laiką, o pabaigoje – bendrus rezultatus.
- `--help` išveda palaikomų komandų eilutės parametrų sąrašą.

## 3. v0.1 modelis

### Vartotojai ir transakcijos
- Fiksuotas generatoriaus seed (`0x5EED0F1A5C0DE001`) sukuria 1 000 vartotojų su simuliuotais viešojo rakto identifikatoriais ir pradiniais sveikaisiais likučiais nuo 100 iki 1 000 000.
- Sugeneruojama 10 000 teigiamų pervedimų tarp skirtingų vartotojų. Kiekviena transakcija turi `sender`, `receiver`, `amount`, globaliai unikalų `sequence` ir `transaction_id`.
- `transaction_id` – nuosavos maišos funkcijos reikšmė nuo UTF-8 baitų sekos `sender|receiver|amount|sequence`; pats ID į šią įvestį neįtraukiamas.

### Registras ir blokų priėmimas
- Kandidatinės transakcijos tikrinamos ir taikomos eilės tvarka laikinam likučių žemėlapiui.
- Blokas priimamas tik tada, kai nepriklausomai patikrinami transakcijų ID, likučiai, transakcijų šaknis, nuoroda į ankstesnį bloką, antraštė ir darbo įrodymas.
- Patvirtinti likučiai keičiasi tik tada, kai visas blokas praeina patikrą.

### Blokai
- Viename bloke – ne daugiau kaip 100 pervedimų.
- v0.1 `tx_root` – sujungtų, vienodo ilgio transakcijų ID (bloko tvarka) maiša (tai **ne** Merkle medis).
- Bloko antraštė serializuojama kaip `version|prev_hash|timestamp|tx_root|nonce|difficulty`.

### Genezės blokas ir kasimas
- Grandinę pradeda fiksuotas tuščias genezės blokas; jam darbo įrodymas netaikomas.
- Kasami blokai naudoja sunkumą 3: perskaičiuota 64 simbolių hex antraštės maiša turi prasidėti `000`.
- `nonce` perrenkamas nuosekliai nuo nulio.

### Laikas ir bendras kiekis
- Laiko žymos didėja deterministiškai po 60 s kiekvienam blokui, todėl tas pats seed visada sukuria tas pačias transakcijas ir tas pačias bloko maišas. Kasimo trukmė matuojama paleidimo metu, todėl kinta.
- Mokesčių ir kasimo atlygio nėra. Kiekvienas pervedimas išlaiko bendrą kiekį: prieš pateikiant rezultatus galutinė grandinė pakartotinai atkuriama ir patikrinama.

## 4. Maišos funkcija

`mylib.cpp` yra projekto nuosava deterministinė fiksuoto ilgio (64 hex simboliai) maišos funkcija `hash` (versija 1.0). Jos parametrai inicializuojami iš fiksuoto seed, todėl rezultatai atkuriami.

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

Pirmasis iškastas blokas prasideda šia deterministine antraštės santrauka (rodomas kasimo laikas sąmoningai praleistas, nes jis kinta):

```text
Block 1 | transactions=100 | prev_hash=a2b6c4c312c913705df77218394b53414ddd44d1e56df52f7a962d02a77a3e3d | tx_root=29d50ec79fa4a228b884dbaa3f8470a1b42b449c291ae48fd55d0054b94d8ba9 | hash=0009311e232aae1242cd8fc6960d5e69907588dc615dd342c1389da478859fff | difficulty=3 | nonce=261 | attempts=262
```

## 6. Patikros

`--self-test` tikrina:
- deterministinę maišos išvestį ir jos ilgį;
- kanoninę transakcijų serializaciją;
- teisingus likučių pervedimus;
- permokėjimo ir pakeistų (suklastotų) transakcijų atmetimą;
- darbo įrodymo tikrinimą;
- pilną 1 000 vartotojų / 10 000 transakcijų simuliaciją.

Testai patikrina visus 100 blokų ir tai, kad pradinis ir galutinis bendri likučiai sutampa.

## 7. Versija ir apribojimai

- Ši saugyklos būsena yra **tik v0.1**. Vėlesni užduoties etapai (įskaitant Merkle šaknis ir konkuruojančius blokų kandidatus) čia neįgyvendinti.
- Maišos funkcija nėra kriptografinė (žr. 4 skyrių).
- Tai vieno proceso simuliacija be tinklo, parašų ir mokesčių (žr. 1 skyrių).

## 8. DI naudojimas ir autorystė

**Įrankis:** GitHub Copilot padėjo atlikti realizaciją, parašyti dokumentaciją ir atlikti patikras.

> **Pastaba prieš pateikiant darbą:** saugyklos savininkas turi nurodyti tikruosius autorių vardus ir kiekvieno individualų indėlį, kaip reikalaujama pagal kurso nuostatas.
