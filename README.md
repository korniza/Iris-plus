# Iris-plus

**Fast data over VHF/UHF FM, for any station.** Base, mobile or handheld, run from a PC, a Raspberry Pi or an Android phone. Iris-plus is a fork of [Data2G](https://github.com/arodland/Data2G) by Andrew Rodland, which does all the heavy lifting. Data2G's releases are for HF; this fork builds its FM profile, makes different kinds of stations work together, and is the base for features of its own. It is experimental: the figures below come from a simulator, not from the air.

Το Iris-plus στέλνει δεδομένα πάνω από αναλογικό FM στα VHF/UHF, για κάθε είδους σταθμό: βάση, αυτοκίνητο ή φορητό, με PC, Raspberry Pi ή κινητό Android. Είναι fork του [Data2G](https://github.com/arodland/Data2G) και η βάση για δικές του λειτουργίες, που θα προστεθούν στη συνέχεια.

## Τι αλλάζει σε σχέση με το Data2G

- **Διαφορετικοί σταθμοί συνεργάζονται.** Σταθμοί με θύρα 9600 δουλεύουν μεταξύ τους σε WIDE, με την πλήρη ταχύτητα. Όποιος εκπέμπει από είσοδο μικροφώνου μένει αυτόματα σε NARROW, που είναι το εύρος που περνάει από εκεί.
- **Έτοιμα προγράμματα FM.** Το GitHub φτιάχνει το FM για Windows και Android, δίπλα στα πακέτα που φτιάχνει ήδη το Data2G για Linux, Raspberry Pi και macOS.
- **Android FM.** Ξεχωριστή εφαρμογή, που εγκαθίσταται δίπλα στην εφαρμογή HF.
- **Έτοιμα προφίλ** για σταθμό σε θύρα 9600, σταθμό σε είσοδο μικροφώνου και φορητό, στον φάκελο [profiles](profiles).

## Ταχύτητες

Καθαρή ταχύτητα σε προσομοίωση, με δυνατό σήμα, σταθερούς σταθμούς και κανάλι 25 kHz:

| Σύνδεση | Εύρος | Ταχύτητα |
|---|---|---|
| Βάση με βάση, και οι δύο σε θύρα 9600 | WIDE | περίπου 18 kbps |
| Φορητός με βάση σε θύρα 9600 | NARROW | περίπου 9,5 kbps |
| Φορητός με φορητό | NARROW | περίπου 9 kbps |

Με αδύναμο σήμα ή σε κίνηση η ταχύτητα πέφτει. Δεν υπάρχουν ακόμα μετρήσεις στον αέρα.

## Ξεκίνημα

Οι ρυθμίσεις του ασύρματου, του interface και η πρώτη δοκιμή είναι στο [γρήγορο ξεκίνημα](docs/fm-quickstart-el.md).

- **Και οι δύο σταθμοί χρειάζονται την έκδοση FM.** Δεν συνεργάζεται με την έκδοση HF.
- **Χρειάζεται interface ήχου με PTT**, όπως Digirig. Το Data2G δεν περνάει από το TNC Mode του ασύρματου.
- **Windows και Android:** τα αρχεία είναι στα [FM build](../../actions/workflows/fm-build.yml), στο κάτω μέρος κάθε εκτέλεσης. Χρειάζεται σύνδεση στο GitHub.
- **Linux και Raspberry Pi:** τα αρχεία είναι στα [CI build](../../actions/workflows/ci.yml). Θέλουν Debian 13, Ubuntu 24.04 ή νεότερο.

Για build από τον κώδικα: `DATA2G_PROFILE=fm tools/build_native.sh`

## Data2G

Το modem, το πρωτόκολλο και η τεκμηρίωση είναι του Data2G. Το αρχικό README είναι στο [README.data2g.md](README.data2g.md) και ο οδηγός χρήσης στο [docs/user-guide.md](docs/user-guide.md). Προβλήματα του Iris-plus αναφέρονται εδώ και όχι στο Data2G.

## License

Same as Data2G: [Artistic License 2.0](LICENSE) with an [additional permission](LICENSE_exception). Data2G incorporates features from [Ion](https://github.com/jesseforkum/ion-hf) by N0JLF, under the [Apache License 2.0](LICENSE_ion).
