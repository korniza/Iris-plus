# Iris-plus

**VHF/UHF FM data for handhelds, base stations, phones and the Raspberry Pi.** Iris-plus is a fork of [Data2G](https://github.com/arodland/Data2G) by Andrew Rodland, which does all the heavy lifting. Data2G's releases are for HF; this fork builds its FM profile and adds what handhelds need. It is experimental: the figures below come from a simulator, not from the air.

Το Iris-plus στέλνει δεδομένα πάνω από αναλογικό FM στα VHF/UHF, με φορητούς, σταθμούς βάσης, κινητό Android ή Raspberry Pi. Είναι fork του [Data2G](https://github.com/arodland/Data2G) και θα αποκτήσει και δικές του λειτουργίες.

## Τι αλλάζει σε σχέση με το Data2G

- **Φορητός και βάση συνεννοούνται σωστά.** Σταθμός που εκπέμπει από είσοδο μικροφώνου μένει αυτόματα σε NARROW. Στον προσομοιωτή, κλήση WIDE από φορητό δεν περνούσε καθόλου δεδομένα.
- **Έτοιμα προγράμματα FM.** Το GitHub φτιάχνει το FM για Windows και Android, δίπλα στα πακέτα που φτιάχνει ήδη το Data2G για Linux, Raspberry Pi και macOS.
- **Android FM.** Ξεχωριστή εφαρμογή, που εγκαθίσταται δίπλα στην εφαρμογή HF.
- **Έτοιμα προφίλ** για φορητό, βάση από μικρόφωνο και βάση από θύρα 9600, στον φάκελο [profiles](profiles).

## Ταχύτητες

Καθαρή ταχύτητα σε προσομοίωση, με δυνατό σήμα, σταθερούς σταθμούς και κανάλι 25 kHz:

| Σύνδεση | Εύρος | Ταχύτητα |
|---|---|---|
| Φορητός με βάση σε θύρα 9600 | NARROW | περίπου 9,5 kbps |
| Φορητός με φορητό | NARROW | περίπου 9 kbps |
| Βάση με βάση, και οι δύο σε θύρα 9600 | WIDE | περίπου 18 kbps |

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
